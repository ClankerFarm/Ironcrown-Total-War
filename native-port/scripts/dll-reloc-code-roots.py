#!/usr/bin/env python3
"""Print relocated function-start targets stored in non-executable PE32 data.

DLLs with relocations (granny2.dll, msvcr71.dll, msvcp71.dll) record every
absolute code pointer stored in .data / .rdata (for example dispatch tables
and function-pointer globals) in the PE base relocation directory. Walking
IMAGE_DIRECTORY_ENTRY_BASERELOC for IMAGE_REL_BASED_HIGHLOW entries whose site
lies in a non-executable section and whose 32-bit target is a strict function
start in a file-backed executable section surfaces those indirect call targets
without guessing.

usage: dll-reloc-code-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: dll-reloc-code-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("dll-reloc-code-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit("dll-reloc-code-roots: invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise SystemExit("dll-reloc-code-roots: expected a PE32 image")
    image_base, = struct.unpack_from("<I", data, optional + 28)
    num_rvas, = struct.unpack_from("<I", data, optional + 92)
    reloc_rva, reloc_size = (0, 0)
    if num_rvas > 5 and optional_size >= 96 + 6 * 8:
        reloc_rva, reloc_size = struct.unpack_from("<II", data, optional + 96 + 5 * 8)

    sections = []
    for index in range(count):
        header = optional + optional_size + index * 40
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if raw_size and raw_offset + raw_size <= len(data):
            start = image_base + rva
            sections.append(
                (start, start + raw_size, raw_offset, bool(characteristics & 0x20000000))
            )

    def locate(va: int, size: int = 4):
        for start, end, raw_offset, executable in sections:
            if start <= va and va + size <= end:
                return raw_offset + va - start, executable
        return None, False

    def is_function_start(va: int) -> bool:
        for start, end, raw_offset, executable in sections:
            if executable and start + 3 <= va < end:
                o = raw_offset + va - start
                return (
                    va % 16 == 0
                    or data[o - 1] in (0xCC, 0x90, 0xC3)
                    or data[o - 3] == 0xC2
                    or data[o : o + 2] == b"\xFF\x25"
                )
        return False

    roots, sites = [], 0
    if reloc_rva and reloc_size:
        reloc_off, _ = locate(image_base + reloc_rva, reloc_size)
        if reloc_off is not None:
            pos = reloc_off
            limit = reloc_off + reloc_size
            while pos + 8 <= limit:
                page_rva, block_size = struct.unpack_from("<II", data, pos)
                if block_size < 8 or pos + block_size > limit:
                    break
                for entry_off in range(pos + 8, pos + block_size, 2):
                    entry, = struct.unpack_from("<H", data, entry_off)
                    if (entry >> 12) != 3:  # IMAGE_REL_BASED_HIGHLOW
                        continue
                    site_va = image_base + page_rva + (entry & 0xFFF)
                    site_off, site_exec = locate(site_va, 4)
                    if site_off is None or site_exec:
                        continue
                    target_va, = struct.unpack_from("<I", data, site_off)
                    if is_function_start(target_va):
                        sites += 1
                        roots.append(target_va)
                pos += block_size

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"reloc_code_sites={sites} unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
