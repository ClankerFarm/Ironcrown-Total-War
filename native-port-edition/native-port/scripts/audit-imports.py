#!/usr/bin/env python3
"""Compare Windows PE / TSV import tables with x86recomp HLE registrations."""

from __future__ import annotations

import argparse
import collections
import pathlib
import re
import subprocess
import sys

ORDINAL_LEGACY_RE = re.compile(r"^#ordinal-(\d+)$", re.IGNORECASE)
HLE_MACRO_RE = re.compile(
    r'\bHLE(?:64|_NAMED|_NAMED_X)?\s*\(\s*"([^"]+)"\s*,\s*'
    r'(?:"([^"]+)"|([A-Za-z_]\w*))\s*,'
)
REGISTRAR_RE = re.compile(
    r'\b(?:Registrar|DataExport)\s+[A-Za-z_]\w*\s*\{\s*"([^"]+)"\s*,\s*"([^"]+)"'
)


def normalize_symbol(name: str) -> str:
    """Normalize import/export symbols to the runtime's #N ordinal format."""
    sym = name.strip()
    match = ORDINAL_LEGACY_RE.fullmatch(sym)
    if match:
        return f"#{match.group(1)}"
    return sym


def read_imports_tsv(path: pathlib.Path) -> tuple[int, dict[tuple[str, str], str]]:
    """Read an extracted pe_symbols.py imports.tsv file."""
    imports: dict[tuple[str, str], str] = {}
    entries = 0
    for line in path.read_text(errors="replace").splitlines()[1:]:
        if not line.strip():
            continue
        fields = line.split("\t")
        if len(fields) < 3:
            continue
        dll = fields[1].strip().lower()
        sym = normalize_symbol(fields[2])
        if not dll or not sym:
            continue
        entries += 1
        imports.setdefault((dll, sym.lower()), sym)
    return entries, imports


def read_imports_pe(path: pathlib.Path) -> tuple[int, dict[tuple[str, str], str]]:
    """Read a PE binary's import table via llvm-objdump using runtime #N ordinals."""
    output = subprocess.run(
        ["xcrun", "llvm-objdump", "-p", str(path)],
        check=True,
        text=True,
        capture_output=True,
    ).stdout
    imports: dict[tuple[str, str], str] = {}
    entries = 0
    current_dll = ""
    in_names = False
    for line in output.splitlines():
        stripped = line.strip()
        if stripped == "The Import Tables:":
            in_names = False
            continue
        if stripped.startswith("Export Table:"):
            break
        if stripped.startswith("lookup "):
            in_names = False
            continue
        dll = re.search(r"DLL Name:\s*(\S+)", line)
        if dll:
            current_dll = dll.group(1).lower()
            in_names = False
            continue
        if stripped == "Hint/Ord  Name":
            in_names = True
            continue
        if in_names and current_dll:
            match = re.match(r"\s*\d+\s+(.+?)\s*$", line)
            if match:
                sym = normalize_symbol(match.group(1))
                entries += 1
                imports.setdefault((current_dll, sym.lower()), sym)
            else:
                ordinal = re.match(r"\s*(\d+)\s*$", line)
                if ordinal:
                    sym = f"#{ordinal.group(1)}"
                    entries += 1
                    imports.setdefault((current_dll, sym.lower()), sym)
    return entries, imports


def read_imports(path: pathlib.Path) -> tuple[int, dict[tuple[str, str], str]]:
    if path.suffix.lower() == ".tsv":
        return read_imports_tsv(path)
    return read_imports_pe(path)


def read_hle_handlers(hle_sources: list[pathlib.Path]) -> set[tuple[str, str]]:
    """Collect registered HLE (dll, export) pairs for case-insensitive matching."""
    handlers: set[tuple[str, str]] = set()
    for hle_source in hle_sources:
        if not hle_source.is_dir():
            continue
        for path in hle_source.rglob("*.cpp"):
            content = path.read_text(errors="replace")
            for match in HLE_MACRO_RE.finditer(content):
                dll = match.group(1).lower()
                name = normalize_symbol(match.group(2) or match.group(3)).lower()
                handlers.add((dll, name))
            for match in REGISTRAR_RE.finditer(content):
                dll = match.group(1).lower()
                name = normalize_symbol(match.group(2)).lower()
                handlers.add((dll, name))
    return handlers


def read_lifted_exports(path: pathlib.Path) -> set[str]:
    names: set[str] = set()
    for line in path.read_text(errors="replace").splitlines()[1:]:
        fields = line.split("\t")
        if len(fields) >= 3:
            sym = normalize_symbol(fields[2])
            if sym:
                names.add(sym.lower())
    return names


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Compare Windows PE / TSV import tables with x86recomp HLE registrations."
    )
    parser.add_argument(
        "target",
        help="Main executable (PE) or extracted imports.tsv",
    )
    parser.add_argument(
        "x86recomp_dir",
        help="Path to x86recomp source directory",
    )
    parser.add_argument(
        "lifted_modules",
        nargs="*",
        metavar="dll=exports.tsv",
        help="Lifted module export maps; sibling imports.tsv files are audited automatically",
    )
    parser.add_argument(
        "--name",
        default="",
        help="Display name for the main target module (useful when passing imports.tsv)",
    )
    parser.add_argument(
        "--lifted-imports",
        action="append",
        default=[],
        metavar="dll=imports.tsv|pe",
        help="Explicit import table for an additional lifted module",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)

    target = pathlib.Path(args.target)
    hle_root = pathlib.Path(args.x86recomp_dir) / "src/runtime/hle"
    if not target.is_file() or not hle_root.is_dir():
        print("Target import source or runtime HLE directory does not exist", file=sys.stderr)
        return 2

    primary_name = args.name.strip() or (
        "medieval2.exe" if target.name.lower() == "imports.tsv" else target.name
    )

    lifted_exports: dict[str, set[str]] = {}
    module_sources: list[tuple[str, pathlib.Path]] = [(primary_name, target)]
    seen_module_names: set[str] = {primary_name.lower()}

    for spec in args.lifted_modules:
        dll, sep, tsv = spec.partition("=")
        tsv_path = pathlib.Path(tsv)
        if not sep or not tsv_path.is_file():
            print(f"Invalid lifted module export map: {spec}", file=sys.stderr)
            return 2
        dll_lower = dll.lower()
        lifted_exports[dll_lower] = read_lifted_exports(tsv_path)
        sibling_imports = tsv_path.with_name("imports.tsv")
        if sibling_imports.is_file() and dll_lower not in seen_module_names:
            module_sources.append((dll_lower, sibling_imports))
            seen_module_names.add(dll_lower)

    for spec in args.lifted_imports:
        dll, sep, imp = spec.partition("=")
        imp_path = pathlib.Path(imp)
        if not sep or not imp_path.is_file():
            print(f"Invalid lifted module import map: {spec}", file=sys.stderr)
            return 2
        dll_lower = dll.lower()
        if dll_lower not in seen_module_names:
            module_sources.append((dll_lower, imp_path))
            seen_module_names.add(dll_lower)

    handlers = read_hle_handlers(
        [hle_root, pathlib.Path(__file__).resolve().parents[1] / "src"]
    )

    total_entries = 0
    combined_imports: dict[tuple[str, str], str] = {}
    unmatched_importers: dict[tuple[str, str], list[str]] = collections.defaultdict(list)
    module_stats: list[tuple[str, int, int, int, int, int]] = []

    for mod_name, imp_path in module_sources:
        entries, mod_imports = read_imports(imp_path)
        total_entries += entries
        mod_hle = 0
        mod_lifted = 0
        mod_unmatched = 0
        for key, display in sorted(mod_imports.items()):
            dll, sym_lower = key
            combined_imports.setdefault(key, display)
            if key in handlers:
                mod_hle += 1
            elif sym_lower in lifted_exports.get(dll, set()):
                mod_lifted += 1
            else:
                mod_unmatched += 1
                if mod_name not in unmatched_importers[key]:
                    unmatched_importers[key].append(mod_name)
        module_stats.append(
            (mod_name, entries, len(mod_imports), mod_hle, mod_lifted, mod_unmatched)
        )

    combined_hle = 0
    combined_lifted = 0
    missing_by_dll: dict[str, list[tuple[str, list[str]]]] = collections.defaultdict(list)
    for key, display in sorted(combined_imports.items()):
        dll, sym_lower = key
        if key in handlers:
            combined_hle += 1
        elif sym_lower in lifted_exports.get(dll, set()):
            combined_lifted += 1
        else:
            missing_by_dll[dll].append((display, unmatched_importers[key]))

    unmatched_total = sum(len(items) for items in missing_by_dll.values())
    dll_count = len({dll for dll, _ in combined_imports})

    print(f"modules audited: {', '.join(name for name, *_ in module_stats)}")
    print(
        f"imports: {total_entries} entries; {len(combined_imports)} distinct names/ordinals "
        f"across {dll_count} DLLs"
    )
    print(f"HLE matches (case-insensitive): {combined_hle}")
    print(f"lifted-module matches: {combined_lifted}")
    print(f"unmatched imports: {unmatched_total}")
    print("\nper-module imports:")
    for mod_name, entries, distinct, mod_hle, mod_lifted, mod_unmatched in module_stats:
        print(
            f"  {mod_name}: {entries} entries; {distinct} distinct "
            f"({mod_hle} HLE, {mod_lifted} lifted, {mod_unmatched} unmatched)"
        )

    for dll, items in sorted(missing_by_dll.items()):
        print(f"\n{dll}: {len(items)} unmatched")
        for display, importers in sorted(items, key=lambda item: (item[0].lower(), item[0])):
            tag = f" [{', '.join(importers)}]" if len(module_stats) > 1 else ""
            print(f"  {display}{tag}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
