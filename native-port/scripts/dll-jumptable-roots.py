#!/usr/bin/env python3
"""Print targets of `jmp dword ptr [reg*4 + table]` jump tables in a PE32.

The lifter recovers switch tables it can bound; MSVCR71's hand-written copy
routines (memcpy/memmove tails, e.g. 7C342B45 `jmp [edx*4+7C342C70]` and
7C342B4E `neg ecx; jmp [ecx*4+7C342C1C]`) index tables it cannot, and each
missing target stopped startup separately. For every FF 24 <SIB scale 4,
no base> disp32 instruction whose table lies in the image, entries are read
forward from the table until a DWORD is not a code address within 64 KiB of
the jump, and backward (negated indices) up to 16 entries with the same
rule. Intended for the lifted DLLs; the EXE's switches are Ghidra's.

usage: dll-jumptable-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path

NEAR = 0x10000
BACKWARD = 16


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: dll-jumptable-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("dll-jumptable-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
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
            sections.append((start, start + raw_size, raw_offset, bool(characteristics & 0x20000000)))

    def u32(va):
        for start, end, raw, _ in sections:
            if start <= va and va + 4 <= end:
                return struct.unpack_from("<I", data, raw + va - start)[0]
        return None

    def is_code(va):
        return any(start <= va < end and ex for start, end, _, ex in sections)

    roots, sites = [], 0
    for start, end, raw, executable in sections:
        if not executable:
            continue
        o = raw
        limit = raw + (end - start) - 7
        while True:
            o = data.find(b"\xFF\x24", o, limit)
            if o < 0:
                break
            sib = data[o + 2]
            site = start + o - raw
            o += 1
            # SIB: scale 4 (bits 7-6 = 10), base 101 (disp32, no base), index != 100.
            if sib >> 6 != 2 or sib & 7 != 5 or (sib >> 3) & 7 == 4:
                continue
            table = struct.unpack_from("<I", data, o + 2)[0]
            if u32(table) is None:
                continue

            def near_code(value):
                return value is not None and is_code(value) and abs(value - site) < NEAR

            found = []
            slot = table
            if not near_code(u32(slot)):
                slot = table + 4
            while near_code(value := u32(slot)):
                found.append(value)
                slot += 4
            slot = table - 4
            for _ in range(BACKWARD):
                value = u32(slot)
                if not near_code(value):
                    break
                found.append(value)
                slot -= 4
            if found:
                sites += 1
                roots.extend(found)

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"jumptable_sites={sites} unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
