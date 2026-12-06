#!/usr/bin/env python3
"""Bundle all non-system dylibs into <App>.app/Contents/Frameworks and rewrite install names."""

from __future__ import annotations

import argparse
import os
import pathlib
import shutil
import subprocess
import sys


SYSTEM_PREFIXES = ("/usr/lib/", "/System/Library/")


def otool_deps(binary: pathlib.Path) -> tuple[list[str], list[str]]:
    out = subprocess.check_output(["/usr/bin/otool", "-l", str(binary)], text=True)
    deps: list[str] = []
    rpaths: list[str] = []
    lines = out.splitlines()
    i = 0
    while i < len(lines):
        line = lines[i].strip()
        if line in ("cmd LC_LOAD_DYLIB", "cmd LC_LOAD_WEAK_DYLIB", "cmd LC_REEXPORT_DYLIB"):
            for j in range(i + 1, min(i + 8, len(lines))):
                s = lines[j].strip()
                if s.startswith("name "):
                    dep = s[5:].split(" (offset")[0].strip()
                    deps.append(dep)
                    break
        elif line == "cmd LC_RPATH":
            for j in range(i + 1, min(i + 6, len(lines))):
                s = lines[j].strip()
                if s.startswith("path "):
                    rp = s[5:].split(" (offset")[0].strip()
                    rpaths.append(rp)
                    break
        i += 1
    return deps, rpaths


def is_system(dep: str) -> bool:
    return dep.startswith(SYSTEM_PREFIXES)


def resolve_dep(dep: str, parent: pathlib.Path, parent_rpaths: list[str], search_dirs: list[pathlib.Path]) -> pathlib.Path | None:
    if is_system(dep):
        return None
    if dep.startswith("/"):
        p = pathlib.Path(dep)
        return p if p.exists() else None
    if dep.startswith("@loader_path/"):
        rel = dep[len("@loader_path/"):]
        cand = parent.parent / rel
        if cand.exists():
            return cand
    if dep.startswith("@executable_path/"):
        rel = dep[len("@executable_path/"):]
        cand = parent.parent / rel
        if cand.exists():
            return cand
    if dep.startswith("@rpath/"):
        rel = dep[len("@rpath/"):]
        for rp in parent_rpaths:
            rp_resolved = rp.replace("@loader_path", str(parent.parent)).replace("@executable_path", str(parent.parent))
            cand = pathlib.Path(rp_resolved) / rel
            if cand.exists():
                return cand
        for d in search_dirs:
            cand = d / rel
            if cand.exists():
                return cand
            # Also search subdirs inside build dir once
            for hit in d.rglob(pathlib.Path(rel).name):
                if hit.is_file():
                    return hit
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    group = ap.add_mutually_exclusive_group(required=True)
    group.add_argument("--app", help="Path to .app bundle")
    group.add_argument("--engine-dir", help="Path to standalone engine directory (bin/ + Frameworks/)")
    ap.add_argument("--binary", default="mod_for_mac_tw", help="Executable name")
    ap.add_argument("--search-dir", action="append", default=[], help="Extra dylib search directories")
    args = ap.parse_args()

    if args.app:
        app_dir = pathlib.Path(args.app).resolve()
        exe_path = app_dir / "Contents" / "MacOS" / args.binary
        frameworks_dir = app_dir / "Contents" / "Frameworks"
    else:
        engine_dir = pathlib.Path(args.engine_dir).resolve()
        exe_path = engine_dir / "bin" / args.binary
        frameworks_dir = engine_dir / "Frameworks"
    frameworks_dir.mkdir(parents=True, exist_ok=True)
    search_dirs = [pathlib.Path(d).resolve() for d in args.search_dir]

    # Queue of (source_path, bundle_name, is_main_exe)
    copied: dict[str, pathlib.Path] = {}  # basename -> source_path
    queue: list[tuple[pathlib.Path, bool]] = [(exe_path, True)]
    seen_sources: set[pathlib.Path] = set()

    while queue:
        src, is_exe = queue.pop(0)
        real_src = src.resolve()
        if real_src in seen_sources:
            continue
        seen_sources.add(real_src)
        deps, rpaths = otool_deps(real_src)
        for dep in deps:
            if is_system(dep):
                continue
            resolved = resolve_dep(dep, real_src, rpaths, search_dirs)
            if resolved is None:
                print(f"error: unable to resolve dylib {dep} (needed by {src})", file=sys.stderr)
                return 1
            bname = resolved.name
            if bname not in copied:
                copied[bname] = resolved.resolve()
                dest = frameworks_dir / bname
                shutil.copy2(resolved.resolve(), dest)
                os.chmod(dest, 0o755)
                queue.append((resolved.resolve(), False))

    # Rewrite install names in Contents/Frameworks/*.dylib
    for bname, orig_src in sorted(copied.items()):
        dest = frameworks_dir / bname
        subprocess.run(
            ["/usr/bin/install_name_tool", "-id", f"@loader_path/{bname}", str(dest)],
            check=True,
        )
        deps, rpaths = otool_deps(dest)
        for dep in deps:
            if is_system(dep):
                continue
            dep_name = pathlib.Path(dep).name
            if dep_name in copied:
                new_ref = f"@loader_path/{dep_name}"
                if dep != new_ref:
                    subprocess.run(
                        ["/usr/bin/install_name_tool", "-change", dep, new_ref, str(dest)],
                        check=True,
                    )
        for rp in rpaths:
            if not rp.startswith("@"):
                subprocess.run(
                    ["/usr/bin/install_name_tool", "-delete_rpath", rp, str(dest)],
                    check=False,
                )

    # Rewrite main executable deps and rpaths
    exe_deps, exe_rpaths = otool_deps(exe_path)
    for dep in exe_deps:
        if is_system(dep):
            continue
        dep_name = pathlib.Path(dep).name
        if dep_name in copied:
            new_ref = f"@executable_path/../Frameworks/{dep_name}"
            if dep != new_ref:
                subprocess.run(
                    ["/usr/bin/install_name_tool", "-change", dep, new_ref, str(exe_path)],
                    check=True,
                )
    for rp in exe_rpaths:
        if rp != "@executable_path/../Frameworks":
            subprocess.run(
                ["/usr/bin/install_name_tool", "-delete_rpath", rp, str(exe_path)],
                check=False,
            )
    if "@executable_path/../Frameworks" not in exe_rpaths:
        subprocess.run(
            ["/usr/bin/install_name_tool", "-add_rpath", "@executable_path/../Frameworks", str(exe_path)],
            check=True,
        )

    # Verify zero non-system external paths remain
    for target in [exe_path] + sorted(frameworks_dir.glob("*.dylib")):
        deps, _ = otool_deps(target)
        for dep in deps:
            if is_system(dep):
                continue
            if not (dep.startswith("@executable_path/../Frameworks/") or dep.startswith("@loader_path/")):
                print(f"error: unbundled dylib reference in {target.name}: {dep}", file=sys.stderr)
                return 1
        subprocess.run(["/usr/bin/codesign", "--force", "--sign", "-", str(target)], check=True)

    print(f"Bundled {len(copied)} dylibs into {frameworks_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
