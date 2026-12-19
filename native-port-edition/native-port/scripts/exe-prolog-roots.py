#!/usr/bin/env python3
"""Print strictly validated 16-byte-aligned MSVC 7.1 function prologues in a PE32 EXE.

Closes static reachability gaps for indirectly called helper/member functions in
medieval2.exe that are omitted by RTTI vtables, pointer runs, and direct CALLs.
Only emits 16-byte-aligned .text addresses preceded by compiler function padding
(int3/nop/ret/ret-N) whose opening bytes match an unambiguous MSVC prologue.

usage: exe-prolog-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


_SECOND_AFTER_ALLOC = frozenset({0x33, 0x53, 0x55, 0x56, 0x57, 0x68, 0x6A, 0x89, 0x8B, 0x8D, 0xA1, 0xD9, 0xDD})
_PUSH_CALLEE = frozenset({0x53, 0x55, 0x56, 0x57})


def _looks_like_text(chunk: bytes) -> bool:
    if chunk == b"\x00" * len(chunk) or chunk == b"\xCC" * len(chunk) or chunk == b"\x90" * len(chunk):
        return True
    printable = sum(1 for b in chunk if 0x20 <= b <= 0x7E)
    return printable >= 12


def _matches_msvc_prologue(data: bytes, o: int, limit: int) -> bool:
    if o + 16 > limit:
        return False
    b0, b1, b2 = data[o], data[o + 1], data[o + 2]

    # push ebp; mov ebp, esp
    if b0 == 0x55 and b1 == 0x8B and b2 == 0xEC:
        return True

    # push -1; push <imm32>; mov eax, fs:[0]
    if data[o : o + 3] == b"\x6A\xFF\x68" and data[o + 7 : o + 13] == b"\x64\xA1\x00\x00\x00\x00":
        return True

    # sub esp, imm8 (frame setup) followed by standard register save or read
    if b0 == 0x83 and b1 == 0xEC and 0x04 <= b2 <= 0x7C and (b2 % 4 == 0):
        return data[o + 3] in _SECOND_AFTER_ALLOC

    # sub esp, imm32 (frame setup) followed by standard register save or read
    if b0 == 0x81 and b1 == 0xEC:
        imm32 = struct.unpack_from("<I", data, o + 2)[0]
        if 0x80 <= imm32 <= 0x100000 and (imm32 % 4 == 0):
            return data[o + 6] in _SECOND_AFTER_ALLOC

    # push ebx/ebp/esi/edi followed by multi-byte frame/this/arg setup or another callee-save push
    if b0 in _PUSH_CALLEE:
        if b1 in _PUSH_CALLEE and o + 3 < limit:
            if data[o + 2] in _PUSH_CALLEE or (data[o + 2] == 0x8B and data[o + 3] in (0xF1, 0xF9, 0xD9, 0x44, 0x54, 0x4C, 0x6C, 0x74)) or data[o + 2] in (0x83, 0x81):
                return True
        if b1 == 0x8B and b2 in (0xF1, 0xF9, 0xD9):  # mov esi/edi/ebx, ecx
            return True
        if b1 == 0x8B and b2 in (0x44, 0x4C, 0x54, 0x5C, 0x6C, 0x74, 0x7C) and data[o + 3] == 0x24:
            return True
        if (b1 == 0x83 and b2 == 0xEC and 0x04 <= data[o + 3] <= 0x7C and (data[o + 3] % 4 == 0)) or (b1 == 0x81 and b2 == 0xEC):
            return True

    return False


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: exe-prolog-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("exe-prolog-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit("exe-prolog-roots: invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise SystemExit("exe-prolog-roots: expected a PE32 image")
    image_base, = struct.unpack_from("<I", data, optional + 28)

    roots = []
    for index in range(count):
        header = optional + optional_size + index * 40
        name = data[header : header + 8].split(b"\0", 1)[0]
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if not raw_size or raw_offset + raw_size > len(data):
            continue
        if name != b".text" or not (characteristics & 0x20000000):
            continue
        sec_start = image_base + rva
        sec_end = sec_start + raw_size
        # Start at the first 16-byte-aligned VA inside .text (skip initial offset).
        first_va = (sec_start + 15) & ~15
        if first_va == sec_start:
            first_va += 16
        for va in range(first_va, sec_end - 16, 16):
            o = raw_offset + (va - sec_start)
            padded = (
                data[o - 1] in (0xCC, 0x90, 0xC3)
                or (o >= 3 and data[o - 3] == 0xC2 and data[o - 1] == 0x00)
            )
            if not padded:
                continue
            if _looks_like_text(data[o : o + 16]):
                continue
            if _matches_msvc_prologue(data, o, raw_offset + raw_size):
                roots.append(va)

    if len(sys.argv) == 3:
        print(f"exe_prolog_roots={len(roots)}", file=sys.stderr)
    for va in roots:
        print(f"{va:08X}")


if __name__ == "__main__":
    main()
