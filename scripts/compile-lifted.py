#!/usr/bin/env python3
"""Compile lifted C++ units directly with clang++ and link against a pre-built Ironcrown SDK."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
import pathlib
import shutil
import subprocess
import sys

SYSTEM_PREFIXES = ("/usr/lib/", "/System/Library/")


def otool_deps(binary: pathlib.Path) -> list[str]:
    out = subprocess.check_output(["/usr/bin/otool", "-L", str(binary)], text=True)
    deps: list[str] = []
    for line in out.splitlines()[1:]:
        s = line.strip()
        if not s:
            continue
        dep = s.split(" (compatibility version")[0].strip()
        deps.append(dep)
    return deps


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lifted-dir", required=True, help="Directory with lifted *.cpp files")
    ap.add_argument("--sdk-dir", required=True, help="Directory containing pre-built Ironcrown SDK")
    ap.add_argument("--obj-dir", required=True, help="Object cache directory")
    ap.add_argument("--output", required=True, help="Output executable path")
    ap.add_argument("--clean", action="store_true", help="Recompile all object files from scratch")
    args = ap.parse_args()

    lifted_dir = pathlib.Path(args.lifted_dir).resolve()
    sdk_dir = pathlib.Path(args.sdk_dir).resolve()
    obj_dir = pathlib.Path(args.obj_dir).resolve()
    output = pathlib.Path(args.output).resolve()

    cxx = os.environ.get("CXX") or "/usr/bin/clang++"
    if not pathlib.Path(cxx).exists():
        found = shutil.which(cxx)
        if not found:
            print(f"error: C++ compiler not found: {cxx}", file=sys.stderr)
            return 1
        cxx = found

    cpp_files = sorted(lifted_dir.glob("*.cpp"))
    table_cpp = sdk_dir / "src" / "lifted_table.cpp"
    if not cpp_files or not (lifted_dir / "table.cpp").exists():
        print(f"error: lifted code missing in {lifted_dir}", file=sys.stderr)
        return 1
    if not table_cpp.exists():
        print(f"error: SDK missing {table_cpp}", file=sys.stderr)
        return 1
    cpp_files.append(table_cpp)

    compile_flags = [
        "-O2",
        "-g0",
        "-DNDEBUG",
        "-std=gnu++20",
        "-arch",
        "arm64",
        "-fno-strict-aliasing",
        "-fnon-call-exceptions",
        "-fno-stack-protector",
        "-ffp-contract=off",
        "-fno-fast-math",
        "-fno-omit-frame-pointer",
        "-mno-omit-leaf-frame-pointer",
        "-mcpu=apple-m1",
        f"-I{sdk_dir / 'include'}",
    ]

    manifest_path = sdk_dir / "sdk-manifest.json"
    manifest_bytes = b""
    if manifest_path.exists():
        raw_manifest = manifest_path.read_bytes()
        try:
            manifest_obj = json.loads(raw_manifest.decode("utf-8"))
            if isinstance(manifest_obj, dict):
                manifest_obj.pop("builtAt", None)
                manifest_obj.pop("patchesFingerprint", None)
                manifest_bytes = json.dumps(manifest_obj, sort_keys=True).encode("utf-8")
            else:
                manifest_bytes = raw_manifest
        except Exception:
            manifest_bytes = raw_manifest
    include_dir = sdk_dir / "include"
    header_hashes: list[str] = []
    if include_dir.is_dir():
        for hdr in sorted(p for p in include_dir.rglob("*") if p.is_file()):
            rel = hdr.relative_to(include_dir).as_posix()
            header_hashes.append(f"{rel}:{hashlib.sha256(hdr.read_bytes()).hexdigest()}")
    fp_hash = hashlib.sha256(
        ("\n".join([cxx, *compile_flags, *header_hashes]) + "\n").encode("utf-8") + manifest_bytes
    ).hexdigest()

    fp_file = obj_dir / ".flags-fp"
    if args.clean or not fp_file.exists() or fp_file.read_text(encoding="utf-8").strip() != fp_hash:
        if obj_dir.exists():
            shutil.rmtree(obj_dir)
        obj_dir.mkdir(parents=True, exist_ok=True)
        fp_file.write_text(fp_hash + "\n", encoding="utf-8")
    else:
        obj_dir.mkdir(parents=True, exist_ok=True)

    tasks: list[tuple[pathlib.Path, pathlib.Path, pathlib.Path, str]] = []
    obj_files: list[pathlib.Path] = []
    for src in cpp_files:
        name = "sdk_lifted_table.o" if src == table_cpp else f"{src.stem}.o"
        obj = obj_dir / name
        sha_file = obj_dir / f"{name}.sha256"
        src_sha = hashlib.sha256(src.read_bytes()).hexdigest()
        obj_files.append(obj)
        if obj.exists() and sha_file.exists() and sha_file.read_text(encoding="utf-8").strip() == src_sha:
            continue
        tasks.append((src, obj, sha_file, src_sha))

    total = len(cpp_files)
    cached = total - len(tasks)
    if tasks:
        print(
            f"Compiling {len(tasks)} lifted units with {pathlib.Path(cxx).name} "
            f"({cached} cached, {total} total)...",
            flush=True,
        )
    else:
        print(f"All {total} lifted object files up to date.", flush=True)

    def compile_one(pair: tuple[pathlib.Path, pathlib.Path, pathlib.Path, str]) -> None:
        src, obj, sha_file, src_sha = pair
        cmd = [cxx, *compile_flags, "-c", str(src), "-o", str(obj)]
        res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Failed compiling {src.name}:\n{res.stdout}")
        sha_file.write_text(src_sha + "\n", encoding="utf-8")

    if tasks:
        workers = os.cpu_count() or 4
        completed = 0
        with ThreadPoolExecutor(max_workers=workers) as pool:
            futures = [pool.submit(compile_one, t) for t in tasks]
            for fut in as_completed(futures):
                fut.result()
                completed += 1
                if completed % 25 == 0 or completed == len(tasks):
                    print(f"Compiled {completed}/{len(tasks)} lifted units...", flush=True)

    rsp_file = obj_dir / "objs.rsp"
    rsp_lines = [f'"{str(o)}"' for o in obj_files]
    rsp_file.write_text("\n".join(rsp_lines) + "\n", encoding="utf-8")

    port_lib = sdk_dir / "lib" / "libironcrown_port.a"
    direct_dylibs_file = sdk_dir / "direct-dylibs.txt"
    if not port_lib.exists() or not direct_dylibs_file.exists():
        print(f"error: incomplete SDK at {sdk_dir}", file=sys.stderr)
        return 1

    direct_dylibs = [
        sdk_dir / "Frameworks" / line.strip()
        for line in direct_dylibs_file.read_text(encoding="utf-8").splitlines()
        if line.strip()
    ]
    for dl in direct_dylibs:
        if not dl.exists():
            print(f"error: missing SDK framework dylib: {dl}", file=sys.stderr)
            return 1

    output.parent.mkdir(parents=True, exist_ok=True)
    link_cmd = [
        cxx,
        "-O2",
        "-arch",
        "arm64",
        "-Wl,-search_paths_first",
        "-Wl,-headerpad_max_install_names",
        "-Wl,-rpath,@executable_path/../Frameworks",
        f"@{rsp_file}",
        f"-Wl,-force_load,{port_lib}",
        "-framework",
        "Cocoa",
        "-framework",
        "QuartzCore",
        *[str(dl) for dl in direct_dylibs],
        "-o",
        str(output),
    ]
    print(f"Linking {output.name}...", flush=True)
    subprocess.run(link_cmd, check=True)

    for dep in otool_deps(output):
        if dep.startswith(SYSTEM_PREFIXES):
            continue
        if dep.startswith("@loader_path/"):
            bname = dep[len("@loader_path/"):]
            subprocess.run(
                [
                    "/usr/bin/install_name_tool",
                    "-change",
                    dep,
                    f"@executable_path/../Frameworks/{bname}",
                    str(output),
                ],
                check=True,
            )

    for dep in otool_deps(output):
        if dep.startswith(SYSTEM_PREFIXES):
            continue
        if not dep.startswith("@executable_path/../Frameworks/"):
            print(f"error: unexpected non-bundled dependency in {output.name}: {dep}", file=sys.stderr)
            return 1

    subprocess.run(["/usr/bin/codesign", "--force", "--sign", "-", str(output)], check=True)
    print(f"Linked and signed {output}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
