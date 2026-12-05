#!/usr/bin/env python3
"""Find literal callbacks passed to Medieval II's strided callback loop."""

import re
import struct
import sys
from pathlib import Path


def u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def pe_sections(image: Path):
    data = image.read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit(f"callback discovery: not a PE image: {image}")
    pe = u32(data, 0x3C)
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit(f"callback discovery: invalid PE image: {image}")
    count = u16(data, pe + 6)
    optional_size = u16(data, pe + 20)
    optional = pe + 24
    if u16(data, optional) != 0x10B:
        raise SystemExit("callback discovery: expected a PE32 game executable")
    image_base = u32(data, optional + 28)
    sections = []
    for index in range(count):
        header = optional + optional_size + index * 40
        rva = u32(data, header + 12)
        raw_size = u32(data, header + 16)
        raw_offset = u32(data, header + 20)
        characteristics = u32(data, header + 36)
        if raw_size and raw_offset + raw_size <= len(data):
            start = image_base + rva
            sections.append(
                (start, start + raw_size, raw_offset, bool(characteristics & 0x20000000))
            )
    return data, sections


def main() -> None:
    if len(sys.argv) < 3:
        raise SystemExit("usage: discover-loop-callback-roots.py <game PE> <lifted C++ dir> "
                         "[lifted DLL PE...]")
    image = Path(sys.argv[1])
    generated = Path(sys.argv[2])
    image_data, sections = pe_sections(image)
    # Lifted DLLs: a code-address immediate in their lifted code (e.g.
    # MSVCR71's `mov eax, offset _cfltcvt` 7C342004, stored into the
    # _cfltcvt_tab that sprintf's %e/%f/%g call through) is a root too.
    module_code = []
    for module in sys.argv[3:]:
        _, module_sections = pe_sections(Path(module))
        module_code += [(start, end) for start, end, _, executable in module_sections if executable]

    def in_module_code(va: int) -> bool:
        return any(start <= va < end for start, end in module_code)

    def is_code(va: int) -> bool:
        return any(start <= va < end and executable for start, end, _, executable in sections)

    def read_u32_va(va: int):
        for start, end, raw_offset, _ in sections:
            if start <= va and va + 4 <= end:
                return u32(image_data, raw_offset + va - start)
        return None

    def is_function_start(va: int) -> bool:
        """Strict compiled-function start in the EXE's executable section."""
        for start, end, raw_offset, executable in sections:
            if executable and start + 3 <= va < end:
                o = raw_offset + va - start
                # Also MSVC's packed 10-byte thunks, `mov ecx|eax, imm32;
                # jmp rel32`: atexit destructor stubs (pushed for atexit,
                # e.g. 012E654A) and __ehhandler stubs.
                thunk = image_data[o] in (0xB8, 0xB9) and image_data[o + 5] == 0xE9
                return (va % 16 == 0 or image_data[o - 1] in (0xCC, 0x90, 0xC3)
                        or image_data[o - 3] == 0xC2 or thunk)
        return False

    # Any code address used as an immediate (push, mov to memory or register):
    # SEH/C++ EH handler funclets, atexit callbacks, functor invokers stored
    # into objects (e.g. 00407CD0 at [obj+8]). The upstream lifter's default
    # mode roots these too; here only strict function starts count.
    immediate_re = re.compile(
        r"// [0-9A-Fa-f]{8} (?:push|mov [^,]+,) 0x([0-9A-Fa-f]{6,8})$"
    )
    immediate_targets = 0
    # Jump tables the lifter could not bound: `jmp [reg*4+table]` emitted as a
    # runtime Dispatch rather than a switch (e.g. the static CRT's copy
    # routines, 011CD677). Entries read forward while they are code within
    # 64 KiB of the jump, and up to 16 backward (negated indices).
    table_jmp_re = re.compile(
        r"// ([0-9A-Fa-f]{8}) jmp \[e[a-z]{2}\*4\+0x([0-9A-Fa-f]+)\]$"
    )
    pending_table = None  # (site, table, lines left)
    dispatch_tables = 0

    def table_targets(site: int, table: int):
        found = []
        near = lambda v: v is not None and is_code(v) and abs(v - site) < 0x10000
        slot = table
        while near(value := read_u32_va(slot)):
            found.append(value)
            slot += 4
        slot = table - 4
        for _ in range(16):
            value = read_u32_va(slot)
            if not near(value):
                break
            found.append(value)
            slot -= 4
        return found

    function_re = re.compile(r"^// f_([0-9A-Fa-f]{8})$")
    push_re = re.compile(
        r"// [0-9A-Fa-f]{8} push (0x[0-9A-Fa-f]+|[A-Za-z][A-Za-z0-9]*)"
    )
    store_re = re.compile(
        r"// [0-9A-Fa-f]{8} mov (?:dword ptr )?\[0x[0-9A-Fa-f]+\], "
        r"0x([0-9A-Fa-f]+)"
    )
    call_re = re.compile(r"// [0-9A-Fa-f]{8} call(?:\s+(.*))?$")
    roots: set[int] = set()
    call_sites = 0
    pair_sites = 0
    simple_loop_sites = 0
    simple_loop_roots = 0
    indirect_sites = 0
    stored_targets = 0

    for source in sorted(generated.glob("gen_*.cpp")):
        pushes: list[str] = []
        for line in source.read_text(errors="replace").splitlines():
            if function_re.match(line.strip()):
                pushes.clear()
                continue
            jumped = table_jmp_re.search(line)
            if jumped:
                pending_table = (int(jumped.group(1), 16), int(jumped.group(2), 16), 4)
            elif pending_table:
                if "::recomp::Dispatch(" in line:
                    roots.update(table_targets(pending_table[0], pending_table[1]))
                    dispatch_tables += 1
                    pending_table = None
                elif "switch (" in line or pending_table[2] <= 1:
                    pending_table = None
                else:
                    pending_table = (pending_table[0], pending_table[1], pending_table[2] - 1)
            immediate = immediate_re.search(line)
            if immediate and (is_function_start(int(immediate.group(1), 16)) or
                              in_module_code(int(immediate.group(1), 16))):
                roots.add(int(immediate.group(1), 16))
                immediate_targets += 1
            stored = store_re.search(line)
            if stored:
                target = int(stored.group(1), 16)
                if is_code(target):
                    roots.add(target)
                    stored_targets += 1
            call = call_re.search(line)
            if call:
                target = call.group(1) or ""
                direct = re.fullmatch(r"0x([0-9A-Fa-f]+)", target.strip())
                if direct and int(direct.group(1), 16) == 0x011D3CD4:
                    call_sites += 1
                    args = pushes[-5:]
                    if len(args) == 5 and args[-4].startswith("0x") and args[-5].startswith("0x"):
                        callback = int(args[-4], 16)
                        cleanup = int(args[-5], 16)
                        if callback and is_code(callback) and (cleanup == 0 or is_code(cleanup)):
                            roots.add(callback)
                            if cleanup:
                                roots.add(cleanup)
                            pair_sites += 1
                elif direct and int(direct.group(1), 16) == 0x00401010:
                    simple_loop_sites += 1
                    args = pushes[-4:]
                    if len(args) == 4 and args[-4].startswith("0x"):
                        callback = int(args[-4], 16)
                        if callback and is_code(callback):
                            roots.add(callback)
                            simple_loop_roots += 1
                else:
                    slot = re.fullmatch(r"\[0x([0-9A-Fa-f]+)\]", target.strip())
                    if slot:
                        callback = read_u32_va(int(slot.group(1), 16))
                        if callback and is_code(callback):
                            roots.add(callback)
                            indirect_sites += 1
                pushes.clear()
                continue
            pushed = push_re.search(line)
            if pushed:
                pushes.append(pushed.group(1))

    print(
        f"callback discovery: {call_sites} strided-loop callsites, "
        f"{pair_sites} verified literal callback pairs, {indirect_sites} "
        f"static indirect targets, {simple_loop_sites} simple-loop calls "
        f"({simple_loop_roots} literal callback roots), {stored_targets} "
        f"stored code pointers, {immediate_targets} code immediates, "
        f"{dispatch_tables} unbounded jump tables, "
        f"{len(roots)} unique roots",
        file=sys.stderr,
    )
    for address in sorted(roots):
        print(f"{address:08X}")


if __name__ == "__main__":
    main()
