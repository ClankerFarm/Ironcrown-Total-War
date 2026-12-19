#!/usr/bin/env python3
"""Intersect HLE/module gaps with IAT slots referenced by lifted code."""

from __future__ import annotations

import collections
import pathlib
import re
import sys

ORDINAL_LEGACY_RE = re.compile(r"^#ordinal-(\d+)$", re.IGNORECASE)
COVERAGE_HEADING_RE = re.compile(r"([^\s].*): \d+ unmatched")
PROVENANCE_SUFFIX_RE = re.compile(r"\s+\[[^\]]+\]\s*$")
REACHABLE_MODULE_RE = re.compile(r"([^\s:]+): \d+ referenced import slots")
REACHABLE_ROW_RE = re.compile(r"^\s+([^!]+)!(.+?)\s+@\s+[0-9A-Fa-f]+\s*$")


def normalize_symbol(name: str) -> str:
    """Normalize import/export symbols to the runtime's #N ordinal format."""
    sym = name.strip()
    match = ORDINAL_LEGACY_RE.fullmatch(sym)
    if match:
        return f"#{match.group(1)}"
    return sym


def main() -> int:
    if len(sys.argv) < 3:
        print(
            "Usage: summarize-reachable-gaps.py <coverage report> "
            "<reachable-import report> [<reachable-import report> ...]",
            file=sys.stderr,
        )
        return 2

    coverage_path = pathlib.Path(sys.argv[1])
    reachable_paths = [pathlib.Path(arg) for arg in sys.argv[2:]]
    if not coverage_path.is_file() or any(not p.is_file() for p in reachable_paths):
        print("Coverage report or reachable-import report does not exist", file=sys.stderr)
        return 2

    gaps: dict[tuple[str, str], str] = {}
    current_dll = ""
    for line in coverage_path.read_text(errors="replace").splitlines():
        heading = COVERAGE_HEADING_RE.fullmatch(line)
        if heading:
            current_dll = heading.group(1).lower()
        elif line.startswith("  ") and current_dll:
            raw = PROVENANCE_SUFFIX_RE.sub("", line.strip())
            sym = normalize_symbol(raw)
            if sym:
                gaps.setdefault((current_dll, sym.lower()), sym)
        else:
            current_dll = ""

    active: dict[tuple[str, str], str] = {}
    active_modules: dict[tuple[str, str], list[str]] = collections.defaultdict(list)
    for path in reachable_paths:
        current_module = ""
        for line in path.read_text(errors="replace").splitlines():
            mod_heading = REACHABLE_MODULE_RE.fullmatch(line.strip())
            if mod_heading:
                current_module = mod_heading.group(1)
                continue
            row = REACHABLE_ROW_RE.match(line)
            if row:
                dll = row.group(1).strip().lower()
                sym = normalize_symbol(row.group(2))
                key = (dll, sym.lower())
                active.setdefault(key, sym)
                if current_module and current_module not in active_modules[key]:
                    active_modules[key].append(current_module)

    by_dll: dict[str, list[tuple[str, list[str]]]] = collections.defaultdict(list)
    per_module_counts: collections.Counter[str] = collections.Counter()
    for key in sorted(gaps.keys() & active.keys()):
        dll = key[0]
        display = active[key] or gaps[key]
        mods = active_modules.get(key, [])
        by_dll[dll].append((display, mods))
        for mod in mods:
            per_module_counts[mod] += 1

    total = sum(len(items) for items in by_dll.values())
    print(f"referenced imports with no HLE or lifted-module match: {total}")
    if per_module_counts:
        summary = ", ".join(
            f"{mod} ({count})" for mod, count in sorted(per_module_counts.items())
        )
        print(f"by lifted module: {summary}")
    for dll, items in sorted(by_dll.items()):
        print(f"\n{dll}: {len(items)}")
        for display, mods in sorted(items, key=lambda item: (item[0].lower(), item[0])):
            tag = f" [{', '.join(mods)}]" if mods else ""
            print(f"  {display}{tag}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
