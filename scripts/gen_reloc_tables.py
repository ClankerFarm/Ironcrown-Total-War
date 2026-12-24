#!/usr/bin/env python3
"""
Generate verified Mach-O relocation headers for Ironcrown Feral Phase 5B:
  - feral-extender/src/strat_map_relocs.h   (STRAT_MAP 200 -> 512 regions)
  - feral-extender/src/world_info_relocs.h  (WORLD_INFO 31 -> 64 factions)
  - feral-extender/src/battle_relocs.h      (BATTLE zero-shift tail alliance_for_faction[64])
  - feral-extender/src/campaign_relocs.h    (CAMPAIGN zero-shift tail + DIPLOMACY_MATRIX 64x64)

Strictly read-only against the Feral x86_64 Mach-O binary.
"""

from __future__ import annotations

import argparse
import dataclasses
import pathlib
import re
import struct
import subprocess
import sys
from typing import Dict, List, Optional, Set, Tuple

DEFAULT_BINARY = str(
    pathlib.Path.home()
    / "Library/Application Support/Steam/steamapps/common/Medieval II Total War"
    / "Medieval II Total War.app/Contents/MacOS/Medieval II Total War"
)

TEXT_START = 0x10000F5E0
TEXT_END = 0x101A4AF2B

# STRAT_MAP constants
STRAT_MAP_DELTA = 0x3C540
STRAT_MAP_SLOTS = {0x103A1FD00, 0x103A1FD08, 0x103A1FD10, 0x103A11218}
STRAT_MAP_EXTRA_FUNCS = {
    0x10010F480,
    0x100A6F950,
    0x100B14850,
    0x100B18290,
    0x100B18360,
    0x100B18440,
    0x100BF1B20,
    0x100BFA3F0,
    0x100BFD2B0,
}
STRAT_MAP_IMM_SITES: Dict[int, int] = {
    0x10010E067: 0x26DC8,
    0x10010F01F: 0x28700,
    0x10052BFA6: 0x26B78,
    0x10052BFD4: 0x26D58,
    0x10052C12A: 0x26B78,
    0x10052C3B0: 0x26B70,
    0x10052D1E7: 0x26D68,
    0x100541DB7: 0x28740,
    0x100542AEF: 0x28740,
    0x100542F21: 0x26D70,
    0x100554E93: 0x286F0,
}
# `leaq 0x248(%reg)` sites in campaign-indicator functions whose base is NOT the CAMPAIGN
# (verified by hand 2026-12-17): 0x10016a5c6 = a strat UI element (vtable 0x101df14c0) passing its
# own +0x248 struct to 0x100632d80 (relocating it left +0x270 NULL -> SIGSEGV 0x10016a5f1 when a
# TESTWUP campaign loads); 0x10069e66b = a deserializer reading 8 bytes into some object's +0x248
# (relocating it wrote 0x20c00 bytes past that object).
CAMP_FAC_ORD_FALSE_POSITIVES = {0x10016A5C6, 0x10069E66B}

STRAT_MAP_EXCLUDED_FUNCS = {
    0x100368860,
    0x10084B2F0,
    0x1009AC630,
    0x1009ACE10,
}

# WORLD_INFO constants
WORLD_INFO_GOT = 0x101DD0008
WORLD_INFO_DELTA = 0x948
WORLD_INFO_OFFSETS = {0x900, 0x904, 0x908, 0x90C, 0x910, 0x914}

# BATTLE zero-shift tail constants
BATTLE_READER_SITES = {
    0x10012DD4B,
    0x10012DEA3,
    0x10012EB27,
    0x100131A76,
    0x10013388F,
    0x1001340DC,
    0x100139A66,
    0x100139C03,
    0x10013B541,
    0x10013BF2D,
    0x10013C0A7,
    0x10013D3A7,
}
BATTLE_REPLACED_FUNCS = {0x10012A900, 0x10012AE30, 0x10012CFF0, 0x10012D620}
BATTLE_OLD_AFF = 0x10FA0
BATTLE_NEW_AFF = 0x11500

# CAMPAIGN zero-shift tail constants
CAMP_SLOTS = {0x103A11210, 0x103A1FD20, 0x103A1FD30}
G_SINGLETONS = 0x103A111D0
CAMP_ARR_A_SITES = {0x100BE4EE6: 0x150, 0x100BF81D6: 0x150, 0x100BF81E6: 0x150}
CAMP_ARR_B_SITES = {0x100BE4EF2: 0x1CC, 0x100BF321E: 0x1CC, 0x100BF7806: 0x1CC}
CAMP_ARR_A_NEW = 0x20A00
CAMP_ARR_B_NEW = 0x20B00
CAMP_FAC_ORDER_DELTA = 0x209B8   # 0x248 -> 0x20C00
CAMP_FAC_BY_ID_DELTA = 0x20AC0   # 0x340 -> 0x20E00
CAMP_MATRIX1_DELTA = 0x20578     # 0xA88 -> 0x21000
CAMP_MATRIX2_DELTA = 0x23674     # 0x198C -> 0x25000
DIPL_M2_DELTA = 0x30FC           # 0xF04 -> 0x4000
DIPL_REPLACED_FUNCS = {
    0x1008C4E30, 0x1008C5C10, 0x1008C6060, 0x1008C60D0, 0x1008C6150,
    0x1008C61D0, 0x1008C6270, 0x1008C9760, 0x1008C9A00, 0x1008C9FB0,
}

# Matrix fields read or written outside faction_diplomacy.cpp, after `addq $0xa88` on CAMPAIGN.
DIPL_M2_INLINE_SITES = {0x100476F06, 0x10047D5EA, 0x1004CAA86, 0x1009C2C23}

MATRIX1_CALL_SITES = [
    (0x1008C5565, "48 6b c8 7c 48 01 d9", "48 89 c1 48 c1 e1 08 48 01 d9 c3", "imul 0x7c rax->rcx; add rbx,rcx"),
    (0x1008C5572, "48 6b ca 7c 48 01 d9", "48 89 d1 48 c1 e1 08 48 01 d9 c3", "imul 0x7c rdx->rcx; add rbx,rcx"),
    (0x1008C55EB, "4c 6b e9 7c 49 01 fd", "49 89 cd 49 c1 e5 08 49 01 fd c3", "imul 0x7c rcx->r13; add rdi,r13"),
    (0x1008C5659, "48 6b c0 7c 48 01 c3", "48 c1 e0 08 48 01 c3 c3", "imul 0x7c rax->rax; add rax,rbx"),
    (0x1008C5686, "48 6b c0 7c 48 01 f8", "48 c1 e0 08 48 01 f8 c3", "imul 0x7c rax->rax; add rdi,rax"),
]

LINE_RE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2}\s)+)\s*(\S+)(?:\s+(.*))?$")
RIP_COMMENT_RE = re.compile(r"##\s*0x([0-9a-f]+)")
DISP_RE = re.compile(r"(-?0x[0-9a-f]+)\(([^)]+)\)")
IMM_RE = re.compile(r"\$0x([0-9a-f]+)")

REG_CANON = {
    "rax": "rax", "eax": "rax", "ax": "rax", "al": "rax",
    "rbx": "rbx", "ebx": "rbx", "bx": "rbx", "bl": "rbx",
    "rcx": "rcx", "ecx": "rcx", "cx": "rcx", "cl": "rcx",
    "rdx": "rdx", "edx": "rdx", "dx": "rdx", "dl": "rdx",
    "rsi": "rsi", "esi": "rsi", "si": "rsi", "sil": "rsi",
    "rdi": "rdi", "edi": "rdi", "di": "rdi", "dil": "rdi",
    "r8": "r8", "r8d": "r8", "r8w": "r8", "r8b": "r8",
    "r9": "r9", "r9d": "r9", "r9w": "r9", "r9b": "r9",
    "r10": "r10", "r10d": "r10", "r10w": "r10", "r10b": "r10",
    "r11": "r11", "r11d": "r11", "r11w": "r11", "r11b": "r11",
    "r12": "r12", "r12d": "r12", "r12w": "r12", "r12b": "r12",
    "r13": "r13", "r13d": "r13", "r13w": "r13", "r13b": "r13",
    "r14": "r14", "r14d": "r14", "r14w": "r14", "r14b": "r14",
    "r15": "r15", "r15d": "r15", "r15w": "r15", "r15b": "r15",
}


def canon_reg(r: str) -> Optional[str]:
    return REG_CANON.get(r.lstrip("%"))


@dataclasses.dataclass
class RelocEntry:
    patch_va: int
    expected_u32: int
    new_u32: int
    comment: str


def load_macho_meta(raw: bytes) -> Tuple[List[Tuple[int, int, int, int]], List[int]]:
    magic = struct.unpack_from("<I", raw, 0)[0]
    if magic != 0xFEEDFACF:
        raise RuntimeError(f"Expected 64-bit Mach-O, got 0x{magic:x}")
    ncmds = struct.unpack_from("<I", raw, 16)[0]
    off = 32
    segs: List[Tuple[int, int, int, int]] = []
    fs_off = fs_sz = 0
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", raw, off)
        if cmd == 0x19:
            vmaddr, vmsize, foff, fsz = struct.unpack_from("<QQQQ", raw, off + 24)
            segs.append((vmaddr, vmsize, foff, fsz))
        elif cmd == 0x26:
            fs_off, fs_sz = struct.unpack_from("<II", raw, off + 8)
        off += cmdsize

    funcs: List[int] = []
    pos = fs_off
    cur = 0x100000000
    while pos < fs_off + fs_sz:
        val = shift = 0
        while True:
            b = raw[pos]
            pos += 1
            val |= (b & 0x7F) << shift
            if (b & 0x80) == 0:
                break
            shift += 7
        if val == 0:
            break
        cur += val
        if TEXT_START <= cur < TEXT_END:
            funcs.append(cur)
    return segs, funcs


def va_to_fileoff(segs: List[Tuple[int, int, int, int]], va: int) -> int:
    for vm, vsz, foff, fsz in segs:
        if vm <= va < vm + fsz:
            return foff + (va - vm)
    raise RuntimeError(f"VA {hex(va)} outside file-backed segments")


def find_operand_va(raw: bytes, segs: List[Tuple[int, int, int, int]], ins_va: int, ins_bytes: bytes,
                    expected_u32: int, is_imm: bool) -> int:
    needle = struct.pack("<I", expected_u32)
    if is_imm:
        if len(ins_bytes) < 5 or ins_bytes[-4:] != needle:
            raise RuntimeError(
                f"Expected imm32 {hex(expected_u32)} at end of {hex(ins_va)} bytes={ins_bytes.hex()}"
            )
        op_va = ins_va + len(ins_bytes) - 4
    else:
        # disp32 always precedes immediate operands (or is at the end if imm=0).
        # Find earliest occurrence at byte offset >= 2 (after opcode + ModRM).
        hits = []
        for idx in range(2, len(ins_bytes) - 3):
            if ins_bytes[idx : idx + 4] == needle:
                hits.append(idx)
        if not hits:
            raise RuntimeError(
                f"Could not locate disp32 {hex(expected_u32)} inside {hex(ins_va)} bytes={ins_bytes.hex()}"
            )
        op_va = ins_va + hits[0]

    file_val = struct.unpack_from("<I", raw, va_to_fileoff(segs, op_va))[0]
    if file_val != expected_u32:
        raise RuntimeError(f"Mach-O verification failed at {hex(op_va)}: file={hex(file_val)} expected={hex(expected_u32)}")
    return op_va


def split_ops(rest: str) -> List[str]:
    s = rest.split("##")[0].strip()
    parts: List[str] = []
    depth = 0
    cur: List[str] = []
    for ch in s:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append("".join(cur).strip())
            cur = []
        else:
            cur.append(ch)
    if cur:
        parts.append("".join(cur).strip())
    return parts


def compute_campaign_taint(fva: int, insns: List[Tuple[int, bytes, str, str]]) -> Tuple[Dict[Tuple[int, str], bool], bool, bool]:
    """
    CFG forward dataflow over basic blocks inside `insns`:
    Returns:
      - camp_base_at_va[(va, reg)] == True when `reg` holds CAMPAIGN* (or CAMPAIGN*+idx) at `va`
      - has_camp_ind: function clearly handles CAMPAIGN*
      - has_ffc: function contains $0xffc arithmetic
    """
    is_world = 0x100BE3E00 <= fva < 0x100C00000
    is_dipl = 0x1008C4E00 <= fva < 0x1008CA000
    has_camp_slot = False
    has_dipl_call = False
    has_ffc = False
    candidate_camp_regs: Set[str] = set()

    for va, _, mnem, rest in insns:
        if "$0xffc" in rest and ("imul" in mnem or "add" in mnem or "cmp" in mnem):
            has_ffc = True
        rm = RIP_COMMENT_RE.search(rest)
        if rm and int(rm.group(1), 16) in CAMP_SLOTS:
            has_camp_slot = True
        if mnem in ("callq", "jmp") and ("0x1008c" in rest or "0x1008d" in rest):
            has_dipl_call = True

    for i, (va, _, mnem, rest) in enumerate(insns):
        s = rest.split("##")[0]
        if "0x340(" in s and ",8)" in s:
            dm = DISP_RE.search(s)
            if dm and dm.group(2).startswith("%r"):
                r0 = canon_reg(dm.group(2).split(",")[0].strip())
                if r0:
                    candidate_camp_regs.add(r0)
        if "0xa88(" in s and mnem == "leaq":
            near_dipl = has_dipl_call or any("0x1008c" in insns[j][3] or "0x1008d" in insns[j][3] for j in range(i, min(len(insns), i + 6)))
            if near_dipl:
                dm = DISP_RE.search(s)
                if dm:
                    r0 = canon_reg(dm.group(2).split(",")[0].strip())
                    if r0:
                        candidate_camp_regs.add(r0)

    has_camp_ind = is_world or has_camp_slot or bool(candidate_camp_regs)
    for va, _, mnem, rest in insns:
        rm = RIP_COMMENT_RE.search(rest)
        if rm and int(rm.group(1), 16) == G_SINGLETONS:
            if any("0x40(" in r2 or "0x438(" in r2 or "0x340(" in r2 or "0x248(" in r2 for _, _, _, r2 in insns):
                has_camp_ind = True

    if not (has_camp_ind or is_dipl or has_ffc or has_dipl_call):
        return {}, False, has_ffc

    # Build intra-function basic blocks
    va_to_idx: Dict[int, int] = {va: idx for idx, (va, _, _, _) in enumerate(insns)}
    leaders: Set[int] = {0}
    n = len(insns)
    for idx, (va, _, mnem, rest) in enumerate(insns):
        if mnem.startswith("j") or mnem in ("retq", "ret", "ud2", "int3"):
            if mnem.startswith("j"):
                tm = re.match(r"0x([0-9a-f]+)", rest.strip())
                if tm:
                    tva = int(tm.group(1), 16)
                    if tva in va_to_idx:
                        leaders.add(va_to_idx[tva])
            if idx + 1 < n:
                leaders.add(idx + 1)

    sorted_leaders = sorted(leaders)
    blocks: List[Tuple[int, int]] = []
    start_to_bid: Dict[int, int] = {}
    for bi, sidx in enumerate(sorted_leaders):
        eidx = sorted_leaders[bi + 1] if bi + 1 < len(sorted_leaders) else n
        blocks.append((sidx, eidx))
        start_to_bid[sidx] = bi

    preds: List[List[int]] = [[] for _ in blocks]
    for bi, (sidx, eidx) in enumerate(blocks):
        _, _, last_mnem, last_rest = insns[eidx - 1]
        is_uncond = last_mnem in ("jmp", "retq", "ret", "ud2", "int3")
        is_tail_jump = False
        if last_mnem.startswith("j"):
            tm = re.match(r"0x([0-9a-f]+)", last_rest.strip())
            if tm:
                tva = int(tm.group(1), 16)
                if tva in va_to_idx and va_to_idx[tva] in start_to_bid:
                    preds[start_to_bid[va_to_idx[tva]]].append(bi)
                elif last_mnem == "jmp":
                    is_tail_jump = True
        if not is_uncond and not is_tail_jump and bi + 1 < len(blocks):
            preds[bi + 1].append(bi)

    def transfer_block(bi: int, state_in: Dict[str, str]) -> Tuple[Dict[str, str], Dict[Tuple[int, str], bool]]:
        taint = dict(state_in)
        block_proven: Dict[Tuple[int, str], bool] = {}
        sidx, eidx = blocks[bi]
        for idx in range(sidx, eidx):
            va, _, mnem, rest = insns[idx]
            for r, kind in taint.items():
                if not r.startswith("-") and kind in ("CAMP", "CAMP_IDX"):
                    block_proven[(va, r)] = True

            ops = split_ops(rest)
            rm = RIP_COMMENT_RE.search(rest)
            rip_t = int(rm.group(1), 16) if rm else None

            if mnem.startswith("call"):
                for cr in ("rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11"):
                    taint.pop(cr, None)
                continue
            if len(ops) != 2:
                continue

            src, dst = ops[0], ops[1]
            if mnem == "movq" and "(%rbp)" in dst and src.startswith("%"):
                sr = canon_reg(src)
                if sr and sr in taint:
                    taint[dst] = taint[sr]
                else:
                    taint.pop(dst, None)
                continue

            dreg = canon_reg(dst)
            if not dreg:
                continue

            if mnem == "leaq" and rip_t in CAMP_SLOTS:
                taint[dreg] = "SLOT"
            elif mnem == "leaq" and rip_t == G_SINGLETONS:
                taint[dreg] = "GSING"
            elif mnem == "movq" and rip_t in CAMP_SLOTS:
                taint[dreg] = "CAMP"
            elif mnem == "movq" and "(%rbp)" in src:
                if src in taint:
                    taint[dreg] = taint[src]
                else:
                    taint.pop(dreg, None)
            elif mnem == "movq" and src.startswith("%"):
                sr = canon_reg(src)
                if sr and sr in taint:
                    taint[dreg] = taint[sr]
                else:
                    taint.pop(dreg, None)
            elif mnem == "movq" and src.startswith("(") and src.endswith(")"):
                inner = canon_reg(src[1:-1])
                if inner and taint.get(inner) == "SLOT":
                    taint[dreg] = "CAMP"
                else:
                    taint.pop(dreg, None)
            elif mnem == "movq" and src.startswith("0x40(") and src.endswith(")"):
                inner = canon_reg(src[5:-1])
                if inner and taint.get(inner) == "GSING":
                    taint[dreg] = "CAMP"
                else:
                    taint.pop(dreg, None)
            elif mnem == "leaq" and src.startswith("(") and not rip_t:
                rparts = [canon_reg(x.strip()) for x in src[1:-1].split(",") if x.strip() and not x.strip().isdigit()]
                if ",8)" in src and any(r and taint.get(r) == "CAMP" for r in rparts):
                    taint[dreg] = "CAMP_IDX"
                else:
                    taint.pop(dreg, None)
            elif mnem.startswith(("mov", "xor", "pop", "lea", "imul", "sub", "shr", "shl", "sar", "and", "or")):
                taint.pop(dreg, None)
        return taint, block_proven

    entry_seed: Dict[str, str] = {}
    if is_world:
        entry_seed["rdi"] = "CAMP"

    in_states: List[Optional[Dict[str, str]]] = [None] * len(blocks)
    out_states: List[Optional[Dict[str, str]]] = [None] * len(blocks)
    in_states[0] = dict(entry_seed)

    changed = True
    iters = 0
    while changed and iters < 32:
        changed = False
        iters += 1
        for bi in range(len(blocks)):
            if bi > 0:
                reach_preds = [out_states[p] for p in preds[bi] if out_states[p] is not None]
                if not reach_preds:
                    continue
                # Must-taint intersection over reachable predecessors
                merged: Dict[str, str] = {}
                first = reach_preds[0]
                for k, v in first.items():
                    if all(ps.get(k) == v for ps in reach_preds[1:]):
                        merged[k] = v
                if in_states[bi] != merged:
                    in_states[bi] = merged
                    changed = True
            cur_in = in_states[bi]
            if cur_in is None:
                continue
            new_out, _ = transfer_block(bi, cur_in)
            if out_states[bi] != new_out:
                out_states[bi] = new_out
                changed = True

    proven_at: Dict[Tuple[int, str], bool] = {}
    for bi in range(len(blocks)):
        if in_states[bi] is None:
            continue
        _, bp = transfer_block(bi, in_states[bi])
        proven_at.update(bp)

    return proven_at, has_camp_ind, has_ffc


def write_header(path: pathlib.Path, guard_comment: str, array_name: str, entries: List[RelocEntry], extra_text: str = "") -> None:
    lines = [
        "#pragma once",
        f"// {guard_comment}",
        "// Auto-generated by scripts/gen_reloc_tables.py from read-only Feral Mach-O binary.",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace mfmtw::feral::relocs {",
        "",
        "#ifndef MFMTW_RELOC_ENTRY_DEFINED",
        "#define MFMTW_RELOC_ENTRY_DEFINED",
        "struct RelocEntry {",
        "  uint64_t patch_va;",
        "  uint32_t expected_u32;",
        "  uint32_t new_u32;",
        "};",
        "#endif",
        "",
        f"inline constexpr RelocEntry {array_name}[] = {{",
    ]
    for e in entries:
        lines.append(
            f"    {{0x{e.patch_va:x}ULL, 0x{e.expected_u32:x}U, 0x{e.new_u32:x}U}},  // {e.comment}"
        )
    lines.append("};")
    lines.append(f"inline constexpr size_t {array_name}Count = {len(entries)};")
    if extra_text:
        lines.append("")
        lines.append(extra_text)
    lines.append("")
    lines.append("}  // namespace mfmtw::feral::relocs")
    lines.append("")
    path.write_text("\n".join(lines), encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", default=DEFAULT_BINARY)
    parser.add_argument("--out-dir", default="feral-extender/src")
    args = parser.parse_args()

    bin_path = pathlib.Path(args.binary)
    out_dir = pathlib.Path(args.out_dir)
    if not bin_path.exists():
        print(f"Binary not found: {bin_path}", file=sys.stderr)
        return 1

    raw = bin_path.read_bytes()
    segs, funcs = load_macho_meta(raw)
    print(f"Loaded Mach-O: {len(funcs)} functions in __text")

    proc = subprocess.Popen(
        ["objdump", "-d", f"--start-address={hex(TEXT_START)}", f"--stop-address={hex(TEXT_END)}", str(bin_path)],
        stdout=subprocess.PIPE,
        text=True,
        bufsize=1024 * 1024,
    )
    assert proc.stdout is not None

    strat_map_entries: List[RelocEntry] = []
    world_info_entries: List[RelocEntry] = []
    battle_entries: List[RelocEntry] = []
    campaign_entries: List[RelocEntry] = []

    other_battle_aff: List[Tuple[int, int, str]] = []
    warn_unhandled_248: List[str] = []

    f_insns: List[Tuple[int, bytes, str, str]] = []
    cur_f = 0
    next_f_idx = 0
    n_funcs = len(funcs)

    def flush_function(fva: int, insns: List[Tuple[int, bytes, str, str]]) -> None:
        if not insns:
            return

        # Precompute RIP references present in function
        rip_targets: Set[int] = set()
        has_40_deref = False
        has_48_deref = False
        has_dipl_call = False
        has_camp_field = False
        for _, _, mnem, rest in insns:
            rm = RIP_COMMENT_RE.search(rest)
            if rm:
                rip_targets.add(int(rm.group(1), 16))
            if "0x40(" in rest:
                has_40_deref = True
            if "0x48(" in rest:
                has_48_deref = True
            if mnem in ("callq", "jmp") and ("0x1008c" in rest or "0x1008d" in rest):
                has_dipl_call = True
            if any(k in rest for k in ("0x438(", "0x248(", "0x340(")):
                has_camp_field = True

        # ── 1. STRAT_MAP ──────────────────────────────────────────────────────
        is_sm_world_map = 0x100515000 <= fva < 0x10055C000
        is_sm_excluded = fva in STRAT_MAP_EXCLUDED_FUNCS or (0x100661C50 <= fva <= 0x10068EAD0)
        is_sm_eligible = (
            not is_sm_excluded
            and (
                is_sm_world_map
                or bool(rip_targets & STRAT_MAP_SLOTS)
                or fva in STRAT_MAP_EXTRA_FUNCS
            )
        )
        if is_sm_eligible:
            for va, ib, mnem, rest in insns:
                if va in STRAT_MAP_IMM_SITES:
                    old_v = STRAT_MAP_IMM_SITES[va]
                    op_va = find_operand_va(raw, segs, va, ib, old_v, is_imm=True)
                    strat_map_entries.append(
                        RelocEntry(op_va, old_v, old_v + STRAT_MAP_DELTA, f"{hex(fva)} imm {mnem} {rest.split('##')[0].strip()}")
                    )
                    continue
                for dm in DISP_RE.finditer(rest):
                    dstr, regs = dm.group(1), dm.group(2)
                    if "%rip" in regs or "%rbp" in regs or "%rsp" in regs or dstr.startswith("-"):
                        continue
                    d = int(dstr, 16)
                    if 0x26B70 <= d <= 0x28748:
                        op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                        strat_map_entries.append(
                            RelocEntry(op_va, d, d + STRAT_MAP_DELTA, f"{hex(fva)} disp {mnem} {rest.split('##')[0].strip()}")
                        )

        # ── 2. WORLD_INFO ─────────────────────────────────────────────────────
        is_wi = (0x1005C8A00 <= fva < 0x1005CBD00) or (WORLD_INFO_GOT in rip_targets)
        if is_wi:
            for va, ib, mnem, rest in insns:
                for dm in DISP_RE.finditer(rest):
                    dstr, regs = dm.group(1), dm.group(2)
                    if "%rip" in regs or "%rbp" in regs or "%rsp" in regs or dstr.startswith("-"):
                        continue
                    d = int(dstr, 16)
                    if d in WORLD_INFO_OFFSETS:
                        op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                        world_info_entries.append(
                            RelocEntry(op_va, d, d + WORLD_INFO_DELTA, f"{hex(fva)} {mnem} {rest.split('##')[0].strip()}")
                        )

        # ── 3. BATTLE zero-shift tail (alliance_for_faction[64] -> +0x11500) ──
        for va, ib, mnem, rest in insns:
            for dm in DISP_RE.finditer(rest):
                dstr, regs = dm.group(1), dm.group(2)
                if "%rip" in regs or "%rbp" in regs or "%rsp" in regs or dstr.startswith("-"):
                    continue
                d = int(dstr, 16)
                if 0x10FA0 <= d <= 0x1101B:
                    if va in BATTLE_READER_SITES and d == BATTLE_OLD_AFF:
                        op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                        battle_entries.append(
                            RelocEntry(op_va, BATTLE_OLD_AFF, BATTLE_NEW_AFF, f"{hex(fva)} {mnem} {rest.split('##')[0].strip()}")
                        )
                    elif fva not in BATTLE_REPLACED_FUNCS:
                        other_battle_aff.append((va, d, f"{hex(fva)} {mnem} {rest.split('##')[0].strip()}"))

        # ── 4. CAMPAIGN zero-shift tail + DIPLOMACY_MATRIX ────────────────────
        proven_at, has_camp_ind, has_ffc = compute_campaign_taint(fva, insns)
        is_world = 0x100BE3E00 <= fva < 0x100C00000
        is_dipl = 0x1008C4E00 <= fva < 0x1008CA000

        def is_camp_expr(va: int, regs: str) -> bool:
            rlist = [canon_reg(x.strip()) for x in regs.split(",") if x.strip() and not x.strip().isdigit()]
            return any(r and proven_at.get((va, r), False) for r in rlist)

        for va, ib, mnem, rest in insns:
            clean_rest = rest.split("##")[0].strip()

            # 4a. arrA (0x150 -> 0x20A00) and arrB (0x1CC -> 0x20B00)
            if va in CAMP_ARR_A_SITES:
                op_va = find_operand_va(raw, segs, va, ib, 0x150, is_imm=False)
                campaign_entries.append(RelocEntry(op_va, 0x150, CAMP_ARR_A_NEW, f"{hex(fva)} arrA {mnem} {clean_rest}"))
                continue
            if va in CAMP_ARR_B_SITES:
                op_va = find_operand_va(raw, segs, va, ib, 0x1CC, is_imm=False)
                campaign_entries.append(RelocEntry(op_va, 0x1CC, CAMP_ARR_B_NEW, f"{hex(fva)} arrB {mnem} {clean_rest}"))
                continue

            # Skip replaced DIPLOMACY_MATRIX functions
            if fva in DIPL_REPLACED_FUNCS:
                continue

            # 4b. $0xffc -> $0x2100 binary-wide
            if "$0xffc," in clean_rest and ("imul" in mnem or "add" in mnem or "cmp" in mnem):
                op_va = find_operand_va(raw, segs, va, ib, 0xFFC, is_imm=True)
                campaign_entries.append(RelocEntry(op_va, 0xFFC, 0x2100, f"{hex(fva)} m2_stride {mnem} {clean_rest}"))
                continue

            # Explicit special shifted offsets in 0x1009283d0
            if va == 0x100928420:
                op_va = find_operand_va(raw, segs, va, ib, 0xFFFFF004, is_imm=True)
                campaign_entries.append(RelocEntry(op_va, 0xFFFFF004, 0xFFFFDF00, f"{hex(fva)} m2_neg_stride {mnem} {clean_rest}"))
                continue
            if va == 0x1009284B2:
                op_va = find_operand_va(raw, segs, va, ib, 0x2994, is_imm=False)
                campaign_entries.append(RelocEntry(op_va, 0x2994, 0x2710C, f"{hex(fva)} inl_m2_shift {mnem} {clean_rest}"))
                continue
            if va == 0x100928503:
                op_va = find_operand_va(raw, segs, va, ib, 0x298C, is_imm=False)
                campaign_entries.append(RelocEntry(op_va, 0x298C, 0x27104, f"{hex(fva)} inl_m2_shift {mnem} {clean_rest}"))
                continue

            # 4c. DIPLOMACY_MATRIX imm32 in faction_diplomacy.cpp / world.cpp
            if is_dipl or is_world:
                for im in IMM_RE.finditer(clean_rest):
                    v = int(im.group(1), 16)
                    if is_dipl and 0xF04 <= v <= 0xF87 and mnem.startswith(("add", "mov")):
                        op_va = find_operand_va(raw, segs, va, ib, v, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, v, v + DIPL_M2_DELTA, f"{hex(fva)} dipl_m2_base {mnem} {clean_rest}"))
                    elif v == 0x1EF84:
                        op_va = find_operand_va(raw, segs, va, ib, 0x1EF84, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, 0x1EF84, 0x84000, f"{hex(fva)} dipl_m2_sz {mnem} {clean_rest}"))
                    elif v == 0x1FE88:
                        op_va = find_operand_va(raw, segs, va, ib, 0x1FE88, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, 0x1FE88, 0x88000, f"{hex(fva)} dipl_sz {mnem} {clean_rest}"))
                    elif v == 0x1FE98:
                        op_va = find_operand_va(raw, segs, va, ib, 0x1FE98, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, 0x1FE98, 0x88010, f"{hex(fva)} dipl_sz_cmp {mnem} {clean_rest}"))

            # Diagonal stride $0x1080 -> $0x2184 and missed $0x198C..$0x1A10 immediates outside DIPLOMACY_MATRIX
            if has_ffc and not is_dipl:
                for im in IMM_RE.finditer(clean_rest):
                    v = int(im.group(1), 16)
                    if v == 0x1080 and mnem.startswith("add"):
                        op_va = find_operand_va(raw, segs, va, ib, 0x1080, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, 0x1080, 0x2184, f"{hex(fva)} m2_diag_stride {mnem} {clean_rest}"))
                    elif 0x198C <= v <= 0x1A10 and mnem.startswith(("add", "mov")):
                        op_va = find_operand_va(raw, segs, va, ib, v, is_imm=True)
                        campaign_entries.append(RelocEntry(op_va, v, v + CAMP_MATRIX2_DELTA, f"{hex(fva)} inl_m2_imm {mnem} {clean_rest}"))

            # 4d. DIPLOMACY_MATRIX base imm addq/movl $0xa88 on CAMP
            ops = split_ops(rest)
            if len(ops) == 2 and ops[0] == "$0xa88" and (mnem.startswith("add") or mnem == "movl"):
                dr = canon_reg(ops[1])
                if dr and (proven_at.get((va, dr), False) or has_camp_ind or has_dipl_call):
                    op_va = find_operand_va(raw, segs, va, ib, 0xA88, is_imm=True)
                    tag = "add_a88" if mnem.startswith("add") else "mov_a88"
                    campaign_entries.append(RelocEntry(op_va, 0xA88, 0xA88 + CAMP_MATRIX1_DELTA, f"{hex(fva)} {tag} {mnem} {clean_rest}"))
                    continue
            if len(ops) == 2 and ops[0] == "$0x248" and mnem.startswith("add"):
                dr = canon_reg(ops[1])
                if dr and proven_at.get((va, dr), False) and va != 0x100BE3FDB:
                    op_va = find_operand_va(raw, segs, va, ib, 0x248, is_imm=True)
                    campaign_entries.append(RelocEntry(op_va, 0x248, 0x248 + CAMP_FAC_ORDER_DELTA, f"{hex(fva)} add_248 {mnem} {clean_rest}"))
                    continue
            if len(ops) == 2 and ops[0] == "$0x340" and mnem.startswith("add"):
                dr = canon_reg(ops[1])
                if dr and proven_at.get((va, dr), False):
                    op_va = find_operand_va(raw, segs, va, ib, 0x340, is_imm=True)
                    campaign_entries.append(RelocEntry(op_va, 0x340, 0x340 + CAMP_FAC_BY_ID_DELTA, f"{hex(fva)} add_340 {mnem} {clean_rest}"))
                    continue

            # 4e. disp32 hits on CAMPAIGN / DIPLOMACY_MATRIX
            for dm in DISP_RE.finditer(clean_rest):
                dstr, regs = dm.group(1), dm.group(2)
                if "%rip" in regs or "%rbp" in regs or "%rsp" in regs or dstr.startswith("-"):
                    continue
                d = int(dstr, 16)
                tainted = is_camp_expr(va, regs)

                # factions_order (0x248..0x260)
                if d == 0x248 and va in CAMP_FAC_ORD_FALSE_POSITIVES:
                    continue
                if d == 0x248:
                    scaled = ",8)" in clean_rest
                    if (has_camp_ind and (scaled or mnem == "leaq" or tainted)) or (is_world and mnem == "leaq"):
                        if mnem not in ("movb", "cmpb", "movss", "movups", "movl", "insertps"):
                            op_va = find_operand_va(raw, segs, va, ib, 0x248, is_imm=False)
                            campaign_entries.append(RelocEntry(op_va, 0x248, 0x248 + CAMP_FAC_ORDER_DELTA, f"{hex(fva)} fac_ord {mnem} {clean_rest}"))
                        else:
                            warn_unhandled_248.append(f"nonptr 0x248 at {hex(va)} ({hex(fva)}): {mnem} {clean_rest}")
                elif d in (0x250, 0x258, 0x260) and tainted and mnem in ("movq", "cmpq", "leaq") and (",8)" in clean_rest or (mnem == "leaq" and "," not in regs)):
                    if d != 0x248:
                        op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                        campaign_entries.append(RelocEntry(op_va, d, d + CAMP_FAC_ORDER_DELTA, f"{hex(fva)} fac_ord_unroll {mnem} {clean_rest}"))
                # factions_by_id (0x340)
                elif d == 0x340:
                    if tainted and mnem != "movups":
                        op_va = find_operand_va(raw, segs, va, ib, 0x340, is_imm=False)
                        campaign_entries.append(RelocEntry(op_va, 0x340, 0x340 + CAMP_FAC_BY_ID_DELTA, f"{hex(fva)} fac_id {mnem} {clean_rest}"))
                # DIPLOMACY_MATRIX base inside CAMPAIGN (0xA88)
                elif d == 0xA88 and mnem == "leaq" and (tainted or has_camp_ind or has_dipl_call):
                    op_va = find_operand_va(raw, segs, va, ib, 0xA88, is_imm=False)
                    campaign_entries.append(RelocEntry(op_va, 0xA88, 0xA88 + CAMP_MATRIX1_DELTA, f"{hex(fva)} lea_a88 {mnem} {clean_rest}"))
                # inlined matrix2 (0x198C..0x1A10 paired with $0xffc)
                elif 0x198C <= d <= 0x1A10 and has_ffc:
                    op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                    campaign_entries.append(RelocEntry(op_va, d, d + CAMP_MATRIX2_DELTA, f"{hex(fva)} inl_m2 {mnem} {clean_rest}"))
                # DIPLOMACY_MATRIX-relative [0xF04..0xF87]
                elif 0xF04 <= d <= 0xF87 and (is_dipl or va in DIPL_M2_INLINE_SITES):
                    op_va = find_operand_va(raw, segs, va, ib, d, is_imm=False)
                    campaign_entries.append(RelocEntry(op_va, d, d + DIPL_M2_DELTA, f"{hex(fva)} dipl_m2 {mnem} {clean_rest}"))

    for raw_line in proc.stdout:
        m = LINE_RE.match(raw_line)
        if not m:
            continue
        va = int(m.group(1), 16)
        if next_f_idx < n_funcs and va >= funcs[next_f_idx]:
            flush_function(cur_f, f_insns)
            f_insns = []
            while next_f_idx < n_funcs and va >= funcs[next_f_idx]:
                cur_f = funcs[next_f_idx]
                next_f_idx += 1
        ib = bytes.fromhex(m.group(2).strip())
        f_insns.append((va, ib, m.group(3), m.group(4) or ""))

    flush_function(cur_f, f_insns)
    proc.wait()
    if proc.returncode != 0:
        raise RuntimeError(f"objdump exited with {proc.returncode}")

    # Verify matrix1 10 call-patch sites directly against Mach-O
    for sva, exp_hex, stub_hex, desc in MATRIX1_CALL_SITES:
        exp_b = bytes.fromhex(exp_hex)
        foff = va_to_fileoff(segs, sva)
        actual_b = raw[foff : foff + len(exp_b)]
        if actual_b != exp_b:
            raise RuntimeError(f"matrix1 mismatch at {hex(sva)}: actual={actual_b.hex()} expected={exp_b.hex()}")

    # Sanity checks
    print(f"STRAT_MAP entries: {len(strat_map_entries)}")
    print(f"WORLD_INFO entries: {len(world_info_entries)}")
    print(f"BATTLE entries: {len(battle_entries)}")
    print(f"CAMPAIGN entries: {len(campaign_entries)}")
    if other_battle_aff:
        print(f"NOTE non-reader 0x10fa0..0x1101b sites ({len(other_battle_aff)}):")
        for va, d, txt in other_battle_aff:
            print(f"  {hex(va)} d={hex(d)}: {txt}")
    if warn_unhandled_248:
        print(f"NOTE non-ptr 0x248 filtered out ({len(warn_unhandled_248)}):")
        for w in warn_unhandled_248[:20]:
            print(" ", w)

    assert 300 <= len(strat_map_entries) <= 360, f"Unexpected STRAT_MAP count: {len(strat_map_entries)}"
    assert len(world_info_entries) == 49, f"Expected 49 WORLD_INFO entries, got {len(world_info_entries)}"
    assert len(battle_entries) == 12, f"Expected 12 BATTLE entries, got {len(battle_entries)}"

    # Ensure unique patch_va per table
    for name, lst in [
        ("strat_map", strat_map_entries),
        ("world_info", world_info_entries),
        ("battle", battle_entries),
        ("campaign", campaign_entries),
    ]:
        seen: Set[int] = set()
        for e in lst:
            if e.patch_va in seen:
                raise RuntimeError(f"Duplicate patch_va {hex(e.patch_va)} in {name}!")
            seen.add(e.patch_va)

    out_dir.mkdir(parents=True, exist_ok=True)
    write_header(
        out_dir / "strat_map_relocs.h",
        f"STRAT_MAP relocation (200 -> 512 regions, delta +0x{STRAT_MAP_DELTA:X}, size 0x64C88)",
        "kStratMapRelocs",
        strat_map_entries,
    )
    write_header(
        out_dir / "world_info_relocs.h",
        f"WORLD_INFO relocation (31 -> 64 factions, delta +0x{WORLD_INFO_DELTA:X}, size 0x1260)",
        "kWorldInfoRelocs",
        world_info_entries,
    )
    write_header(
        out_dir / "battle_relocs.h",
        "BATTLE zero-shift tail relocation (alliance_for_faction[64] +0x10FA0 -> +0x11500, size 0x11600)",
        "kBattleRelocs",
        battle_entries,
    )

    m1_lines = [
        "#ifndef MFMTW_MATRIX1_CALL_SITE_DEFINED",
        "#define MFMTW_MATRIX1_CALL_SITE_DEFINED",
        "struct Matrix1CallSite {",
        "  uint64_t patch_va;",
        "  uint8_t insn_len;",
        "  uint8_t stub_len;",
        "  uint8_t expected[12];",
        "  uint8_t stub[16];",
        "};",
        "#endif",
        "",
        "inline constexpr Matrix1CallSite kMatrix1CallSites[] = {",
    ]
    for sva, exp_hex, stub_hex, desc in MATRIX1_CALL_SITES:
        exp_b = bytes.fromhex(exp_hex)
        stub_b = bytes.fromhex(stub_hex)
        exp_pad = ", ".join(f"0x{x:02x}" for x in exp_b.ljust(12, b"\x00"))
        stub_pad = ", ".join(f"0x{x:02x}" for x in stub_b.ljust(16, b"\x00"))
        m1_lines.append(
            f"    {{0x{sva:x}ULL, {len(exp_b)}U, {len(stub_b)}U, {{{exp_pad}}}, {{{stub_pad}}}}},  // {desc}"
        )
    m1_lines.append("};")
    m1_lines.append(f"inline constexpr size_t kMatrix1CallSitesCount = {len(MATRIX1_CALL_SITES)};")

    write_header(
        out_dir / "campaign_relocs.h",
        "CAMPAIGN zero-shift tail relocation + DIPLOMACY_MATRIX 64x64 (size 0x235000)",
        "kCampaignRelocs",
        campaign_entries,
        extra_text="\n".join(m1_lines),
    )
    print("Wrote all 4 relocation headers successfully.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
