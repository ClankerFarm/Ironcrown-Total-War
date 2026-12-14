#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
GAME_DIR="${MEDIEVAL2_DIR:-"$REPO_ROOT/../Medieval II Total War"}"
GAME_EXE="$GAME_DIR/medieval2.exe"
SDK_DIR="${IRONCROWN_SDK_DIR:-}"
if [[ -n "$SDK_DIR" && -x "$SDK_DIR/bin/recomp_lift" ]]; then
  PE_SYMBOLS_PY="$SDK_DIR/tools/pe_symbols.py"
  RECOMP_LIFT_BIN="$SDK_DIR/bin/recomp_lift"
  [[ -f "$PE_SYMBOLS_PY" ]] || { echo "Missing SDK pe_symbols.py: $PE_SYMBOLS_PY" >&2; exit 2; }
else
  X86RECOMP_ROOT="${X86RECOMP_ROOT:?Set X86RECOMP_ROOT to x86recomp commit 94d677cb5347886ca95f2a0b63f505468d90b2ab}"
  PE_SYMBOLS_PY="$X86RECOMP_ROOT/tools/pe_symbols.py"
  RECOMP_LIFT_BIN=""
fi
OUT="${MFMTW_LIFT_OUT:-"$REPO_ROOT/native-port/out"}"
CMAKE_BIN="${CMAKE_BIN:-cmake}"
NINJA_BIN="${NINJA_BIN:-ninja}"
PIN="94d677cb5347886ca95f2a0b63f505468d90b2ab"
EXPECTED_SHA256="ac75b431803ccfb1a63a9936603e5503b61f1fd7b4bc7dc1bf2991c73fd6c3ab"

[[ -f "$GAME_EXE" ]] || { echo "Missing game executable: $GAME_EXE" >&2; exit 2; }
ACTUAL_SHA256="$(shasum -a 256 "$GAME_EXE" | awk '{print $1}')"
[[ "$ACTUAL_SHA256" == "$EXPECTED_SHA256" ]] || {
  echo "Unexpected medieval2.exe SHA-256: $ACTUAL_SHA256" >&2
  exit 2
}
if [[ -z "$RECOMP_LIFT_BIN" ]]; then
  ACTUAL_PIN="$(git -C "$X86RECOMP_ROOT" rev-parse HEAD)"
  [[ "$ACTUAL_PIN" == "$PIN" ]] || {
    echo "x86recomp must be pinned at $PIN (got $ACTUAL_PIN)" >&2
    exit 2
  }
fi

SYMBOLS="$OUT/symbols"
GENERATED="$OUT/generated"
ONLY_ROOTS="${LIFT_ONLY:-}"
mkdir -p "$SYMBOLS" "$GENERATED"

append_configured_roots() {
  local image_path="$1"
  local image_name="${image_path##*/}"
  local root_module root_va root_end callback_va
  while IFS=$'\t' read -r root_module root_va root_end; do
    [[ -z "$root_module" || "$root_module" == \#* ]] && continue
    [[ "$root_module" == "$image_name" ]] || continue
    if [[ -z "$root_end" ]]; then
      ONLY_ROOTS+=",${root_va#0x}"
    else
      local callback_roots
      callback_roots="$(python3 -I "$REPO_ROOT/native-port/scripts/pe-callback-roots.py" \
        "$image_path" "$root_va" "$root_end")"
      while IFS= read -r callback_va; do
        if [[ -n "$callback_va" ]]; then
          ONLY_ROOTS+=",${callback_va#0x}"
        fi
      done <<< "$callback_roots"
    fi
  done < "$REPO_ROOT/native-port/lift-roots.tsv"
}

# Root every method of every structurally validated MSVC RTTI vtable in an
# image. Virtual calls dominated startup failures one slot at a time; this
# covers the whole class at once. Set MFMTW_RTTI_VTABLE_ROOTS=0 to disable.
append_rtti_vtable_roots() {
  [[ "${MFMTW_RTTI_VTABLE_ROOTS:-1}" == "1" ]] || return 0
  local vtable_va
  while IFS= read -r vtable_va; do
    [[ -n "$vtable_va" ]] && ONLY_ROOTS+=",$vtable_va"
  done < <(python3 -I "$REPO_ROOT/native-port/scripts/rtti-vtable-roots.py" "$1" --stats)
  # MSVC C++ EH: __ehhandler stubs, unwind funclets and catch handlers,
  # which exception dispatch (lifted MSVCR71 __CxxFrameHandler) calls
  # indirectly. Guest access violations are dispatched through them too.
  while IFS= read -r vtable_va; do
    [[ -n "$vtable_va" ]] && ONLY_ROOTS+=",$vtable_va"
  done < <(python3 -I "$REPO_ROOT/native-port/scripts/eh-funcinfo-roots.py" "$1" --stats)
  # MSVCR71 x87 _CI* dispatch tables (special-case handlers).
  while IFS= read -r vtable_va; do
    [[ -n "$vtable_va" ]] && ONLY_ROOTS+=",$vtable_va"
  done < <(python3 -I "$REPO_ROOT/native-port/scripts/crt-trandisp-roots.py" "$1" --stats)
}

python3 -I "$PE_SYMBOLS_PY" "$GAME_EXE" --out "$SYMBOLS"
[[ -f "$SYMBOLS/functions.tsv" ]] || printf 'entry\tmin\tmax\tchunks\tthunk\tnoreturn\tcallconv\tname\n' > "$SYMBOLS/functions.tsv"
[[ -f "$SYMBOLS/jumptables.tsv" ]] || printf 'va\ttargets\n' > "$SYMBOLS/jumptables.tsv"
printf '%s\n' 'replace 00D279B0' 'replace 008969B0' 'replace 00B56E70' 'replace 00C3CE50' 'replace 00C35210' 'replace 005E46C0' > "$OUT/lifter.manifest"
printf '%s\n' 'replace 00599530' 'replace 00C357C0' \
  'replace 004679C0' 'replace 004CB6F0' 'replace 004CB730' 'replace 0098DBA0' 'replace 0098C800' >> "$OUT/lifter.manifest"
printf '%s\n' 'replace 00614840' 'replace 00718380' 'replace 00717E00' \
  'replace 00717F70' 'replace 004BFF50' 'replace 00595490' \
  'replace 00C3AC70' 'replace 00C3D290' 'replace 00C1DD20' 'replace 00C3A850' \
  'replace 00B6BA50' 'replace 00B77D70' 'replace 00B77A40' \
  'replace 0097E890' 'replace 0097FA90' 'replace 0098E0B0' \
  'replace 008EFD50' 'replace 00ABF760' 'replace 00D42360' \
  'replace 00D491B0' 'replace 00D4A700' 'replace 005664A0' \
  'replace 008E2ED0' 'replace 008BC120' 'replace 008D2CB0' \
  'replace 008D04F0' 'replace 008CFC40' 'replace 00D60B80' \
  'replace 00D60BF0' 'replace 00D48090' 'replace 008EEED0' \
  'replace 008EEF20' 'replace 00408130' 'replace 008EC9E0' \
  'replace 008F32E0' 'replace 008ECEA0' 'replace 008ECF80' \
  'replace 008ED0D0' 'replace 008ED140' 'replace 008EEF80' \
  'replace 008EF050' 'replace 008A4570' 'replace 008A45E0' 'replace 008AB900' \
  'replace 008A6630' 'replace 008ABDB0' 'replace 00D45D40' \
  'replace 008A54B0' 'replace 00609B50' 'replace 00609BE0' \
  'replace 00609C00' 'replace 008AAE00' \
  'replace 00D49160' 'replace 00D45D90' \
  'replace 00D562F0' 'replace 008E4410' 'replace 008E4430' \
  'replace 008E4370' 'replace 008E4450' \
  'replace 008C2EE0' 'replace 00D5F6A0' 'replace 008C30F0' \
  'replace 008DCB80' 'replace 00C98A70' \
  'replace 008DCA50' 'replace 008DCA90' 'replace 008DCAC0' \
  'replace 008DCE30' 'replace 008DD340' 'replace 008DD390' \
  'replace 00D493C0' \
  'replace 00B50FD0' 'replace 00B512C0' 'replace 00AAAFF0' 'replace 00B879F0' 'replace 006136E0' 'replace 009DF4F0' 'replace 00F07DA0' 'replace 009E1A50' 'replace 009DFC80' 'replace 009E0270' 'replace 009E1CF0' 'replace 008D21A0' 'replace 00F018B0' \
  'replace 008B5450' 'replace 00D49080' 'replace 008B3D60' 'replace 008B3EE0' \
  'replace 008B3F70' 'replace 008B5370' 'replace 008B4100' \
  'replace 008B4200' 'replace 008B6850' 'replace 008B4E90' 'replace 008B5140' \
  'replace 008B4AD0' 'replace 008D3C80' 'replace 00F0E520' \
  'replace 008EE870' 'replace 008ED190' 'replace 008ED1E0' 'replace 008EEC30' 'replace 00C57720' \
  'replace 00D480B0' \
  'replace 008DCF50' 'replace 008DD420' 'replace 00D48070' 'replace 00D480D0' 'replace 004301E0' \
  'replace 004758F0' 'replace 00478660' 'replace 004783A0' 'replace 00474450' \
  'replace 0046C510' 'replace 0046C530' \
  'replace 00504E20' 'replace 00504500' 'replace 00502220' 'replace 005022C0' \
  'replace 005DF210' 'replace 00609B30' 'replace 006112B0' 'replace 00611400' \
  'replace 00620EB0' 'replace 006D5C30' 'replace 0073CAF0' 'replace 0073CBB0' \
  'replace 00741AA0' 'replace 007422F0' \
  'replace 008FDDC0' 'replace 0098F2C0' 'replace 0098F2E0' 'replace 00BD8640' 'replace 00BE06E0' \
  'replace 00D94AC0' 'replace 00CA2720' 'replace 008D8FB0' \
  'replace 005D8DE0' 'replace 004C8A60' 'replace 00B65AF0' 'replace 008D36C0' 'replace 006319C0' 'replace 00AC3DE0' 'replace 004AF190' \
  'replace 006369C0' 'replace 00636A40' 'replace 00CA4510' 'replace 00C6C7F0' 'replace 00C6C860' 'replace 00AC1F50' 'replace 004A4600' 'replace 00CBD0C0' 'replace 00430300' 'replace 0047FB90' 'replace 009E37F0' 'replace 00518560' 'replace 0046A5F0' 'replace 00B668F0' 'replace 00B66690' 'replace 004D9210' 'replace 00F013A0' \
  'replace 005FCD60' 'replace 005FCD90' 'replace 005FCDD0' 'replace 005FCE00' 'replace 005FCE30' \
  'replace 0070EAA0' 'replace 00612960' 'replace 00612980' 'replace 00612A80' 'replace 00614940' \
  'replace 005097C0' 'replace 00508AA0' 'replace 00508B70' 'replace 00935C30' 'replace 004BFA00' 'replace 004BFA10' 'replace 00B4B5F0' 'replace 00B2F9B0' 'replace 00B29390' 'replace 0044F750' 'replace 00A05030' 'replace 00435460' 'replace 007468B0' 'replace 00746910' \
  'remap 016A7FD8 016A8798 28350000' \
  'remap 01B155D8 01B15DA8 28360000' \
  'remap 01B15380 01B155D8 28370000' \
  'remap 01B15128 01B15380 28374000' \
  'remap 018C2BAC 018C2F90 28000000' \
  'remap 018B4810 018B89B0 28300000' \
  'remap 02C6EAB0 02C6EB30 283F0000' \
  'struct_remap 02C2BF00 0002165C 0003BCB8 28310000' \
  'struct_remap 02C2BF00 0003BCB8 0003CE34 28331D00' \
  'struct_remap 02C2BF0C 0001A65C 0001B7D8 28331D00' \
  'remap 02C6EA80 02C6EAB0 28340000' \
  'struct_remap 28200F44 00000588 000005B8 28340000' \
  'remap 02C6EB30 02C6EBB0 283F0100' \
  'remap 02C6EBB0 02C6F180 283F0200' \
  'struct_remap 28200F00 00000228 000002A4 28200000' \
  'struct_remap 28200F00 000002A4 00000320 28200200' \
  'struct_remap 28200F00 00000854 00000858 28220000' \
  'struct_remap 28200F00 00001758 000017E0 28220F04' \
  'struct_remap 28200F10 000002DC 00000358 28210200' \
  'struct_remap 28200F20 00000090 0000010C 28210000' \
  'struct_remap 28200F30 0000C9FC 0000CA78 28214000' \
  'hook 0063403C 0063404A' 'hook 006340C7 006340CA' \
  'hook 008EC39F 008EC3A3' \
  'hook 008ECFF2 008ECFF7' 'hook 008ECFFE 008ED002' 'hook 008EEB10 008EEB14' \
  'hook 007C27B8 007C27BB' 'hook 00414A54 00414A59' \
  'hook 0063991C 00639997' 'hook 0063A0D6 0063A0DE' 'hook 0063A163 0063A168' \
  'hook 0063355D 00633562' 'hook 006335A2 006335A5' 'hook 006358D9 006358DC' \
  'hook 006339D2 00633A38' 'hook 004CD746 004CD749' \
  'hook 00BDEB57 00BDEB5E' 'hook 00BE0506 00BE050C' \
  'hook 00BD82BC 00BD82C2' 'hook 00BD8480 00BD8486' \
  'hook 00BD8548 00BD854E' 'hook 00BD85AA 00BD85B0' \
  'hook 0083EECF 0083EF12' 'hook 008A8D28 008A8D32' \
  'hook 00986F7B 00986FAF' 'hook 00982408 00982549' \
  'hook 00B56610 00B56615' 'hook 00B57630 00B57635' 'hook 005F4C5F 005F4C62' \
  'hook 0094E253 0094E294' 'hook 0094C5EC 0094C5F6' 'hook 0094C798 0094C7A2' \
  'hook 0094C947 0094C951' 'hook 00502198 005021BC' \
  'hook 006328DA 006328E1' 'hook 0063294B 00632952' 'hook 00637F17 00637F1E' \
  'hook 00638416 0063841D' 'hook 006390D6 006390DD' 'hook 00631A66 00631A6B' \
  'hook 00631AA0 00631AA3' 'hook 00631FBB 00631FBF' 'hook 00633355 0063335D' \
  'hook 006349EA 006349F5' 'hook 00636E40 00636E4B' 'hook 00636EAE 00636EB2' \
  'hook 00638C0D 00638C18' 'hook 00475C95 00475CB1' 'hook 00616174 00616177' \
  'hook 00413ED5 00413ED8' 'hook 00E36199 00E361BA' \
  'hook 00D94B13 00D94B16' 'hook 00D93A74 00D93A77' 'hook 00CA40B6 00CA40CD' \
  'hook 00C8EED3 00C8EED8' 'hook 00C8EF1A 00C8EF1F' \
  'hook 008A6D1D 008A6D20' 'hook 008A74BC 008A74C1' \
  'hook 005FC90D 005FC914' 'hook 005FC93D 005FC944' 'hook 005FC96D 005FC974' \
  'hook 005FCA2D 005FCA34' 'hook 005FCB93 005FCB9A' 'hook 005FCBD3 005FCBDA' 'hook 005FCC13 005FCC1A' \
  'hook 005FC994 005FC998' 'hook 005FC9A4 005FC9AB' 'hook 005FC9B4 005FC9BB' \
  'hook 005FCA54 005FCA58' 'hook 005FCA64 005FCA6B' 'hook 008DA354 008DA355' \
  'hook 004AF2CB 004AF2D0' 'hook 004B0086 004B008B' 'hook 004AE690 004AE695' 'hook 004AEE42 004AEE48' \
  'hook 00A84C16 00A84C1C' 'hook 00A84A89 00A84A8F' 'hook 00A84E25 00A84E2B' 'hook 00A85325 00A8532B' \
  'hook 00CBCFF4 00CBCFF7' 'hook 00CB4BA6 00CB4BA9' 'hook 00CB3AD7 00CB3ADA' 'hook 00CB55F6 00CB55F9' \
  'hook 00C7EB91 00C7EB94' 'hook 006311C3 006311C6' 'hook 00636759 0063675C' \
  'hook 006367F4 006367F7' 'hook 006368FE 00636901' 'hook 006386B5 006386B8' 'hook 00638711 00638714' \
  'hook 006367AC 006367B8' 'hook 006368AD 006368B9' 'hook 0063667F 0063668D' 'hook 00636699 006366BD' \
  'hook 00CA4568 00CA456A' 'hook 00CA3643 00CA3648' 'hook 00CCDEFD 00CCDF03' \
  'hook 004A4371 004A437D' 'hook 004A438B 004A4392' 'hook 004A43A1 004A43AC' 'hook 0049FAC9 0049FAD0' \
  'hook 008B41A5 008B41AC' 'hook 008B430B 008B4312' 'hook 008B4316 008B431D' 'hook 00B9068D 00B90695' 'hook 00CEE8CE 00CEE8D5' \
  'hook 0047D9E0 0047D9EA' 'hook 0046AB86 0046AB8E' 'hook 00550819 0055081B' 'hook 0047B00C 0047B014' \
  'hook 004D97A1 004D97A6' 'hook 004D933F 004D9354' 'hook 004D93A0 004D93A5' 'hook 004D93B1 004D93B6' \
  'hook 00C37B25 00C37B38' 'hook 00C380A5 00C380B8' 'hook 00C3815B 00C3816E' 'hook 00C3BA96 00C3BAA9' 'hook 00C3BC10 00C3BC23' 'hook 00B7E238 00B7E24A' >> "$OUT/lifter.manifest"
# Faction name lookups (00D60B80) return 0x1F both for "not found" and for
# faction 31. Every `cmp reg, 0x1F` straight after a lookup (98 sites, all
# followed by je/jne) tells the two apart from the lookup's found flag.
printf '%s\n' \
  'hook 00463BF7 00463BFA' \
  'hook 0046647D 00466480' \
  'hook 00469D40 00469D43' \
  'hook 0046A195 0046A198' \
  'hook 0046A29B 0046A29E' \
  'hook 0046A396 0046A399' \
  'hook 0046A4F7 0046A4FA' \
  'hook 0046EFA8 0046EFAB' \
  'hook 0046F119 0046F11C' \
  'hook 0047118F 00471192' \
  'hook 004712A6 004712A9' \
  'hook 0047153C 0047153F' \
  'hook 00471715 00471718' \
  'hook 00471746 00471749' \
  'hook 0047D9CA 0047D9CD' \
  'hook 0047DD7D 0047DD80' \
  'hook 0047F7F0 0047F7F3' \
  'hook 00488D92 00488D95' \
  'hook 00567A72 00567A75' \
  'hook 0056A3BB 0056A3BE' \
  'hook 0056E5D6 0056E5D9' \
  'hook 00577036 00577039' \
  'hook 005770EB 005770EE' \
  'hook 00579DEB 00579DEE' \
  'hook 0083CB40 0083CB43' \
  'hook 0083E2F0 0083E2F3' \
  'hook 0085B800 0085B803' \
  'hook 0085B960 0085B963' \
  'hook 0085C1FE 0085C201' \
  'hook 0085C3E8 0085C3EB' \
  'hook 0085C65E 0085C661' \
  'hook 0085F291 0085F294' \
  'hook 0085F661 0085F664' \
  'hook 00866E50 00866E53' \
  'hook 00866FB0 00866FB3' \
  'hook 00867BE1 00867BE4' \
  'hook 00867FD0 00867FD3' \
  'hook 00868311 00868314' \
  'hook 00868541 00868544' \
  'hook 00868BB4 00868BB7' \
  'hook 00869400 00869403' \
  'hook 00869930 00869933' \
  'hook 00869AD0 00869AD3' \
  'hook 00869D30 00869D33' \
  'hook 0086A050 0086A053' \
  'hook 0086A3E1 0086A3E4' \
  'hook 0086C840 0086C843' \
  'hook 0086CB00 0086CB03' \
  'hook 0086D030 0086D033' \
  'hook 008744D0 008744D3' \
  'hook 0087975D 00879760' \
  'hook 0087FB50 0087FB53' \
  'hook 008933D0 008933D3' \
  'hook 0089C88A 0089C88D' \
  'hook 008A4288 008A428B' \
  'hook 008A55AD 008A55B0' \
  'hook 008A87A5 008A87A8' \
  'hook 008B57A2 008B57A5' \
  'hook 008BB435 008BB438' \
  'hook 00A04166 00A04169' \
  'hook 00A4D948 00A4D94B' \
  'hook 00A51BB8 00A51BBB' \
  'hook 00A84254 00A84257' \
  'hook 00A85D7B 00A85D7E' \
  'hook 00A89428 00A8942B' \
  'hook 00CDEE5B 00CDEE5E' \
  'hook 00CE4183 00CE4186' \
  'hook 00CE4286 00CE4289' \
  'hook 00CF2CA8 00CF2CAB' \
  'hook 00CF2EFB 00CF2EFE' \
  'hook 00CF61BA 00CF61BD' \
  'hook 00D00D5B 00D00D5E' \
  'hook 00D05A59 00D05A5C' \
  'hook 00D05AA2 00D05AA5' \
  'hook 00D05C4A 00D05C4D' \
  'hook 00D05C90 00D05C93' \
  'hook 00D05CF0 00D05CF3' \
  'hook 00D2710D 00D27110' \
  'hook 00D29C16 00D29C19' \
  'hook 00D2AAA7 00D2AAAA' \
  'hook 00D2AADF 00D2AAE2' \
  'hook 00D2B974 00D2B977' \
  'hook 00D2BD3A 00D2BD3D' \
  'hook 00D2C8AD 00D2C8B0' \
  'hook 00D2C99A 00D2C99D' \
  'hook 00D2C9D5 00D2C9D8' \
  'hook 00D2CA58 00D2CA5B' \
  'hook 00D2CD40 00D2CD43' \
  'hook 00D2D5AC 00D2D5AF' \
  'hook 00D2DD9A 00D2DD9D' \
  'hook 00D2DDD2 00D2DDD5' \
  'hook 00D2DE23 00D2DE26' \
  'hook 00D2E644 00D2E647' \
  'hook 00D2ED16 00D2ED19' \
  'hook 00D2EE1B 00D2EE1E' \
  'hook 00D2F087 00D2F08A' \
  'hook 00D2F207 00D2F20A' \
  'hook 00D619E6 00D619E9' >> "$OUT/lifter.manifest"
# Unit ownership tests `test 1 << fid, [edu + 0x380]` wrap at 32 factions;
# factions 32..63 are tested against the 64-bit ownership table instead.
printf '%s\n' \
  'hook 004F4B3D 004F4B43' 'hook 005BCB50 005BCB56' 'hook 005CA5F5 005CA5FB' 'hook 005E625B 005E6261' \
  'hook 008A9FD1 008A9FD7' 'hook 008E2699 008E269F' 'hook 008ED1FA 008ED1FE' 'hook 008ED210 008ED216' \
  'hook 008F2D89 008F2D8F' 'hook 00469D45 00469D52' >> "$OUT/lifter.manifest"
# Campaign path-finder: whole-map searches that cannot succeed fail fast
# (road links built per settlement while a campaign loads).
printf '%s\n' 'replace 004D8390' 'replace 004AEB30' >> "$OUT/lifter.manifest"
# Campaign data mistakes: unknown unit / mercenary region / missing core
# building no longer abandon the campaign; end-of-round AI null guard.
printf '%s\n' 'hook 00C45B62 00C45B6A' 'hook 00C45E8B 00C45E93' 'hook 00C4618B 00C46193' 'hook 00C46499 00C464A1' 'hook 00C472FD 00C47305' 'hook 00C4742D 00C47435' 'hook 00C4757D 00C47585' 'hook 00C476AD 00C476B5' 'hook 00C477DD 00C477E5' 'hook 00C4790D 00C47915' 'hook 00C47A94 00C47A9C' 'hook 00C47CC0 00C47CC8' 'hook 00C4DC40 00C4DC48' 'hook 00C4DEEC 00C4DEF4' 'hook 00C4E1AA 00C4E1B2' 'hook 00C4E43A 00C4E442' 'hook 00C4E601 00C4E608' 'hook 00C4E74A 00C4E752' 'hook 00C4E8D1 00C4E8D9' 'hook 00C4EA98 00C4EAA0' 'hook 00C4ED38 00C4ED3F' 'hook 00C4EF65 00C4EF6C' 'hook 00C4F402 00C4F40A' 'hook 00C4F582 00C4F58A' 'hook 00C4F786 00C4F78E' 'hook 00C4FA09 00C4FA11' 'hook 00C4FC20 00C4FC28' 'hook 00C4FEC0 00C4FEC8' 'hook 00C505B7 00C505BF' 'hook 00C53914 00C5391C' 'hook 00C5459F 00C545A6' 'hook 00C57929 00C57930' >> "$OUT/lifter.manifest"
printf '%s\n' 'hook 005D5F14 005D5F16' 'hook 00565391 00565396' 'replace 00564980' 'replace 008EEA40' 'hook 0060D975 0060D97B' 'hook 008BBC24 008BBC28' 'hook 004D29F2 004D29FC' >> "$OUT/lifter.manifest"
# Battle alliance 64-bit faction masks (campaign, historical, and null guard).
printf '%s\n' \
  'hook 0061CA03 0061CA05' 'hook 0061CA83 0061CA85' \
  'hook 0061DA5D 0061DA5F' 'hook 0061DA91 0061DA93' \
  'hook 0061E4EF 0061E4F1' 'hook 0061E55F 0061E561' \
  'hook 00471727 00471729' 'hook 00612EA6 00612EAC' >> "$OUT/lifter.manifest"
# Siege engine culture limit (>7 cultures) & EngineManager::CreateEngine null guard.
printf '%s\n' \
  'replace 008C5740' 'replace 0064BCA0' \
  'hook 008C4DBB 008C4DC2' 'hook 008C4DD4 008C4DD7' >> "$OUT/lifter.manifest"
if [[ -n "$ONLY_ROOTS" ]]; then
  append_configured_roots "$GAME_EXE"
  append_rtti_vtable_roots "$GAME_EXE"
  # Non-RTTI vtables and static function-pointer tables (runs of >= 2 strict
  # function starts); EXE only, as it needs padded function starts.
  if [[ "${MFMTW_RTTI_VTABLE_ROOTS:-1}" == "1" ]]; then
    while IFS= read -r table_va; do
      [[ -n "$table_va" ]] && ONLY_ROOTS+=",$table_va"
    done < <(python3 -I "$REPO_ROOT/native-port/scripts/pointer-run-roots.py" "$GAME_EXE" --stats)
  fi
  if [[ "${MFMTW_EXE_PROLOG_ROOTS:-1}" == "1" ]]; then
    while IFS= read -r prolog_va; do
      [[ -n "$prolog_va" ]] && ONLY_ROOTS+=",$prolog_va"
    done < <(python3 -I "$REPO_ROOT/native-port/scripts/exe-prolog-roots.py" "$GAME_EXE" --stats)
  fi
fi

MODULE_ARGS=()
for module in ${LIFT_MODULES:-}; do
  module_path="$GAME_DIR/$module"
  [[ -f "$module_path" ]] || { echo "Missing lifted module: $module_path" >&2; exit 2; }
  module_symbols="$SYMBOLS/$module"
  mkdir -p "$module_symbols"
  python3 -I "$PE_SYMBOLS_PY" "$module_path" --out "$module_symbols"
  [[ -f "$module_symbols/functions.tsv" ]] || printf 'entry\tmin\tmax\tchunks\tthunk\tnoreturn\tcallconv\tname\n' > "$module_symbols/functions.tsv"
  [[ -f "$module_symbols/jumptables.tsv" ]] || printf 'va\ttargets\n' > "$module_symbols/jumptables.tsv"
  MODULE_ARGS+=(--module "$module_path" --symbols "$module_symbols" --manifest "$OUT/$module.manifest")
  : > "$OUT/$module.manifest"
  if [[ "$module" == "msvcr71.dll" ]]; then
    # These branches transfer control to an owning guest frame. Unwind
    # the corresponding host frames before running the continuation.
    # _except_handler3 enters an __except block at 7C3424B4; the C++ CRT
    # restores the catcher's ESP and EBP before jumping at 7C359B1C.
    printf '%s\n' 'resume 7C3424B4' 'resume 7C359B1C' > "$OUT/$module.manifest"
  fi
  if [[ -n "$ONLY_ROOTS" ]]; then
    module_entry="$(awk '$1 == "image_base" { for (i = 1; i <= NF; i++) if ($i == "entry") { print $(i + 1); exit } }' "$module_symbols/pe_info.txt")"
    [[ -n "$module_entry" ]] || { echo "Missing DLL entry point in $module_symbols/pe_info.txt" >&2; exit 2; }
    ONLY_ROOTS+=",${module_entry#0x}"
    append_configured_roots "$module_path"
    append_rtti_vtable_roots "$module_path"
    # Relocated function-start pointers in DLL .data/.rdata tables.
    while IFS= read -r reloc_va; do
      [[ -n "$reloc_va" ]] && ONLY_ROOTS+=",$reloc_va"
    done < <(python3 -I "$REPO_ROOT/native-port/scripts/dll-reloc-code-roots.py" "$module_path" --stats)
    # MSVCR71, MSVCP71, and Granny2 index `jmp [reg*4+table]` jump tables the
    # lifter cannot bound; root those targets as well.
    if [[ "$module" == "msvcr71.dll" || "$module" == "msvcp71.dll" || "$module" == "granny2.dll" ]]; then
      while IFS= read -r table_va; do
        [[ -n "$table_va" ]] && ONLY_ROOTS+=",$table_va"
      done < <(python3 -I "$REPO_ROOT/native-port/scripts/dll-jumptable-roots.py" "$module_path" --stats)
    fi
    while IFS=$'\t' read -r va kind _; do
      [[ "$kind" == "func" ]] && ONLY_ROOTS+=",$va"
    done < <(tail -n +2 "$module_symbols/exports.tsv")
  fi
done
LIFT_OUT="$GENERATED"
for ((i = 1; i <= $#; i++)); do
  arg="${!i}"
  if [[ "$arg" == "--out" ]]; then
    ((i += 1))
    LIFT_OUT="${!i}"
  elif [[ "$arg" == --out=* ]]; then
    LIFT_OUT="${arg#--out=}"
  fi
done

# Carry forward literal callbacks discovered in the previous lifted call graph.
# The scanner accepts only file-backed executable targets from this hash-pinned
# game EXE and skips callsites whose callback arguments are dynamic.
DISCOVERED_CALLBACK_ROOTS="$OUT/discovered-loop-callback-roots.tsv"
DISCOVERY_MODULES=()
for module in ${LIFT_MODULES:-}; do DISCOVERY_MODULES+=("$GAME_DIR/$module"); done
python3 -I "$REPO_ROOT/native-port/scripts/discover-loop-callback-roots.py" \
  "$GAME_EXE" "$LIFT_OUT" "${DISCOVERY_MODULES[@]}" > "$DISCOVERED_CALLBACK_ROOTS"
while IFS= read -r callback_va; do
  [[ -n "$callback_va" ]] && ONLY_ROOTS+=",$callback_va"
done < "$DISCOVERED_CALLBACK_ROOTS"

LIFT_ARGS=()
if [[ -n "$ONLY_ROOTS" ]]; then
  ONLY_ROOTS_FILE="$OUT/only-roots.txt"
  printf '%s' "$ONLY_ROOTS" | awk -v RS=',' 'NF && !seen[$0]++ { print $0 }' > "$ONLY_ROOTS_FILE"
  LIFT_ARGS+=(--only-file "$ONLY_ROOTS_FILE")
fi

if [[ -z "$RECOMP_LIFT_BIN" ]]; then
  "$CMAKE_BIN" -S "$REPO_ROOT/native-port/lifter" -B "$OUT/build" -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
    -DX86RECOMP_ROOT="$X86RECOMP_ROOT" -DCMAKE_BUILD_TYPE=Release
  "$CMAKE_BIN" --build "$OUT/build" --target recomp_lift --parallel
  RECOMP_LIFT_BIN="$OUT/build/x86recomp-lifter/recomp_lift"
fi
"$RECOMP_LIFT_BIN" --exe "$GAME_EXE" \
  --symbols "$SYMBOLS" --manifest "$OUT/lifter.manifest" --out "$GENERATED" \
  "${MODULE_ARGS[@]}" "${LIFT_ARGS[@]}" "$@"

echo "Lift complete: $LIFT_OUT"
