#!/usr/bin/env python3
"""Print non-null executable callbacks from an absolute-VA PE table range."""

import struct
import sys
from pathlib import Path


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"pe-callback-roots: {message}")


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def main() -> None:
    if len(sys.argv) != 4:
        fail("usage: pe-callback-roots.py <PE image> <start VA> <end VA>")
    path = Path(sys.argv[1])
    try:
        start = int(sys.argv[2], 16)
        end = int(sys.argv[3], 16)
    except ValueError:
        fail("table bounds must be hexadecimal VAs")
    if start >= end or start % 4 or end % 4:
        fail("table bounds must be aligned DWORD VAs with start < end")

    data = path.read_bytes()
    if data[:2] != b"MZ":
        fail(f"not a PE image: {path}")
    pe = u32(data, 0x3C)
    if data[pe : pe + 4] != b"PE\0\0":
        fail(f"invalid PE signature: {path}")
    section_count = u16(data, pe + 6)
    optional_size = u16(data, pe + 20)
    optional = pe + 24
    magic = u16(data, optional)
    if magic == 0x10B:
        image_base = u32(data, optional + 28)
    elif magic == 0x20B:
        image_base = struct.unpack_from("<Q", data, optional + 24)[0]
    else:
        fail(f"unsupported PE optional-header type: 0x{magic:X}")

    sections = []
    section_headers = optional + optional_size
    for index in range(section_count):
        offset = section_headers + index * 40
        name = data[offset : offset + 8].split(b"\0", 1)[0].decode("ascii", "replace")
        virtual_size, rva, raw_size, raw_offset = struct.unpack_from("<IIII", data, offset + 8)
        characteristics = u32(data, offset + 36)
        sections.append((name, image_base + rva, max(virtual_size, raw_size), raw_size, raw_offset, characteristics))

    table_section = next(
        (s for s in sections if s[1] <= start and end <= s[1] + s[3]), None
    )
    if table_section is None:
        fail(f"table 0x{start:08X}..0x{end:08X} is not file-backed by one PE section")
    _, table_va, _, _, table_offset, _ = table_section

    roots = []
    for address in range(start, end, 4):
        callback = u32(data, table_offset + address - table_va)
        if callback == 0:
            continue
        code_section = next(
            (
                s
                for s in sections
                if s[1] <= callback < s[1] + s[3] and (s[5] & 0x20000000)
            ),
            None,
        )
        if code_section is None:
            fail(f"table entry 0x{address:08X} points outside file-backed executable sections: 0x{callback:08X}")
        roots.append(callback)

    for callback in dict.fromkeys(roots):
        print(f"{callback:08X}")


if __name__ == "__main__":
    main()
