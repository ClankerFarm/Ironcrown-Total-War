#!/usr/bin/env python3
"""Print roots from runs of >= 2 adjacent code pointers in a PE32's data.

Covers vtables without RTTI locators and other static function-pointer
tables (e.g. medieval2.exe's 013F3FCC, bounded by strings). Every DWORD in a
run must be a strict function start in the executable section: 16-byte
aligned, after int3/nop/ret/ret-n, or an import thunk (FF 25). Measured on
medieval2.exe against a 72,575-function lift: 98% of run (>= 2) targets were
already known function entries, but only 4% of isolated single pointers were,
so singles are excluded. Only suitable for images whose compiler pads
functions (the main EXE, not MSVCP71).

usage: pointer-run-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: pointer-run-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("pointer-run-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit("pointer-run-roots: invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise SystemExit("pointer-run-roots: expected a PE32 image")
    image_base, = struct.unpack_from("<I", data, optional + 28)

    code, tables = [], []
    for index in range(count):
        header = optional + optional_size + index * 40
        name = data[header : header + 8].split(b"\0", 1)[0]
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if not raw_size or raw_offset + raw_size > len(data):
            continue
        section = (image_base + rva, image_base + rva + raw_size, raw_offset)
        if characteristics & 0x20000000:
            code.append(section)
        elif name in (b".rdata", b".data"):
            tables.append(section)

    def function_start(va: int) -> bool:
        for start, end, raw in code:
            if start + 3 <= va < end:
                o = raw + va - start
                return (va % 16 == 0 or data[o - 1] in (0xCC, 0x90, 0xC3)
                        or data[o - 3] == 0xC2 or data[o : o + 2] == b"\xFF\x25")
        return False

    roots, runs = [], 0
    for start, end, raw in tables:
        run = []
        for va in range(start, end + 4, 4):
            value = struct.unpack_from("<I", data, raw + va - start)[0] if va + 4 <= end else 0
            if function_start(value):
                run.append(value)
                continue
            if len(run) >= 2:
                runs += 1
                roots.extend(run)
            run = []

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"pointer_runs={runs} unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
