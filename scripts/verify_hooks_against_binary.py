#!/usr/bin/env python3
"""Statically verify every extender hook, patch, and relocation table against Feral's Mach-O binary."""

from __future__ import annotations

import bisect
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
import re
import struct
import subprocess
import sys
from typing import Dict, Iterable, List, Optional, Tuple


DEFAULT_BINARY_PATH = (
    Path.home()
    / "Library/Application Support/Steam/steamapps/common/Medieval II Total War"
    / "Medieval II Total War.app/Contents/MacOS/Medieval II Total War"
)


class MachOImage:
    """Minimal read-only 64-bit Mach-O reader using LC_SEGMENT_64 and LC_FUNCTION_STARTS."""

    def __init__(self, path: Path) -> None:
        self.path = path
        self.data = path.read_bytes()
        magic = struct.unpack_from("<I", self.data, 0)[0]
        if magic != 0xFEEDFACF:
            raise ValueError(f"Expected 64-bit Mach-O magic 0xFEEDFACF at {path}, got {magic:#x}")

        _, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", self.data, 0)
        self.segments: List[Tuple[str, int, int, int, int]] = []
        self.sections: Dict[Tuple[str, str], Tuple[int, int, int]] = {}
        self.func_starts: List[int] = []
        text_vmaddr = 0
        fs_off = 0
        fs_size = 0

        off = 32
        for _ in range(ncmds):
            cmd, cmdsize = struct.unpack_from("<II", self.data, off)
            if cmd == 0x19:  # LC_SEGMENT_64
                segname = self.data[off + 8 : off + 24].split(b"\x00", 1)[0].decode("ascii", "replace")
                vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<QQQQ", self.data, off + 24)
                nsects = struct.unpack_from("<I", self.data, off + 64)[0]
                self.segments.append((segname, vmaddr, vmsize, fileoff, filesize))
                if segname == "__TEXT":
                    text_vmaddr = vmaddr
                sect_off = off + 72
                for _ in range(nsects):
                    sectname = (
                        self.data[sect_off : sect_off + 16].split(b"\x00", 1)[0].decode("ascii", "replace")
                    )
                    s_addr, s_size = struct.unpack_from("<QQ", self.data, sect_off + 32)
                    s_offset = struct.unpack_from("<I", self.data, sect_off + 48)[0]
                    self.sections[(segname, sectname)] = (s_addr, s_size, s_offset)
                    sect_off += 80
            elif cmd == 0x26:  # LC_FUNCTION_STARTS
                fs_off, fs_size = struct.unpack_from("<II", self.data, off + 8)
            off += cmdsize

        if fs_size > 0 and text_vmaddr != 0:
            cur = text_vmaddr
            p = fs_off
            end = fs_off + fs_size
            while p < end:
                val = 0
                shift = 0
                while p < end:
                    b = self.data[p]
                    p += 1
                    val |= (b & 0x7F) << shift
                    if not (b & 0x80):
                        break
                    shift += 7
                if val == 0:
                    break
                cur += val
                self.func_starts.append(cur)

    def va_to_file_offset(self, va: int) -> Optional[int]:
        for _, vmaddr, _, fileoff, filesize in self.segments:
            if vmaddr <= va < vmaddr + filesize:
                return fileoff + (va - vmaddr)
        return None

    def read_bytes(self, va: int, length: int) -> Optional[bytes]:
        foff = self.va_to_file_offset(va)
        if foff is None or foff + length > len(self.data):
            return None
        return self.data[foff : foff + length]

    def read_u64(self, va: int) -> Optional[int]:
        raw = self.read_bytes(va, 8)
        if raw is None:
            return None
        return struct.unpack("<Q", raw)[0]

    def containing_func_start(self, va: int) -> Optional[int]:
        idx = bisect.bisect_right(self.func_starts, va) - 1
        if idx < 0:
            return None
        return self.func_starts[idx]

    def next_func_start(self, va: int) -> Optional[int]:
        idx = bisect.bisect_right(self.func_starts, va)
        if idx >= len(self.func_starts):
            return None
        return self.func_starts[idx]


@dataclass
class DisasmInsn:
    addr: int
    raw: bytes
    mnemonic: str
    operands: str

    @property
    def end(self) -> int:
        return self.addr + len(self.raw)


def strip_cpp_comments(src: str) -> str:
    """Remove // and /* */ comments while preserving string literals and line count."""
    out: List[str] = []
    i = 0
    n = len(src)
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                ch = src[i]
                out.append(ch)
                i += 1
                if ch == "\\" and i < n:
                    out.append(src[i])
                    i += 1
                elif ch == quote:
                    break
        elif c == "/" and i + 1 < n and src[i + 1] == "/":
            i += 2
            while i < n and src[i] != "\n":
                i += 1
        elif c == "/" and i + 1 < n and src[i + 1] == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                if src[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def split_top_level(text: str, sep: str = ",") -> List[str]:
    """Split comma-separated items while respecting (), {}, [] and strings."""
    parts: List[str] = []
    cur: List[str] = []
    depth_paren = 0
    depth_brace = 0
    depth_bracket = 0
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            quote = c
            cur.append(c)
            i += 1
            while i < n:
                ch = text[i]
                cur.append(ch)
                i += 1
                if ch == "\\" and i < n:
                    cur.append(src[i] if False else text[i])
                    i += 1
                elif ch == quote:
                    break
            continue
        if c == "(":
            depth_paren += 1
        elif c == ")":
            depth_paren -= 1
        elif c == "{":
            depth_brace += 1
        elif c == "}":
            depth_brace -= 1
        elif c == "[":
            depth_bracket += 1
        elif c == "]":
            depth_bracket -= 1
        elif c == sep and depth_paren == 0 and depth_brace == 0 and depth_bracket == 0:
            parts.append("".join(cur).strip())
            cur = []
            i += 1
            continue
        cur.append(c)
        i += 1
    tail = "".join(cur).strip()
    if tail:
        parts.append(tail)
    return parts


def find_matching_delim(text: str, open_idx: int, open_ch: str, close_ch: str) -> int:
    depth = 0
    i = open_idx
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            quote = c
            i += 1
            while i < n:
                if text[i] == "\\":
                    i += 2
                elif text[i] == quote:
                    i += 1
                    break
                else:
                    i += 1
            continue
        if c == open_ch:
            depth += 1
        elif c == close_ch:
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise ValueError(f"Unmatched {open_ch} at index {open_idx}")


def eval_int_expr(expr: str, scalars: Dict[str, int]) -> int:
    cleaned = expr.strip()
    # Strip C++ casts / sizeof not needed for address constants
    cleaned = re.sub(r"\bstatic_cast<[^>]+>\s*\(", "(", cleaned)
    # Replace integer suffixes (ULL, UL, LL, U, L)
    cleaned = re.sub(r"\b(0x[0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", cleaned)
    # Substitute known scalar names
    def repl_ident(m: re.Match[str]) -> str:
        name = m.group(0)
        if name in scalars:
            return str(scalars[name])
        raise KeyError(name)

    # Match addr::kName or kName
    replaced = re.sub(r"\b(?:[A-Za-z_]\w*::)?[A-Za-z_]\w*\b", repl_ident, cleaned)
    return int(eval(replaced, {"__builtins__": {}}, {}))


def eval_size_expr(expr: str, scalars: Dict[str, int], byte_arrays: Dict[str, bytes]) -> int:
    s = expr.strip()
    m = re.fullmatch(r"sizeof\(\s*([A-Za-z_]\w*)\s*\)", s)
    if m:
        name = m.group(1)
        if name in byte_arrays:
            return len(byte_arrays[name])
        if name == "void*":
            return 8
    return eval_int_expr(s, scalars)


def parse_scalars_and_arrays(
    clean_text: str, prefix_ns: str = "", shared_scalars: Optional[Dict[str, int]] = None
) -> Tuple[Dict[str, int], Dict[str, bytes], Dict[str, List[int]], Dict[str, List[Tuple[int, int]]]]:
    scalars: Dict[str, int] = dict(shared_scalars or {})
    byte_arrays: Dict[str, bytes] = {}
    u64_arrays: Dict[str, List[int]] = {}
    fixup_arrays: Dict[str, List[Tuple[int, int]]] = {}

    # 1. Scalar uint64_t / uint32_t / size_t constexprs
    for m in re.finditer(
        r"\b(?:inline\s+|static\s+)?constexpr\s+(?:uint64_t|uint32_t|size_t)\s+([A-Za-z_]\w*)\s*=\s*([^;{}]+);",
        clean_text,
    ):
        name, rhs = m.group(1), m.group(2)
        try:
            val = eval_int_expr(rhs, scalars)
            scalars[name] = val
            if prefix_ns:
                scalars[f"{prefix_ns}{name}"] = val
        except Exception:
            pass

    # 2. Byte / u64 / RipRelFixup brace initializers
    for m in re.finditer(
        r"\b(?:inline\s+|static\s+)?constexpr\s+(uint8_t|uint64_t|RipRelFixup)\s+"
        r"([A-Za-z_]\w*)(?:\s*\[[^\]]*\])?\s*(?:=\s*)?\{",
        clean_text,
    ):
        kind = m.group(1)
        name = m.group(2)
        brace_open = m.end() - 1
        brace_close = find_matching_delim(clean_text, brace_open, "{", "}")
        body = clean_text[brace_open + 1 : brace_close]
        if kind == "uint8_t":
            elems = [eval_int_expr(x, scalars) & 0xFF for x in split_top_level(body)]
            byte_arrays[name] = bytes(elems)
        elif kind == "uint64_t":
            elems = [eval_int_expr(x, scalars) for x in split_top_level(body)]
            u64_arrays[name] = elems
            if prefix_ns:
                u64_arrays[f"{prefix_ns}{name}"] = elems
        elif kind == "RipRelFixup":
            stripped = body.strip()
            if stripped.startswith("{"):
                pairs = []
                for item in split_top_level(stripped):
                    inner = item.strip().lstrip("{").rstrip("}")
                    nums = [eval_int_expr(x, scalars) for x in split_top_level(inner)]
                    pairs.append((nums[0], nums[1]))
                fixup_arrays[name] = pairs
            else:
                nums = [eval_int_expr(x, scalars) for x in split_top_level(stripped)]
                fixup_arrays[name] = [(nums[0], nums[1])]

    return scalars, byte_arrays, u64_arrays, fixup_arrays


@dataclass
class CheckItem:
    file: str
    line: int
    kind: str  # Detour, DetourRelocated, MidJump, CallPatch, PatchBytes, PatchRipDisp32, PatchVtableSlot
    label: str
    va: int
    length: int = 0
    expected_bytes: Optional[bytes] = None
    trampoline: bool = False
    fixups: Optional[List[Tuple[int, int]]] = None
    disp_offset: int = 0
    expected_target: int = 0
    multi_insn: bool = False


def line_of(text: str, pos: int) -> int:
    return text.count("\n", 0, pos) + 1


def resolve_byte_ptr(expr: str, byte_arrays: Dict[str, bytes]) -> Optional[bytes]:
    s = expr.strip()
    if s in byte_arrays:
        return byte_arrays[s]
    return None


def parse_reloc_headers(src_dir: Path, scalars: Dict[str, int]) -> Tuple[Dict[str, List[Tuple[int, int]]], Dict[str, List[Tuple[int, int, bytes]]]]:
    """Parse k*Relocs[] and kMatrix1CallSites[] tables from *_relocs.h headers."""
    reloc_tables: Dict[str, List[Tuple[int, int]]] = {}
    matrix1_tables: Dict[str, List[Tuple[int, int, bytes]]] = {}

    for hpath in sorted(src_dir.glob("*_relocs.h")):
        txt = strip_cpp_comments(hpath.read_text())
        for m in re.finditer(
            r"inline\s+constexpr\s+(RelocEntry|Matrix1CallSite)\s+([A-Za-z_]\w*)\[\]\s*=\s*\{",
            txt,
        ):
            kind, name = m.group(1), m.group(2)
            open_b = m.end() - 1
            close_b = find_matching_delim(txt, open_b, "{", "}")
            body = txt[open_b + 1 : close_b]
            if kind == "RelocEntry":
                rows: List[Tuple[int, int]] = []
                for item in split_top_level(body):
                    inner = item.strip()[1:-1]
                    cols = split_top_level(inner)
                    va = eval_int_expr(cols[0], scalars)
                    exp_u32 = eval_int_expr(cols[1], scalars)
                    rows.append((va, exp_u32))
                reloc_tables[name] = rows
                reloc_tables[f"relocs::{name}"] = rows
            else:
                rows2: List[Tuple[int, int, bytes]] = []
                for item in split_top_level(body):
                    inner = item.strip()[1:-1]
                    cols = split_top_level(inner)
                    va = eval_int_expr(cols[0], scalars)
                    insn_len = eval_int_expr(cols[1], scalars)
                    exp_raw = cols[3].strip()[1:-1]
                    exp_bytes = bytes(eval_int_expr(x, scalars) & 0xFF for x in split_top_level(exp_raw))[:insn_len]
                    rows2.append((va, insn_len, exp_bytes))
                matrix1_tables[name] = rows2
                matrix1_tables[f"relocs::{name}"] = rows2

    return reloc_tables, matrix1_tables


def collect_checks_from_sources(src_dir: Path) -> Tuple[List[CheckItem], List[str]]:
    checks: List[CheckItem] = []
    parse_errors: List[str] = []

    addr_txt = strip_cpp_comments((src_dir / "feral_addresses.h").read_text())
    shared_scalars, _, shared_u64_arrays, _ = parse_scalars_and_arrays(addr_txt, prefix_ns="addr::")
    reloc_tables, matrix1_tables = parse_reloc_headers(src_dir, shared_scalars)

    target_fns = {
        "InstallDetour",
        "InstallDetourRelocated",
        "InstallMidFunctionJump",
        "InstallCallPatch",
        "PatchBytes",
        "PatchRipDisp32",
        "PatchRipDisp32ToAddr",
        "PatchVtableSlot",
        "InstallCasStoreZero",
        "InstallCasStoreReg32",
        "InstallCasLoadU16",
        "install_char_fac_patch",
    }

    call_pattern = re.compile(
        r"(?<![A-Za-z0-9_])(" + "|".join(sorted(target_fns)) + r")\s*\("
    )

    for cpp in sorted(src_dir.glob("*.cpp")):
        if cpp.name in {"hook_engine.cpp", "qol_features.cpp", "garrison.cpp"}:
            continue
        raw = cpp.read_text()
        clean = strip_cpp_comments(raw)
        scalars, byte_arrays, u64_arrays, fixup_arrays = parse_scalars_and_arrays(
            clean, shared_scalars=shared_scalars
        )
        u64_arrays.update(shared_u64_arrays)

        # Parse RegionRefSite kSites[] in hooks_regions.cpp if present
        region_ref_sites: List[Tuple[int, bytes, int, str]] = []
        rm = re.search(
            r"static\s+constexpr\s+RegionRefSite\s+kSites\[\]\s*=\s*\{",
            clean,
        )
        if rm:
            open_b = rm.end() - 1
            close_b = find_matching_delim(clean, open_b, "{", "}")
            for item in split_top_level(clean[open_b + 1 : close_b]):
                inner = item.strip()[1:-1]
                cols = split_top_level(inner)
                va = eval_int_expr(cols[0], scalars)
                pfx = bytes(eval_int_expr(x, scalars) & 0xFF for x in split_top_level(cols[1].strip()[1:-1]))
                exp_tgt = eval_int_expr(cols[2], scalars)
                lbl = cols[4].strip().strip('"')
                region_ref_sites.append((va, pfx, exp_tgt, lbl))

        for m in call_pattern.finditer(clean):
            fn = m.group(1)
            lineno = line_of(clean, m.start())
            open_p = m.end() - 1
            close_p = find_matching_delim(clean, open_p, "(", ")")
            arg_str = clean[open_p + 1 : close_p]
            # Skip helper definitions / declarations (contain parameter type keywords)
            if re.search(r"\b(?:uint64_t|uint8_t|size_t|const|void|Reg|CReg)\b", arg_str) and (
                "reinterpret_cast" not in arg_str
            ):
                # Distinguish function definitions from call sites
                after = clean[close_p + 1 : close_p + 32].lstrip()
                if after.startswith("{") or after.startswith(";") and "const char*" in arg_str:
                    continue
            # Also skip forward declarations where params contain 'const char* label)'
            if "const char* label" in arg_str or "uint64_t insn_va" in arg_str or "uint64_t static_va" in arg_str:
                continue

            args = split_top_level(arg_str)
            try:
                if fn == "InstallDetour":
                    va = eval_int_expr(args[0], scalars)
                    stolen_len = eval_int_expr(args[1], scalars)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    exp_len = eval_size_expr(args[3], scalars, byte_arrays)
                    has_tramp = args[5].strip() not in {"nullptr", "NULL", "0"}
                    label = args[6].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) >= exp_len
                    checks.append(
                        CheckItem(
                            cpp.name, lineno, "Detour", label, va, stolen_len,
                            exp_bytes[:exp_len], trampoline=has_tramp
                        )
                    )
                elif fn == "InstallDetourRelocated":
                    va = eval_int_expr(args[0], scalars)
                    stolen_len = eval_int_expr(args[1], scalars)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    exp_len = eval_size_expr(args[3], scalars, byte_arrays)
                    fix_arg = args[4].strip().lstrip("&")
                    fix_cnt = eval_int_expr(args[5], scalars)
                    has_tramp = args[7].strip() not in {"nullptr", "NULL", "0"}
                    label = args[8].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) >= exp_len
                    fixups = fixup_arrays[fix_arg][:fix_cnt]
                    checks.append(
                        CheckItem(
                            cpp.name, lineno, "DetourRelocated", label, va, stolen_len,
                            exp_bytes[:exp_len], trampoline=has_tramp, fixups=fixups
                        )
                    )
                elif fn == "InstallMidFunctionJump":
                    va = eval_int_expr(args[0], scalars)
                    stolen_len = eval_size_expr(args[1], scalars, byte_arrays)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    label = args[4].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) == stolen_len
                    checks.append(
                        CheckItem(cpp.name, lineno, "MidJump", label, va, stolen_len, exp_bytes)
                    )
                elif fn == "InstallCallPatch":
                    va_expr = args[0].strip()
                    if va_expr == "va" and cpp.name in {"hooks_cas_fix.cpp", "hooks_limits.cpp"}:
                        continue
                    if va_expr == "s.patch_va":
                        for idx, (rva, rlen, rexp) in enumerate(matrix1_tables["relocs::kMatrix1CallSites"]):
                            checks.append(
                                CheckItem(
                                    cpp.name, lineno, "CallPatch", f"Matrix1Stride_{idx}",
                                    rva, rlen, rexp, multi_insn=True
                                )
                            )
                        continue
                    va = eval_int_expr(va_expr, scalars)
                    insn_len = eval_size_expr(args[1], scalars, byte_arrays)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    label = args[5].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) == insn_len
                    checks.append(
                        CheckItem(
                            cpp.name, lineno, "CallPatch", label, va, insn_len, exp_bytes,
                            multi_insn=(label.startswith((
                                "CharEntries_", "CampaignHeader_", "EventDesc_",
                                "UiBuildingFacIconsCap",
                            )))
                        )
                    )
                elif fn in {"InstallCasStoreZero", "InstallCasStoreReg32"}:
                    va = eval_int_expr(args[0], scalars)
                    insn_len = eval_int_expr(args[1], scalars)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    label = args[-1].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) == insn_len
                    checks.append(
                        CheckItem(cpp.name, lineno, "CallPatch", label, va, insn_len, exp_bytes)
                    )
                elif fn == "InstallCasLoadU16":
                    va = eval_int_expr(args[0], scalars)
                    insn_len = eval_int_expr(args[1], scalars)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    label = args[-1].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) == insn_len
                    checks.append(
                        CheckItem(cpp.name, lineno, "CallPatch", label, va, insn_len, exp_bytes)
                    )
                elif fn == "install_char_fac_patch":
                    va = eval_int_expr(args[0], scalars)
                    insn_len = eval_int_expr(args[1], scalars)
                    exp_bytes = resolve_byte_ptr(args[2], byte_arrays)
                    label = args[-1].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) == insn_len
                    checks.append(
                        CheckItem(cpp.name, lineno, "CallPatch", label, va, insn_len, exp_bytes)
                    )
                elif fn == "PatchBytes":
                    va_expr = args[0].strip()
                    if va_expr == "site.va":
                        # Table-driven sites: static constexpr Site kSites[] or constexpr RetPatchSite kRetPatchSites[]
                        sm = re.search(r"static\s+constexpr\s+Site\s+kSites\[\]\s*=\s*\{", clean)
                        if sm is not None:
                            ob = sm.end() - 1
                            cb = find_matching_delim(clean, ob, "{", "}")
                            base_label = args[4].strip().strip('"')
                            for idx, item in enumerate(split_top_level(clean[ob + 1 : cb])):
                                item = item.strip()
                                if not item:
                                    continue
                                cols = split_top_level(item[1:-1])
                                sva = eval_int_expr(cols[0], scalars)
                                slen = eval_int_expr(cols[1], scalars)
                                sexp = bytes(
                                    eval_int_expr(x, scalars) & 0xFF
                                    for x in split_top_level(cols[2].strip()[1:-1])
                                )
                                assert len(sexp) == slen
                                checks.append(
                                    CheckItem(cpp.name, lineno, "PatchBytes", f"{base_label}[{idx}]",
                                              sva, slen, sexp)
                                )
                            continue
                        rm = re.search(r"constexpr\s+RetPatchSite\s+kRetPatchSites\[\]\s*=\s*\{", clean)
                        assert rm is not None
                        ob = rm.end() - 1
                        cb = find_matching_delim(clean, ob, "{", "}")
                        for idx, item in enumerate(split_top_level(clean[ob + 1 : cb])):
                            item = item.strip()
                            if not item:
                                continue
                            cols = split_top_level(item[1:-1])
                            sva = eval_int_expr(cols[0], scalars)
                            sexp = bytes(
                                eval_int_expr(x, scalars) & 0xFF
                                for x in split_top_level(cols[1].strip()[1:-1])
                            )
                            slabel = cols[2].strip().strip('"')
                            checks.append(
                                CheckItem(cpp.name, lineno, "PatchBytes", slabel,
                                          sva, len(sexp), sexp)
                            )
                        continue
                    if va_expr == "e.patch_va":
                        # Determine which table is iterated nearby
                        window = clean[max(0, m.start() - 300) : m.start()]
                        tbl_match = re.findall(r"(relocs::k[A-Za-z_]\w*)", window)
                        tbl_name = tbl_match[-1]
                        base_label = args[4].strip().strip('"')
                        for rva, exp_u32 in reloc_tables[tbl_name]:
                            checks.append(
                                CheckItem(
                                    cpp.name, lineno, "RelocEntry", base_label,
                                    rva, 4, struct.pack("<I", exp_u32)
                                )
                            )
                        continue
                    arr_m = re.fullmatch(r"([A-Za-z0-9_:]+)\s*\[\s*i\s*\]", va_expr)
                    exp_bytes = resolve_byte_ptr(args[1], byte_arrays)
                    blen = eval_size_expr(args[3], scalars, byte_arrays)
                    label = args[4].strip().strip('"')
                    assert exp_bytes is not None and len(exp_bytes) >= blen
                    if arr_m:
                        arr_name = arr_m.group(1)
                        for idx, ava in enumerate(u64_arrays[arr_name]):
                            checks.append(
                                CheckItem(
                                    cpp.name, lineno, "PatchBytes", f"{label}[{idx}]",
                                    ava, blen, exp_bytes[:blen]
                                )
                            )
                    else:
                        va = eval_int_expr(va_expr, scalars)
                        checks.append(
                            CheckItem(
                                cpp.name, lineno, "PatchBytes", label, va, blen, exp_bytes[:blen]
                            )
                        )
                elif fn == "PatchRipDisp32":
                    va_expr = args[0].strip()
                    disp_off = eval_int_expr(args[1], scalars)
                    insn_len = eval_int_expr(args[2], scalars)
                    pfx_bytes = resolve_byte_ptr(args[3], byte_arrays)
                    pfx_len = eval_int_expr(args[4], scalars)
                    exp_target = eval_int_expr(args[5], scalars)
                    label = args[7].strip().strip('"') if args[7].strip().startswith('"') else args[7].strip()
                    assert pfx_bytes is not None and len(pfx_bytes) >= pfx_len
                    arr_m = re.fullmatch(r"([A-Za-z0-9_:]+)\s*\[\s*i\s*\]", va_expr)
                    if arr_m:
                        arr_name = arr_m.group(1)
                        for idx, ava in enumerate(u64_arrays[arr_name]):
                            checks.append(
                                CheckItem(
                                    cpp.name, lineno, "PatchRipDisp32", f"{label}_{idx}",
                                    ava, insn_len, pfx_bytes[:pfx_len],
                                    disp_offset=disp_off, expected_target=exp_target
                                )
                            )
                    else:
                        va = eval_int_expr(va_expr, scalars)
                        checks.append(
                            CheckItem(
                                cpp.name, lineno, "PatchRipDisp32", label, va, insn_len,
                                pfx_bytes[:pfx_len], disp_offset=disp_off, expected_target=exp_target
                            )
                        )
                elif fn == "PatchRipDisp32ToAddr":
                    if args[0].strip() == "s.insn_va":
                        disp_off = eval_int_expr(args[1], scalars)
                        insn_len = eval_int_expr(args[2], scalars)
                        for rva, pfx, exp_tgt, lbl in region_ref_sites:
                            checks.append(
                                CheckItem(
                                    cpp.name, lineno, "PatchRipDisp32", lbl, rva, insn_len,
                                    pfx, disp_offset=disp_off, expected_target=exp_tgt
                                )
                            )
                    else:
                        va = eval_int_expr(args[0], scalars)
                        disp_off = eval_int_expr(args[1], scalars)
                        insn_len = eval_int_expr(args[2], scalars)
                        pfx_bytes = resolve_byte_ptr(args[3], byte_arrays)
                        pfx_len = eval_size_expr(args[4], scalars, byte_arrays)
                        exp_tgt = eval_int_expr(args[5], scalars)
                        label = args[7].strip().strip('"')
                        assert pfx_bytes is not None and len(pfx_bytes) >= pfx_len
                        checks.append(
                            CheckItem(
                                cpp.name, lineno, "PatchRipDisp32", label, va, insn_len,
                                pfx_bytes[:pfx_len], disp_offset=disp_off, expected_target=exp_tgt
                            )
                        )
                elif fn == "PatchVtableSlot":
                    slot_va = eval_int_expr(args[0], scalars)
                    exp_tgt = eval_int_expr(args[1], scalars)
                    label = args[4].strip().strip('"')
                    checks.append(
                        CheckItem(
                            cpp.name, lineno, "PatchVtableSlot", label, slot_va,
                            length=8, expected_target=exp_tgt
                        )
                    )
            except Exception as exc:
                parse_errors.append(f"{cpp.name}:{lineno} ({fn}): {exc}")

    return checks, parse_errors


def in_text(img: "MachOImage", va: int) -> bool:
    sec = img.sections.get(("__TEXT", "__text"))
    return bool(sec) and sec[0] <= va < sec[0] + sec[1]


def disassemble_ranges(
    img: MachOImage, ranges: List[Tuple[int, int]]
) -> Dict[int, List[DisasmInsn]]:
    """Run xcrun objdump once per enclosing function range and parse x86_64 instructions."""
    by_fn: Dict[int, int] = {}
    for va, end_va in ranges:
        fn_start = img.containing_func_start(va)
        if fn_start is None:
            fn_start = va
        by_fn[fn_start] = max(by_fn.get(fn_start, 0), end_va)

    disasm: Dict[int, List[DisasmInsn]] = {}
    insn_re = re.compile(r"^\s*([0-9a-fA-F]+):\s+((?:[0-9a-fA-F]{2}\s)+)\s+(\S+)(?:\s+(.*))?$")
    for fn_start, stop_va in sorted(by_fn.items()):
        # Whole containing function (capped), so every branch that could land inside a
        # patched range is visible to check_branches_into_patches().
        nxt = img.next_func_start(fn_start)
        fn_stop = stop_va + 16
        if nxt is not None and nxt > fn_stop:
            fn_stop = min(nxt, fn_start + 0x80000)
        cmd = [
            "xcrun",
            "objdump",
            "-d",
            f"--start-address={hex(fn_start)}",
            f"--stop-address={hex(fn_stop)}",
            str(img.path),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, check=True)
        insns: List[DisasmInsn] = []
        for line in res.stdout.splitlines():
            m = insn_re.match(line)
            if not m:
                continue
            addr = int(m.group(1), 16)
            raw = bytes.fromhex(m.group(2).strip())
            mnem = m.group(3)
            ops = (m.group(4) or "").strip()
            insns.append(DisasmInsn(addr, raw, mnem, ops))
        disasm[fn_start] = insns
    return disasm


def is_rip_sensitive_insn(insn: DisasmInsn, va: int, stolen_len: int) -> Tuple[bool, str]:
    """Return (is_sensitive, reason) if instruction in trampoline cannot be copied verbatim."""
    if "(%rip)" in insn.operands:
        return True, f"RIP-relative operand ({insn.mnemonic} {insn.operands})"
    mn = insn.mnemonic.lower()
    if mn.startswith("call"):
        if not insn.operands.startswith("*"):
            return True, f"relative call ({insn.mnemonic} {insn.operands})"
    elif mn == "jmp" or mn.startswith("j"):
        if not insn.operands.startswith("*"):
            # Extract branch target address
            tm = re.search(r"0x([0-9a-fA-F]+)", insn.operands)
            if tm:
                tgt = int(tm.group(1), 16)
                if not (va <= tgt < va + stolen_len):
                    return True, f"relative branch outside trampoline ({insn.mnemonic} {insn.operands})"
    return False, ""


def verify_relocate_edu_db(img: MachOImage) -> Tuple[bool, str]:
    """Replicate RelocateEduDb's __TEXT scan to confirm 137 exact hits."""
    text_sect = img.sections.get(("__TEXT", "__text"))
    if not text_sect:
        return False, "Missing (__TEXT, __text) section"
    text_va, text_size, text_foff = text_sect
    buf = img.data[text_foff : text_foff + text_size]
    edu_offsets = {
        0xA0288, 0xA0290, 0xA0298, 0xA02A8, 0xA02B0, 0xA02B8, 0xA02BC,
        0xA125C, 0xA1260, 0xA1268, 0xA1278, 0xA1280, 0xA1288, 0xA12A8,
    }
    false_pos = 0x10116DD54
    hits = 0
    for pos in range(2, len(buf) - 3):
        val = struct.unpack_from("<I", buf, pos)[0]
        if val not in edu_offsets:
            continue
        va = text_va + pos
        if va == false_pos:
            continue
        b1 = buf[pos - 1]
        b2 = buf[pos - 2]
        is_addq_rdi = (b2 == 0x81 and b1 == 0xC7)
        is_rel_branch = (b1 in (0xE8, 0xE9)) or (b2 == 0x0F and 0x80 <= b1 <= 0x8F)
        is_modrm_disp32 = (0x80 <= b1 <= 0xBF) or (0x80 <= b2 <= 0xBF and (b2 & 0x07) == 0x04)
        if is_addq_rdi or ((not is_rel_branch) and is_modrm_disp32):
            hits += 1
    return hits == 137, f"RelocateEduDb scan hits={hits} (expected 137)"


_BRANCH_RE = re.compile(r"^(j[a-z]+|call[a-z]*)$")


def check_branches_into_patches(
    img: "MachOImage", checks: List["CheckItem"], disasm_map: Dict[int, List[DisasmInsn]]
) -> List[str]:
    """A patch that rewrites code (jump/call stubs, byte rewrites) must never have a branch
    from OUTSIDE the patch landing strictly INSIDE it: that branch would execute the middle of
    the new bytes (2026-12-19 crash: HistoricEventPicFallback covered join point 0x1004f2f00).
    Checks direct jmp/jcc/call in the containing function and its switch jump tables."""
    errors: List[str] = []
    kinds = {"Detour", "DetourRelocated", "MidJump", "CallPatch", "PatchBytes"}
    for c in checks:
        if c.kind not in kinds:
            continue
        span = c.length if c.length > 0 else len(c.expected_bytes or b"")
        if span <= 1:
            continue
        lo, hi = c.va, c.va + span
        fn_start = img.containing_func_start(c.va) or c.va
        insns = disasm_map.get(fn_start)
        if not insns:
            continue
        fn_end = img.next_func_start(fn_start) or (insns[-1].end if insns else hi)
        bad: List[str] = []
        last_lea: Dict[str, int] = {}
        for ins in insns:
            mn = ins.mnemonic.lower()
            if _BRANCH_RE.match(mn) and not ins.operands.startswith("*"):
                m = re.match(r"0x([0-9a-fA-F]+)", ins.operands)
                if m:
                    tgt = int(m.group(1), 16)
                    if lo < tgt < hi and not (lo <= ins.addr < hi):
                        bad.append(f"{mn} at {ins.addr:#x} -> {tgt:#x}")
            if mn == "leaq" and "(%rip)" in ins.operands:
                t = re.search(r"##\s*0x([0-9a-fA-F]+)", ins.operands)
                r = re.search(r"\),\s*%(\w+)", ins.operands)
                if t and r:
                    last_lea[r.group(1)] = int(t.group(1), 16)
            if mn == "movslq":
                m = re.match(r"\(%(\w+),%\w+,4\)", ins.operands)
                if m and m.group(1) in last_lea:
                    table = last_lea[m.group(1)]
                    for k in range(4096):
                        raw = img.read_bytes(table + 4 * k, 4)
                        if raw is None:
                            break
                        tgt = table + struct.unpack("<i", raw)[0]
                        if not (fn_start <= tgt < fn_end):
                            break
                        if lo < tgt < hi:
                            bad.append(f"jump table {table:#x}[{k}] (used at {ins.addr:#x}) -> {tgt:#x}")
        for b in bad:
            errors.append(
                f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}..{hi:#x}: "
                f"branch lands INSIDE patched bytes: {b}"
            )
    return errors


def main() -> int:
    bin_path = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_BINARY_PATH
    if not bin_path.is_file():
        print(f"ERROR: Feral binary not found at {bin_path}", file=sys.stderr)
        return 2

    repo_root = Path(__file__).resolve().parent.parent
    src_dir = repo_root / "feral-extender" / "src"

    img = MachOImage(bin_path)
    checks, parse_errors = collect_checks_from_sources(src_dir)
    if parse_errors:
        print(f"ERROR: Failed to parse {len(parse_errors)} call sites:", file=sys.stderr)
        for e in parse_errors:
            print(f"  {e}", file=sys.stderr)
        return 1

    # Gather code ranges needing x86_64 instruction-boundary verification
    disasm_requests: List[Tuple[int, int]] = []
    for c in checks:
        if c.kind in {"Detour", "DetourRelocated", "MidJump", "CallPatch", "PatchRipDisp32"}:
            disasm_requests.append((c.va, c.va + c.length))
        elif c.kind == "PatchBytes" and c.expected_bytes and len(c.expected_bytes) > 1 and in_text(img, c.va):
            disasm_requests.append((c.va, c.va + len(c.expected_bytes)))
    disasm_map = disassemble_ranges(img, disasm_requests)

    failures: List[str] = []
    counts: Dict[str, int] = defaultdict(int)

    for c in checks:
        counts[c.kind] += 1

        if c.kind == "PatchVtableSlot":
            q = img.read_u64(c.va)
            if q != c.expected_target:
                failures.append(
                    f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                    f"got {q:#x}, expected {c.expected_target:#x}"
                )
            continue

        assert c.expected_bytes is not None
        actual = img.read_bytes(c.va, len(c.expected_bytes))
        if actual != c.expected_bytes:
            act_hex = actual.hex() if actual is not None else "<unmapped>"
            failures.append(
                f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                f"bytes {act_hex} != expected {c.expected_bytes.hex()}"
            )
            continue

        if c.kind == "PatchRipDisp32":
            raw_disp = img.read_bytes(c.va + c.disp_offset, 4)
            if raw_disp is None:
                failures.append(f"{c.file}:{c.line} [{c.kind} {c.label}]: unmapped disp32")
                continue
            disp = struct.unpack("<i", raw_disp)[0]
            tgt = c.va + c.length + disp
            if tgt != c.expected_target:
                failures.append(
                    f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                    f"decoded target {tgt:#x} != expected {c.expected_target:#x}"
                )

        if c.kind in {"Detour", "DetourRelocated", "MidJump", "CallPatch", "PatchRipDisp32"}:
            fn_start = img.containing_func_start(c.va) or c.va
            insns = disasm_map.get(fn_start, [])
            starts = {ins.addr: ins for ins in insns}
            ends = {ins.end: ins for ins in insns}
            if c.va not in starts:
                failures.append(
                    f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                    f"start VA is NOT an instruction boundary (fn_start={fn_start:#x})"
                )
                continue
            if (c.va + c.length) not in ends:
                failures.append(
                    f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                    f"end VA {(c.va + c.length):#x} (len={c.length}) SPLITS an instruction!"
                )
                continue

            if c.kind in {"Detour", "DetourRelocated"} and c.trampoline:
                stolen_insns = [ins for ins in insns if c.va <= ins.addr < c.va + c.length]
                rip_insns: List[Tuple[DisasmInsn, str]] = []
                for ins in stolen_insns:
                    sens, reason = is_rip_sensitive_insn(ins, c.va, c.length)
                    if sens:
                        rip_insns.append((ins, reason))

                if c.kind == "Detour" and rip_insns:
                    detail = "; ".join(f"{ins.addr:#x}: {r}" for ins, r in rip_insns)
                    failures.append(
                        f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                        f"plain trampoline has un-relocated RIP/relative insn: {detail}"
                    )
                elif c.kind == "DetourRelocated":
                    fixups = c.fixups or []
                    covered_ends = {c.va + end_off for _, end_off in fixups}
                    for disp_off, end_off in fixups:
                        if disp_off + 4 > c.length or end_off > c.length:
                            failures.append(
                                f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                                f"fixup ({disp_off}, {end_off}) exceeds stolen_len {c.length}"
                            )
                        elif (c.va + end_off) not in ends:
                            failures.append(
                                f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                                f"fixup end {(c.va + end_off):#x} is not an instruction end"
                            )
                    for ins, reason in rip_insns:
                        if ins.end not in covered_ends:
                            failures.append(
                                f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: "
                                f"missing RipRelFixup for {ins.addr:#x}..{ins.end:#x} ({reason})"
                            )

    failures.extend(check_branches_into_patches(img, checks, disasm_map))

    edu_ok, edu_msg = verify_relocate_edu_db(img)
    if not edu_ok:
        failures.append(f"hooks_limits.cpp [RelocateEduDb]: {edu_msg}")

    # Check that no two patch sites modify/overwrite overlapping byte ranges.
    ranges: List[Tuple[int, int, CheckItem]] = []
    for c in checks:
        span = c.length if c.length > 0 else len(c.expected_bytes or b"")
        if span <= 0:
            failures.append(f"{c.file}:{c.line} [{c.kind} {c.label}] @ {c.va:#x}: zero byte span")
            continue
        ranges.append((c.va, c.va + span, c))
    ranges.sort(key=lambda r: (r[0], r[1]))
    for i in range(len(ranges)):
        s1, e1, c1 = ranges[i]
        for j in range(i + 1, len(ranges)):
            s2, e2, c2 = ranges[j]
            if s2 >= e1:
                break
            failures.append(
                f"OVERLAP [{s1:#x}..{e1:#x}) {c1.file}:{c1.line} [{c1.kind} {c1.label}] "
                f"<-> [{s2:#x}..{e2:#x}) {c2.file}:{c2.line} [{c2.kind} {c2.label}]"
            )

    summary = ", ".join(f"{k}={v}" for k, v in sorted(counts.items()))
    print(f"Verified {len(checks)} patch sites + {edu_msg} ({summary})")
    if failures:
        print(f"FAILED with {len(failures)} error(s):", file=sys.stderr)
        for f in failures[:50]:
            print(f"  {f}", file=sys.stderr)
        return 1

    print("verify_hooks_against_binary: 0 mismatches, 0 boundary/RIP errors, 0 overlaps, 0 branches into patches")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
