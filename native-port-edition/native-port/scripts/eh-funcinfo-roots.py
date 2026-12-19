#!/usr/bin/env python3
"""Print MSVC x86 C++ EH and SEH code roots of a PE32 image.

Covers three MSVC exception-handling mechanisms whose targets are invoked
indirectly by MSVCR71 (__CxxFrameHandler, __DestructExceptionObject,
BuildCatchObject, _except_handler3, _local_unwind2):
1. C++ EH __ehhandler$ stubs (B8 <FuncInfo> E9 <rel32>) -> UnwindMap actions
   and TryBlockMap catch handlers.
2. C++ EH ThrowInfo / CatchableTypeArray / CatchableType -> pmfnUnwind,
   pForwardCompat, and copyFunction destructors/copy constructors.
3. SEH SCOPETABLE entries reached via `push <eh3>; mov eax, fs:[0]; push eax`
   (either direct after `push <scopeTable>` or inside a `__SEH_prolog` helper
   called after `push <scopeTable>`) -> filterFunc and handlerFunc.

usage: eh-funcinfo-roots.py <PE image> [--stats]
"""

import struct
import sys
from pathlib import Path


def main() -> None:
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--stats"):
        raise SystemExit("usage: eh-funcinfo-roots.py <PE image> [--stats]")
    data = Path(sys.argv[1]).read_bytes()
    if data[:2] != b"MZ":
        raise SystemExit("eh-funcinfo-roots: not a PE image")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe : pe + 4] != b"PE\0\0":
        raise SystemExit("eh-funcinfo-roots: invalid PE signature")
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise SystemExit("eh-funcinfo-roots: expected a PE32 image")
    image_base, = struct.unpack_from("<I", data, optional + 28)

    sections = []
    for index in range(count):
        header = optional + optional_size + index * 40
        rva, raw_size, raw_offset = struct.unpack_from("<III", data, header + 12)
        characteristics, = struct.unpack_from("<I", data, header + 36)
        if raw_size and raw_offset + raw_size <= len(data):
            start = image_base + rva
            sections.append((start, start + raw_size, raw_offset,
                             bool(characteristics & 0x20000000)))

    def offset_of(va: int, size: int = 4):
        for start, end, raw, _ in sections:
            if start <= va and va + size <= end:
                return raw + va - start
        return None

    def is_code(va: int) -> bool:
        return any(start <= va < end and ex for start, end, _, ex in sections)

    def is_non_exec(va: int, size: int = 4) -> bool:
        return any(start <= va and va + size <= end and not ex for start, end, _, ex in sections)

    def u32(va: int):
        o = offset_of(va)
        return None if o is None else struct.unpack_from("<I", data, o)[0]

    def valid_funcinfo(funcinfo: int) -> bool:
        magic = u32(funcinfo)
        if magic is None or not 0x19930520 <= magic <= 0x19930522 or is_code(funcinfo):
            return False
        max_state, unwind_map, try_count, try_map = (u32(funcinfo + 4 * i) for i in range(1, 5))
        if None in (max_state, unwind_map, try_count, try_map):
            return False
        if max_state > 0x10000 or try_count > 0x1000:
            return False
        if max_state and offset_of(unwind_map, 8 * max_state) is None:
            return False
        if try_count and offset_of(try_map, 20 * try_count) is None:
            return False
        return True

    roots, stubs, funcinfos, unwinds, catches = [], 0, 0, 0, 0
    for start, end, raw, executable in sections:
        if not executable:
            continue
        o = raw
        limit = raw + (end - start) - 10
        while True:
            o = data.find(b"\xB8", o, limit)
            if o < 0:
                break
            stub = start + o - raw
            o += 1
            if data[o + 4] != 0xE9:
                continue
            funcinfo = struct.unpack_from("<I", data, o)[0]
            if not valid_funcinfo(funcinfo):
                continue
            max_state, unwind_map, try_count, try_map = (u32(funcinfo + 4 * i) for i in range(1, 5))
            found = [stub]
            for state in range(max_state):
                action = u32(unwind_map + 8 * state + 4)
                if action:
                    if not is_code(action):
                        found = None
                        break
                    found.append(action)
                    unwinds += 1
            if found is None:
                continue
            for block in range(try_count):
                catch_count = u32(try_map + 20 * block + 12)
                handlers = u32(try_map + 20 * block + 16)
                if catch_count is None or catch_count > 0x100 or (
                        catch_count and offset_of(handlers, 16 * catch_count) is None):
                    found = None
                    break
                for index in range(catch_count):
                    handler = u32(handlers + 16 * index + 12)
                    if handler:
                        if not is_code(handler):
                            found = None
                            break
                        found.append(handler)
                        catches += 1
                if found is None:
                    break
            if found is None:
                continue
            stubs += 1
            funcinfos += 1
            roots.extend(found)

    # Scan non-executable sections for MSVC ThrowInfo -> CatchableTypeArray -> CatchableType.
    throw_infos, throw_targets = 0, 0
    for start, end, raw, executable in sections:
        if executable:
            continue
        for off in range(raw, raw + (end - start) - 16 + 1, 4):
            attrs, pmfn_unwind, fwd_compat, cta = struct.unpack_from("<IIII", data, off)
            if attrs > 0xF:
                continue
            if pmfn_unwind and not is_code(pmfn_unwind):
                continue
            if fwd_compat and not is_code(fwd_compat):
                continue
            if not is_non_exec(cta, 8):
                continue
            n_catchable = u32(cta)
            if n_catchable is None or not 1 <= n_catchable <= 32:
                continue
            if not is_non_exec(cta, 4 + 4 * n_catchable):
                continue
            ok = True
            found = []
            if pmfn_unwind:
                found.append(pmfn_unwind)
            if fwd_compat:
                found.append(fwd_compat)
            for idx in range(n_catchable):
                ct_va = u32(cta + 4 + 4 * idx)
                if ct_va is None or not is_non_exec(ct_va, 28):
                    ok = False
                    break
                ct_off = offset_of(ct_va, 28)
                props, ptype, _, _, _, _, copy_fn = struct.unpack_from("<IIiiiII", data, ct_off)
                if props > 0xFF or not is_non_exec(ptype, 12):
                    ok = False
                    break
                ptype_off = offset_of(ptype, 12)
                tname = data[ptype_off + 8 : ptype_off + 11]
                if tname not in (b".?A", b".?P") and tname[:2] not in (b".P", b".H"):
                    ok = False
                    break
                if copy_fn:
                    if not is_code(copy_fn):
                        ok = False
                        break
                    found.append(copy_fn)
            if ok:
                throw_infos += 1
                throw_targets += len(found)
                roots.extend(found)

    # Scan executable sections for SEH _except_handler3 / __SEH_prolog SCOPETABLEs.
    scope_tables: set[int] = set()
    prolog_vas: set[int] = set()
    seh_sig = b"\x64\xA1\x00\x00\x00\x00\x50"
    for start, end, raw, executable in sections:
        if not executable:
            continue
        o = raw + 5
        limit = raw + (end - start) - len(seh_sig)
        while o <= limit:
            o = data.find(seh_sig, o, limit + len(seh_sig))
            if o < 0:
                break
            if data[o - 5] == 0x68:
                eh3_va = struct.unpack_from("<I", data, o - 4)[0]
                eh3_off = offset_of(eh3_va, 10)
                is_cxx_eh = (
                    eh3_off is not None
                    and data[eh3_off] == 0xB8
                    and data[eh3_off + 5] == 0xE9
                    and valid_funcinfo(struct.unpack_from("<I", data, eh3_off + 1)[0])
                )
                if is_code(eh3_va) and not is_cxx_eh:
                    if o >= raw + 10 and data[o - 10] == 0x68:
                        scope_tables.add(struct.unpack_from("<I", data, o - 9)[0])
                    else:
                        prolog_vas.add(start + (o - 5) - raw)
            o += 1

    if prolog_vas:
        for start, end, raw, executable in sections:
            if not executable:
                continue
            for o in range(raw + 5, raw + (end - start) - 5 + 1):
                if data[o] == 0xE8 and data[o - 5] == 0x68:
                    va = start + o - raw
                    rel, = struct.unpack_from("<i", data, o + 1)
                    if ((va + 5 + rel) & 0xFFFFFFFF) in prolog_vas:
                        scope_tables.add(struct.unpack_from("<I", data, o - 4)[0])

    seh_scopes, seh_targets = 0, 0
    for st_va in sorted(scope_tables):
        if not is_non_exec(st_va, 12):
            continue
        entries = []
        for idx in range(64):
            cur = st_va + idx * 12
            if not is_non_exec(cur, 12):
                break
            enc, filt, hand = struct.unpack_from("<III", data, offset_of(cur, 12))
            if not (enc == 0xFFFFFFFF or enc < idx):
                break
            if (filt != 0 and not is_code(filt)) or not is_code(hand):
                break
            if filt:
                entries.append(filt)
            entries.append(hand)
        if entries:
            seh_scopes += 1
            seh_targets += len(entries)
            roots.extend(entries)

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(
            f"eh_stubs={stubs} unwind_actions={unwinds} catch_handlers={catches} "
            f"throw_infos={throw_infos} throw_targets={throw_targets} "
            f"seh_scopes={seh_scopes} seh_targets={seh_targets} "
            f"unique_roots={len(unique)}",
            file=sys.stderr,
        )
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
