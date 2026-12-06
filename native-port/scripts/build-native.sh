#!/usr/bin/env bash
set -euo pipefail
export PATH="/opt/homebrew/bin:$PATH"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PORT_ROOT="$REPO_ROOT/native-port"
X86RECOMP_ROOT="${X86RECOMP_ROOT:-$PORT_ROOT/out/deps/x86recomp}"
export X86RECOMP_ROOT
CMAKE_BIN="${CMAKE_BIN:-/opt/homebrew/bin/cmake}"
NINJA_BIN="${NINJA_BIN:-/opt/homebrew/bin/ninja}"
GAME_DIR="${MEDIEVAL2_DIR:-"$REPO_ROOT/../Medieval II Total War"}"
X86RECOMP_PIN="94d677cb5347886ca95f2a0b63f505468d90b2ab"

if [[ ! -d "$X86RECOMP_ROOT/.git" ]]; then
  mkdir -p "$(dirname "$X86RECOMP_ROOT")"
  git clone --filter=blob:none --no-checkout \
    https://github.com/Awis13/x86recomp.git "$X86RECOMP_ROOT"
  git -C "$X86RECOMP_ROOT" checkout "$X86RECOMP_PIN"
fi

# Local fixes to the pinned upstream, kept as patches in native-port/patches.
# If every patch is already applied, nothing changes. Otherwise (a new patch,
# or an updated one from `git pull`) the managed checkout is reset to the pin
# and all patches are applied in order, so an older version of a patch never
# blocks the newer one.
patches_current=1
for patch in "$PORT_ROOT"/patches/x86recomp-*.patch; do
  [[ -e "$patch" ]] || continue
  if ! git -C "$X86RECOMP_ROOT" apply --reverse --check "$patch" 2>/dev/null; then
    patches_current=0
  fi
done
if [[ "$patches_current" == "0" ]]; then
  git -C "$X86RECOMP_ROOT" checkout -q "$X86RECOMP_PIN" -- .
  # Files the patches add are untracked at the pin: remove them so the
  # patches apply again.
  for patch in "$PORT_ROOT"/patches/x86recomp-*.patch; do
    [[ -e "$patch" ]] || continue
    awk '/^--- \/dev\/null/ { getline; sub(/^\+\+\+ b\//, ""); print }' "$patch" |
      while IFS= read -r added; do rm -f "$X86RECOMP_ROOT/$added"; done
  done
  for patch in "$PORT_ROOT"/patches/x86recomp-*.patch; do
    [[ -e "$patch" ]] || continue
    git -C "$X86RECOMP_ROOT" apply "$patch"
    echo "Applied upstream patch: ${patch##*/}"
  done
fi

# Root discovery reads the previous lift's C++, so newly lifted code can expose
# further literal callbacks. Re-lift until the discovered root set is stable
# (a fixpoint), then compile once. MFMTW_LIFT_PASSES caps the passes.
for ((pass = 1; pass <= ${MFMTW_LIFT_PASSES:-6}; pass++)); do
  LIFT_ONLY=011D418C \
  LIFT_MODULES="msvcp71.dll msvcr71.dll granny2.dll" \
    "$PORT_ROOT/scripts/lift-medieval2.sh" --out "$PORT_ROOT/out/entrypoint"
  used_roots="$PORT_ROOT/out/discovered-loop-callback-roots.tsv"
  next_roots="$(python3 -I "$PORT_ROOT/scripts/discover-loop-callback-roots.py" \
    "$GAME_DIR/medieval2.exe" "$PORT_ROOT/out/entrypoint" \
    "$GAME_DIR/msvcp71.dll" "$GAME_DIR/msvcr71.dll" "$GAME_DIR/granny2.dll" 2>/dev/null)"
  if [[ "$next_roots" == "$(cat "$used_roots")" ]]; then
    echo "Lift fixpoint reached after pass $pass"
    break
  fi
  echo "Lift pass $pass exposed new callback roots; lifting again"
done

"$CMAKE_BIN" -S "$PORT_ROOT" -B "$PORT_ROOT/out/build/port" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DFETCHCONTENT_SOURCE_DIR_X86RECOMP="$X86RECOMP_ROOT" \
  -DMFMTW_LIFTED_DIR="$PORT_ROOT/out/entrypoint" \
  -DCMAKE_BUILD_TYPE=Release
"$CMAKE_BIN" --build "$PORT_ROOT/out/build/port" --target mod_for_mac_tw --parallel

echo "Native executable: $PORT_ROOT/out/build/port/mod_for_mac_tw"
echo "Game install: $GAME_DIR"
