#!/usr/bin/env python3
"""Print MSVC x86 C++ exception-handling code roots of a PE32 image.

Each function with C++ EH has an `__ehhandler$` stub in .text:
    B8 <FuncInfo VA>    mov eax, offset FuncInfo
    E9 <rel32>          jmp ___CxxFrameHandler
whose address is pushed as the SEH handler. FuncInfo is validated by its
magic (0x19930520..0x19930522) and in-image tables:
    FuncInfo     {magic, maxState, pUnwindMap, nTryBlocks, pTryBlockMap, ...}
    UnwindMap    {toState, action}                       [maxState]
    TryBlockMap  {tryLow, tryHigh, catchHigh, nCatches, pHandlerArray} [nTryBlocks]
    HandlerType  {adjectives, pType, dispCatchObj, addressOfHandler}   [nCatches]
The runtime's EH support calls the stub, the unwind actions (destructor
funclets) and catch handlers indirectly, so all of them must be lifted.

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

    def u32(va: int):
        o = offset_of(va)
        return None if o is None else struct.unpack_from("<I", data, o)[0]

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
            magic = u32(funcinfo)
            if magic is None or not 0x19930520 <= magic <= 0x19930522 or is_code(funcinfo):
                continue
            max_state, unwind_map, try_count, try_map = (u32(funcinfo + 4 * i) for i in range(1, 5))
            if None in (max_state, unwind_map, try_count, try_map):
                continue
            if max_state > 0x10000 or try_count > 0x1000:
                continue
            if max_state and offset_of(unwind_map, 8 * max_state) is None:
                continue
            if try_count and offset_of(try_map, 20 * try_count) is None:
                continue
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

    unique = list(dict.fromkeys(roots))
    if len(sys.argv) == 3:
        print(f"eh_stubs={stubs} unwind_actions={unwinds} catch_handlers={catches} "
              f"unique_roots={len(unique)}", file=sys.stderr)
    for target in unique:
        print(f"{target:08X}")


if __name__ == "__main__":
    main()
