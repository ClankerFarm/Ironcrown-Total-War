#!/usr/bin/env python3
"""Print method roots of every MSVC RTTI-described vtable in a PE32 image.

An MSVC x86 vtable is preceded by a DWORD pointing to its
RTTICompleteObjectLocator (signature 0, offset, cdOffset, TypeDescriptor VA,
ClassHierarchyDescriptor VA). The TypeDescriptor's name begins with ".?A".
The vtable then holds consecutive pointers into executable code and ends at
the first DWORD that is not a file-backed executable address (normally the
next vtable's locator pointer). Only structurally validated vtables are used;
nothing is inferred from arbitrary data.

usage: rtti-vtable-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


def fail(message: str) -> "NoReturn":
    raise SystemExit(f"rtti-vtable-roots: {message}")


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        fail("usage: rtti-vtable-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        fail("not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        fail("invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        fail("expected a PE32 image")
    image_base, = struct.unpack_from("<I", data, optional + 28)

    sections = []
    for index in range(count):
        header = optional + optional_size + index * 40
        name = data[header : header + 8].split(b"\0", 1)[0].decode("ascii", "replace")
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if raw_size and raw_offset + raw_size <= len(data):
            start = image_base + rva
            sections.append((name, start, start + raw_size, raw_offset,
                             bool(characteristics & 0x20000000)))

    def section_of(va: int):
        for s in sections:
            if s[1] <= va and va + 4 <= s[2]:
                return s
        return None

    def read(va: int):
        s = section_of(va)
        return None if s is None else struct.unpack_from("<I", data, s[3] + va - s[1])[0]

    def is_code(va: int) -> bool:
        """A plausible compiled function start in an executable section.

        Tables can be followed directly by short strings ("gfx\\0") whose
        values fall inside .text, so require what MSVC emits at a function
        start: 16-byte alignment, int3/nop padding or a ret before it, or an
        import thunk (jmp dword ptr [IAT], FF 25).
        """
        s = section_of(va)
        if s is None or not s[4] or va - 3 < s[1]:
            return False
        offset = s[3] + va - s[1]
        before = data[offset - 1]
        if (va % 16 == 0 or before in (0xCC, 0x90, 0xC3)
                or data[offset - 3] == 0xC2 or data[offset : offset + 2] == b"\xFF\x25"):
            return True
        # Densely packed DLL code (MSVCP71) has no padding between functions.
        # Accept an unpadded target unless its value reads as data: a short
        # NUL-terminated ASCII string, two UTF-16 characters, or a repeated
        # byte.
        raw = va.to_bytes(4, "little")
        ascii_string = raw[3] == 0 and all(0x20 <= b < 0x7F for b in raw[:3])
        wide_string = raw[1] == 0 and raw[3] == 0 and all(0x20 <= b < 0x7F for b in raw[::2])
        return not (ascii_string or wide_string) and len(set(raw)) > 1

    def is_locator(va: int) -> bool:
        s = section_of(va)
        if s is None or s[4] or va % 4:
            return False
        fields = [read(va + 4 * i) for i in range(5)]
        if None in fields or fields[0] != 0:
            return False
        type_desc, hierarchy = fields[3], fields[4]
        if section_of(type_desc) is None or section_of(hierarchy) is None:
            return False
        ts = section_of(type_desc)
        name_off = ts[3] + type_desc + 8 - ts[1]
        if data[name_off : name_off + 3] != b".?A":
            return False
        # ClassHierarchyDescriptor: signature 0, attributes, numBaseClasses, array VA.
        if read(hierarchy) != 0:
            return False
        bases = read(hierarchy + 8)
        array = read(hierarchy + 12)
        return bases is not None and 0 < bases < 4096 and array is not None and section_of(array) is not None

    roots = []
    tables = 0
    for name, start, end, raw_offset, executable in sections:
        if executable:
            continue
        for va in range(start, end - 4, 4):
            locator = struct.unpack_from("<I", data, raw_offset + va - start)[0]
            if not is_locator(locator):
                continue
            slot = va + 4
            methods = []
            while True:
                target = read(slot)
                if target is None or not is_code(target):
                    break
                methods.append(target)
                slot += 4
            if methods:
                tables += 1
                roots.extend(methods)

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"vtables={tables} slots={len(roots)} unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
