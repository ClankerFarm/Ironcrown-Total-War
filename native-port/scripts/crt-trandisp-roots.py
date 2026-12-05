#!/usr/bin/env python3
"""Print roots of MSVCR71's x87 transcendental dispatch tables.

The _CI* intrinsics (_CIfmod, _CIpow, _CIsin, ...) are stubs
    BA <table VA>   mov edx, offset table
    E9 <rel32>      jmp _trandisp1 / _trandisp2
and the dispatcher classifies the x87 operands and jumps through
[table + 0x10 + class] to a special-case handler (e.g. _CIfmod's
7C343D76, observed from 7C3456F5). Those handlers are not function entries,
so nothing else roots them. A table is a record in .data: a counted name at
+0, then consecutive code pointers from +0x10; the pointers run until the
first DWORD that is not inside an executable section.

usage: crt-trandisp-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: crt-trandisp-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("crt-trandisp-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit("crt-trandisp-roots: invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    image_base, = struct.unpack_from("<I", data, optional + 28)
    sections = []
    for index in range(count):
        header = optional + optional_size + index * 40
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if raw_size and raw_offset + raw_size <= len(data):
            start = image_base + rva
            sections.append((start, start + raw_size, raw_offset, bool(characteristics & 0x20000000),
                             bool(characteristics & 0x80000000)))

    def section(va):
        for s in sections:
            if s[0] <= va and va + 4 <= s[1]:
                return s
        return None

    def u32(va):
        s = section(va)
        return None if s is None else struct.unpack_from("<I", data, s[2] + va - s[0])[0]

    def is_code(va):
        s = section(va)
        return s is not None and s[3]

    roots, tables = [], 0
    for start, end, raw, executable, _ in sections:
        if not executable:
            continue
        o = raw
        limit = raw + (end - start) - 10
        while True:
            o = data.find(b"\xBA", o, limit)
            if o < 0:
                break
            table = struct.unpack_from("<I", data, o + 1)[0]
            jmp = data[o + 5]
            o += 1
            s = section(table)
            if jmp != 0xE9 or s is None or s[3] or not s[4]:  # writable data, not code
                continue
            target = start + (o + 4 - raw) + 5 + struct.unpack_from("<i", data, o + 5)[0]
            if not is_code(target):
                continue
            name_len = data[s[2] + table - s[0]]
            if not 1 <= name_len <= 12:
                continue
            name = data[s[2] + table - s[0] + 1 : s[2] + table - s[0] + 1 + name_len]
            if not name.isalnum():
                continue
            slot = table + 0x10
            found = []
            while (value := u32(slot)) is not None and is_code(value):
                found.append(value)
                slot += 4
            if found:
                tables += 1
                roots.extend(found)

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"trandisp_tables={tables} unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
