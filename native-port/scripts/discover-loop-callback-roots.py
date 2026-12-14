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
    num_rvas = u32(data, optional + 92)
    iat_range = (0, 0)
    if num_rvas > 12 and optional_size >= 96 + 13 * 8:
        iat_rva = u32(data, optional + 96 + 12 * 8)
        iat_size = u32(data, optional + 96 + 12 * 8 + 4)
        if iat_rva and iat_size:
            iat_range = (image_base + iat_rva, image_base + iat_rva + iat_size)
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
    return data, sections, iat_range


def extract_catch_handlers(data: bytes, sections: list[tuple[int, int, int, bool]]) -> set[int]:
    def offset_of(va: int, size: int = 4):
        for start, end, raw_offset, _ in sections:
            if start <= va and va + size <= end:
                return raw_offset + va - start
        return None

    def is_code_sec(va: int) -> bool:
        return any(start <= va < end and ex for start, end, _, ex in sections)

    def read_u32(va: int):
        o = offset_of(va)
        return None if o is None else u32(data, o)

    catches: set[int] = set()
    for start, end, raw_offset, executable in sections:
        if executable:
            continue
        for off in range(raw_offset, raw_offset + (end - start) - 32 + 1, 4):
            magic = u32(data, off)
            if not 0x19930520 <= magic <= 0x19930522:
                continue
            max_state = u32(data, off + 4)
            unwind_map = u32(data, off + 8)
            try_count = u32(data, off + 12)
            try_map = u32(data, off + 16)
            if max_state > 0x10000 or try_count == 0 or try_count > 0x1000:
                continue
            if max_state and offset_of(unwind_map, 8 * max_state) is None:
                continue
            if offset_of(try_map, 20 * try_count) is None:
                continue
            ok = True
            found: list[int] = []
            for block in range(try_count):
                catch_count = read_u32(try_map + 20 * block + 12)
                handlers = read_u32(try_map + 20 * block + 16)
                if catch_count is None or catch_count > 0x100 or (
                        catch_count and offset_of(handlers, 16 * catch_count) is None):
                    ok = False
                    break
                for index in range(catch_count):
                    handler = read_u32(handlers + 16 * index + 12)
                    if handler:
                        if not is_code_sec(handler):
                            ok = False
                            break
                        found.append(handler)
                if not ok:
                    break
            if ok:
                catches.update(found)
    return catches


def main() -> None:
    if len(sys.argv) < 3:
        raise SystemExit("usage: discover-loop-callback-roots.py <game PE> <lifted C++ dir> "
                         "[lifted DLL PE...]")
    image = Path(sys.argv[1])
    generated = Path(sys.argv[2])
    image_data, sections, iat_range = pe_sections(image)
    catch_handlers: dict[int, list[tuple[int, int, int, bool]]] = {}
    for c_va in extract_catch_handlers(image_data, sections):
        catch_handlers[c_va] = sections

    # Lifted DLLs: a code-address immediate in their lifted code (e.g.
    # MSVCR71's `mov eax, offset _cfltcvt` 7C342004, stored into the
    # _cfltcvt_tab that sprintf's %e/%f/%g call through) is a root too.
    module_code = []
    for module in sys.argv[3:]:
        mod_data, module_sections, _ = pe_sections(Path(module))
        module_code += [(start, end) for start, end, _, executable in module_sections if executable]
        for c_va in extract_catch_handlers(mod_data, module_sections):
            catch_handlers[c_va] = module_sections

    def in_module_code(va: int) -> bool:
        return any(start <= va < end for start, end in module_code)

    def is_code(va: int) -> bool:
        return any(start <= va < end and executable for start, end, _, executable in sections)

    def is_non_exec(va: int, size: int = 4) -> bool:
        return any(start <= va and va + size <= end and not executable
                   for start, end, _, executable in sections)

    def in_iat(va: int) -> bool:
        return iat_range[0] <= va < iat_range[1]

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

    def is_non_text_function_start(va: int) -> bool:
        """Function start in EXE .text, rejecting ASCII/UTF-16 string DWORDs."""
        if not is_function_start(va) and not (
            is_code(va) and any(
                executable and start <= va and va + 2 <= end
                and image_data[raw_offset + va - start : raw_offset + va - start + 2] == b"\xFF\x25"
                for start, end, raw_offset, executable in sections
            )
        ):
            return False
        raw = va.to_bytes(4, "little")
        ascii_string = raw[3] == 0 and all(0x20 <= b < 0x7F for b in raw[:3])
        wide_string = raw[1] == 0 and raw[3] == 0 and all(0x20 <= b < 0x7F for b in raw[::2])
        return not (ascii_string or wide_string)

    # Any code address used as an immediate (push, mov to memory or register):
    # SEH/C++ EH handler funclets, atexit callbacks, functor invokers stored
    # into objects (e.g. 00407CD0 at [obj+8]). The upstream lifter's default
    # mode roots these too; here only strict function starts count.
    immediate_re = re.compile(
        r"// [0-9A-Fa-f]{8} (?:push|mov [^,]+,) 0x([0-9A-Fa-f]{6,8})$"
    )
    and_imm_re = re.compile(
        r"// [0-9A-Fa-f]{8} and e[a-z]{2}, 0x([0-9A-Fa-f]{6,8})$"
    )
    vtable_store_re = re.compile(
        r"// [0-9A-Fa-f]{8} mov dword ptr \[e[a-z]{2}(?:\+0x[0-9A-Fa-f]+)?\], 0x([0-9A-Fa-f]{6,8})$"
    )
    global_load_re = re.compile(
        r"// [0-9A-Fa-f]{8} mov e[a-z]{2}, \[0x([0-9A-Fa-f]{6,8})\]$"
    )
    mov_eax_re = re.compile(
        r"// [0-9A-Fa-f]{8} mov eax, 0x([0-9A-Fa-f]{6,8})$"
    )
    tail_call_re = re.compile(r"LIFT_MUSTTAIL return f_([0-9A-Fa-f]{8})\(")
    func_def_re = re.compile(r"^void f_([0-9A-Fa-f]{8})\(::recomp::Ctx&")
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
    vtable_single_targets = 0
    global_targets = 0
    and_targets = 0
    catch_continuations = 0
    tail_calls: dict[int, list[int]] = {}
    mov_eax_imms: dict[int, list[int]] = {}

    for source in sorted(generated.glob("gen_*.cpp")):
        pushes: list[str] = []
        cur_fn: int | None = None
        for line in source.read_text(errors="replace").splitlines():
            fdef = func_def_re.match(line)
            if fdef:
                cur_fn = int(fdef.group(1), 16)
            elif line == "}":
                cur_fn = None
            if function_re.match(line.strip()):
                pushes.clear()
                continue
            if cur_fn is not None:
                tc = tail_call_re.search(line)
                if tc:
                    tail_calls.setdefault(cur_fn, []).append(int(tc.group(1), 16))
                me = mov_eax_re.search(line)
                if me:
                    mov_eax_imms.setdefault(cur_fn, []).append(int(me.group(1), 16))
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
            and_imm = and_imm_re.search(line)
            if and_imm:
                target = int(and_imm.group(1), 16)
                if in_module_code(target):
                    roots.add(target)
                    and_targets += 1
            vt_store = vtable_store_re.search(line)
            if vt_store:
                vt_va = int(vt_store.group(1), 16)
                if is_non_exec(vt_va) and not in_iat(vt_va):
                    slot = vt_va
                    while (target := read_u32_va(slot)) is not None and is_non_text_function_start(target):
                        roots.add(target)
                        vtable_single_targets += 1
                        slot += 4
            glob_load = global_load_re.search(line)
            if glob_load:
                slot_va = int(glob_load.group(1), 16)
                if is_non_exec(slot_va) and not in_iat(slot_va):
                    target = read_u32_va(slot_va)
                    if target is not None and (target & 0xFFFF) != 0 and is_non_text_function_start(target):
                        roots.add(target)
                        global_targets += 1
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

    # C++ EH catch handlers return mid-function continuation VAs in EAX.
    for c_va, img_secs in catch_handlers.items():
        seen = {c_va}
        stack = [c_va]
        while stack:
            u = stack.pop()
            for imm in mov_eax_imms.get(u, ()):
                if any(start <= imm < end and ex for start, end, _, ex in img_secs):
                    if imm not in roots:
                        catch_continuations += 1
                    roots.add(imm)
            for nxt in tail_calls.get(u, ()):
                if nxt not in seen:
                    seen.add(nxt)
                    stack.append(nxt)

    print(
        f"callback discovery: {call_sites} strided-loop callsites, "
        f"{pair_sites} verified literal callback pairs, {indirect_sites} "
        f"static indirect targets, {simple_loop_sites} simple-loop calls "
        f"({simple_loop_roots} literal callback roots), {stored_targets} "
        f"stored code pointers, {immediate_targets} code immediates, "
        f"{dispatch_tables} unbounded jump tables, "
        f"{catch_continuations} catch continuations, "
        f"{vtable_single_targets} vtable-store slots, "
        f"{global_targets} global pointers, {and_targets} and-mask targets, "
        f"{len(roots)} unique roots",
        file=sys.stderr,
    )
    for address in sorted(roots):
        print(f"{address:08X}")


if __name__ == "__main__":
    main()
