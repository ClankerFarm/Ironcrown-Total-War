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
printf '%s\n' 'replace 00599530' 'replace 00467C10' 'replace 00C357C0' \
  'replace 004679C0' 'replace 004CB6F0' 'replace 004CB730' 'replace 0098DBA0' 'replace 0098C800' >> "$OUT/lifter.manifest"
printf '%s\n' 'replace 00614840' 'replace 00718380' 'replace 00717E00' \
  'replace 00717F70' 'replace 004BFF50' 'replace 004CCA50' 'replace 00595490' \
  'replace 00C3AC70' 'replace 00C3D290' 'replace 00C1DD20' 'replace 00C3A850' \
  'replace 00B6BA50' 'replace 00B77D70' 'replace 00B77A40' \
  'replace 0097E890' 'replace 0097FA90' 'replace 0098E0B0' \
  'replace 008EFD50' 'replace 00ABF760' 'replace 00D42360' >> "$OUT/lifter.manifest"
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
    # MSVCR71 and Granny2 index `jmp [reg*4+table]` jump tables the lifter
    # cannot bound; root those targets as well.
    if [[ "$module" == "msvcr71.dll" || "$module" == "granny2.dll" ]]; then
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
  ONLY_ROOTS="$(printf '%s' "$ONLY_ROOTS" | awk -v RS=',' '!seen[$0]++ { printf "%s%s", sep, $0; sep="," }')"
  LIFT_ARGS+=(--only "$ONLY_ROOTS")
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
