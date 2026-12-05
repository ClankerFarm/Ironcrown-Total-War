#!/usr/bin/env python3
"""Show PE imports whose IAT addresses occur in generated lifted code."""

from __future__ import annotations

import collections
import pathlib
import re
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print("Usage: audit-lifted-imports.py <imports.tsv> <generated directory>", file=sys.stderr)
        return 2
    imports_path, generated_dir = map(pathlib.Path, sys.argv[1:])
    if not imports_path.is_file() or not generated_dir.is_dir():
        print("Import map or generated directory does not exist", file=sys.stderr)
        return 2

    slots: dict[int, list[str]] = collections.defaultdict(list)
    for line in imports_path.read_text(errors="replace").splitlines()[1:]:
        fields = line.split("\t")
        if len(fields) != 3:
            continue
        va, dll, name = fields
        slots[int(va, 16)].append(f"{dll}!{name} @ {va}")

    hits: dict[str, list[str]] = collections.defaultdict(list)
    for path in generated_dir.glob("gen_*.cpp"):
        match = re.fullmatch(r"gen_([a-zA-Z0-9]+)_(\d+)\.cpp", path.name)
        module = "medieval2" if not match or match.group(1).isdigit() else match.group(1)
        text = path.read_text(errors="replace").upper()
        for match in re.finditer(r"0X([0-9A-F]+)\b", text):
            va = int(match.group(1), 16)
            for row in slots.get(va, ()):
                if row not in hits[module]:
                    hits[module].append(row)
    for module, rows in sorted(hits.items()):
        print(f"{module}: {len(rows)} referenced import slots")
        for row in rows:
            print(f"  {row}")
    print(f"referenced import slots: {sum(map(len, hits.values()))}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
