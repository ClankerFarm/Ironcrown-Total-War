#!/usr/bin/env bash
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

GAME_DIR=""
MOD_DIR=""
MOD_CFG=""
ENGINE_DIR="$HOME/Library/Application Support/ironcrown-tw/engine"
CACHE_DIR=""
SDK_DIR=""
VERSION="${IRONCROWN_VERSION:-}"
NO_SDK=0
INCREMENTAL=1

while [[ $# -gt 0 ]]; do
  case "$1" in
    --game-dir) GAME_DIR="$2"; shift 2 ;;
    --mod-dir) MOD_DIR="$2"; shift 2 ;;
    --mod-cfg) MOD_CFG="$2"; shift 2 ;;
    --engine-dir) ENGINE_DIR="$2"; shift 2 ;;
    --source-root) SOURCE_ROOT="$2"; shift 2 ;;
    --cache-dir) CACHE_DIR="$2"; shift 2 ;;
    --sdk-dir) SDK_DIR="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    --no-sdk) NO_SDK=1; shift ;;
    --incremental) INCREMENTAL=1; shift ;;
    --clean) INCREMENTAL=0; shift ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

[[ -n "$GAME_DIR" ]] || { echo "Missing --game-dir" >&2; exit 2; }

GAME_DIR="$(cd "$GAME_DIR" && pwd)"
GAME_EXE="$GAME_DIR/medieval2.exe"
[[ -f "$GAME_EXE" ]] || { echo "Missing medieval2.exe in $GAME_DIR" >&2; exit 2; }

if [[ -n "$MOD_DIR" ]]; then
  MOD_DIR="$(cd "$MOD_DIR" && pwd)"
  if [[ -z "$MOD_CFG" ]]; then
    mod_base="$(basename "$MOD_DIR")"
    if [[ -f "$MOD_DIR/$mod_base.cfg" ]]; then
      MOD_CFG="$mod_base.cfg"
    else
      first_cfg="$(find "$MOD_DIR" -maxdepth 1 -name '*.cfg' | head -n 1 || true)"
      [[ -n "$first_cfg" ]] && MOD_CFG="$(basename "$first_cfg")"
    fi
  fi
fi

if [[ -z "$CACHE_DIR" ]]; then
  if [[ -d "$SOURCE_ROOT/.git" ]]; then
    CACHE_DIR="$SOURCE_ROOT/native-port/out"
  else
    CACHE_DIR="$HOME/Library/Application Support/ironcrown-tw/builder-cache"
  fi
fi
mkdir -p "$CACHE_DIR"
CACHE_DIR="$(cd "$CACHE_DIR" && pwd)"

PORT_ROOT="$SOURCE_ROOT/native-port"
if [[ -z "$VERSION" && -n "$SDK_DIR" && -f "$SDK_DIR/sdk-manifest.json" ]]; then
  VERSION="$(python3 - "$SDK_DIR/sdk-manifest.json" <<'PY'
import json, sys
with open(sys.argv[1], "r", encoding="utf-8") as f:
    print(json.load(f).get("version", ""))
PY
)"
fi
if [[ -z "$VERSION" && -f "$SOURCE_ROOT/../../Info.plist" ]]; then
  VERSION="$(python3 - "$SOURCE_ROOT/../../Info.plist" <<'PY'
import plistlib, sys
with open(sys.argv[1], "rb") as f:
    print(plistlib.load(f).get("CFBundleShortVersionString", ""))
PY
)"
fi
if [[ -z "$VERSION" && -f "$SOURCE_ROOT/app/AppModels.swift" ]]; then
  VERSION="$(sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' "$SOURCE_ROOT/app/AppModels.swift" | head -n 1)"
fi
[[ -n "$VERSION" ]] || { echo "Unable to determine Ironcrown version" >&2; exit 2; }
EXE_SHA256="$(shasum -a 256 "$GAME_EXE" | awk '{print $1}')"

if [[ -z "$SDK_DIR" && "$NO_SDK" -eq 0 ]]; then
  DEFAULT_SDK="$HOME/Library/Application Support/ironcrown-tw/sdk/v${VERSION}"
  if [[ -f "$DEFAULT_SDK/sdk-manifest.json" ]]; then
    SDK_DIR="$DEFAULT_SDK"
  fi
fi

if [[ -n "$SDK_DIR" ]]; then
  SDK_DIR="$(cd "$SDK_DIR" && pwd)"
  echo "[STAGE 1/4] Validating pre-built Ironcrown SDK ($VERSION)..."
  for req in \
    "$SDK_DIR/sdk-manifest.json" \
    "$SDK_DIR/bin/recomp_lift" \
    "$SDK_DIR/lib/libironcrown_port.a" \
    "$SDK_DIR/direct-dylibs.txt" \
    "$SDK_DIR/tools/pe_symbols.py" \
    "$SDK_DIR/src/lifted_table.cpp"; do
    [[ -e "$req" ]] || { echo "Incomplete SDK (missing $req)" >&2; exit 2; }
  done
  [[ -d "$SDK_DIR/Frameworks" ]] || { echo "Incomplete SDK (missing Frameworks/)" >&2; exit 2; }
  echo "Using pre-built SDK at $SDK_DIR"
else
  X86RECOMP_ROOT="$CACHE_DIR/deps/x86recomp"
  X86RECOMP_PIN="94d677cb5347886ca95f2a0b63f505468d90b2ab"
  CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake)}"
  NINJA_BIN="${NINJA_BIN:-$(command -v ninja)}"

  echo "[STAGE 1/4] Preparing runtime and patches ($VERSION)..."
  if [[ ! -d "$X86RECOMP_ROOT/.git" ]]; then
    mkdir -p "$(dirname "$X86RECOMP_ROOT")"
    git clone --filter=blob:none --no-checkout \
      https://github.com/Awis13/x86recomp.git "$X86RECOMP_ROOT"
    git -C "$X86RECOMP_ROOT" checkout "$X86RECOMP_PIN"
  fi

  PATCHES_FP_FILE="$CACHE_DIR/patches-fingerprint.txt"
  PATCHES_FP="$(cat <(printf '%s\n' "$X86RECOMP_PIN") <(shasum -a 256 "$PORT_ROOT"/patches/x86recomp-*.patch) | shasum -a 256 | awk '{print $1}')"
  if [[ "$INCREMENTAL" == "0" || ! -f "$PATCHES_FP_FILE" || "$(cat "$PATCHES_FP_FILE")" != "$PATCHES_FP" ]]; then
    git -C "$X86RECOMP_ROOT" checkout -q "$X86RECOMP_PIN" -- .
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
    printf '%s\n' "$PATCHES_FP" > "$PATCHES_FP_FILE"
  else
    echo "Upstream patches unchanged ($X86RECOMP_PIN); keeping patched checkout"
  fi
fi

echo "[STAGE 2/4] Lifting Medieval II binaries..."
LIFT_OUT="$CACHE_DIR/entrypoint"
FP_FILE="$CACHE_DIR/lift-fingerprint.txt"
LIFTER_PATCHES=()
while IFS= read -r p; do LIFTER_PATCHES+=("$p"); done \
  < <(grep -l '^diff --git a/tools/' "$PORT_ROOT"/patches/x86recomp-*.patch || true)
EXTRA_FP_FILES=()
if [[ -n "$SDK_DIR" ]]; then
  EXTRA_FP_FILES+=("$SDK_DIR/sdk-manifest.json")
fi
CURRENT_FP="$(cat <(shasum -a 256 "$GAME_EXE") \
  <(shasum -a 256 "$PORT_ROOT/lift-roots.tsv" "$PORT_ROOT/scripts/lift-medieval2.sh") \
  <(shasum -a 256 "$PORT_ROOT"/scripts/*.py ${LIFTER_PATCHES[@]+"${LIFTER_PATCHES[@]}"} ${EXTRA_FP_FILES[@]+"${EXTRA_FP_FILES[@]}"}) | shasum -a 256 | awk '{print $1}')"

need_lift=1
if [[ "$INCREMENTAL" == "1" && -f "$LIFT_OUT/table.cpp" && -f "$FP_FILE" ]]; then
  if [[ "$(cat "$FP_FILE")" == "$CURRENT_FP" ]]; then
    need_lift=0
    echo "Lift inputs unchanged; reusing cached lifted C++ at $LIFT_OUT"
  fi
fi

if [[ "$need_lift" == "1" ]]; then
  if [[ "$INCREMENTAL" == "0" ]]; then
    rm -rf "$LIFT_OUT" "$CACHE_DIR/symbols" "$CACHE_DIR/build/port" "$CACHE_DIR/obj"
  fi
  export MEDIEVAL2_DIR="$GAME_DIR"
  export MFMTW_LIFT_OUT="$CACHE_DIR"
  if [[ -n "$SDK_DIR" ]]; then
    export IRONCROWN_SDK_DIR="$SDK_DIR"
  else
    export X86RECOMP_ROOT
    export CMAKE_BIN NINJA_BIN
  fi
  for ((pass = 1; pass <= ${MFMTW_LIFT_PASSES:-6}; pass++)); do
    LIFT_ONLY=011D418C \
    LIFT_MODULES="msvcp71.dll msvcr71.dll granny2.dll" \
      "$PORT_ROOT/scripts/lift-medieval2.sh" --out "$LIFT_OUT"
    used_roots="$CACHE_DIR/discovered-loop-callback-roots.tsv"
    next_roots="$(python3 -I "$PORT_ROOT/scripts/discover-loop-callback-roots.py" \
      "$GAME_DIR/medieval2.exe" "$LIFT_OUT" \
      "$GAME_DIR/msvcp71.dll" "$GAME_DIR/msvcr71.dll" "$GAME_DIR/granny2.dll" 2>/dev/null)"
    if [[ "$next_roots" == "$(cat "$used_roots")" ]]; then
      echo "Lift fixpoint reached after pass $pass"
      break
    fi
    echo "Lift pass $pass exposed new callback roots; lifting again"
  done
  printf '%s\n' "$CURRENT_FP" > "$FP_FILE"
fi

echo "[STAGE 3/4] Compiling native arm64 engine..."
if [[ -n "$SDK_DIR" ]]; then
  BUILT_BIN="$CACHE_DIR/build/ironcrown_tw"
  CLEAN_ARGS=()
  [[ "$INCREMENTAL" == "0" ]] && CLEAN_ARGS=(--clean)
  python3 "$SOURCE_ROOT/scripts/compile-lifted.py" \
    --lifted-dir "$LIFT_OUT" \
    --sdk-dir "$SDK_DIR" \
    --obj-dir "$CACHE_DIR/obj" \
    --output "$BUILT_BIN" \
    ${CLEAN_ARGS[@]+"${CLEAN_ARGS[@]}"}
else
  BUILD_PORT="$CACHE_DIR/build/port"
  "$CMAKE_BIN" -S "$PORT_ROOT" -B "$BUILD_PORT" -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
    -DFETCHCONTENT_SOURCE_DIR_X86RECOMP="$X86RECOMP_ROOT" \
    -DMFMTW_LIFTED_DIR="$LIFT_OUT" \
    -DCMAKE_BUILD_TYPE=Release
  "$CMAKE_BIN" --build "$BUILD_PORT" --target ironcrown_tw --parallel
  BUILT_BIN="$BUILD_PORT/ironcrown_tw"
fi

echo "[STAGE 4/4] Bundling frameworks and finalizing engine..."
STAGING="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-engine.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
STAGE_ENGINE="$STAGING/engine"
mkdir -p "$STAGE_ENGINE/bin" "$STAGE_ENGINE/Frameworks"

cp "$BUILT_BIN" "$STAGE_ENGINE/bin/ironcrown_tw"
chmod 755 "$STAGE_ENGINE/bin/ironcrown_tw"

if [[ -n "$SDK_DIR" ]]; then
  cp -a "$SDK_DIR/Frameworks/"*.dylib "$STAGE_ENGINE/Frameworks/"
  codesign --force --sign - "$STAGE_ENGINE/bin/ironcrown_tw"
else
  python3 "$SOURCE_ROOT/scripts/bundle-dylibs.py" \
    --engine-dir "$STAGE_ENGINE" \
    --binary ironcrown_tw \
    --search-dir "$BUILD_PORT/_deps/x86recomp-build" \
    --search-dir "/opt/homebrew/lib"
fi

MOD_NAME="Medieval II: Total War (Vanilla)"
if [[ -n "$MOD_DIR" ]]; then
  MOD_NAME="$(basename "$MOD_DIR" | tr '_' ' ')"
fi
BUILT_AT="$(date -u +"%Y-%m-%dT%H:%M:%SZ")"

python3 - "$STAGE_ENGINE/build-manifest.json" \
  "$VERSION" "$GAME_DIR" "$MOD_DIR" "$MOD_NAME" "$MOD_CFG" "$EXE_SHA256" "$BUILT_AT" <<'PY'
import json, sys
out, ver, gdir, mdir, mname, mcfg, sha, ts = sys.argv[1:]
data = {
    "version": ver,
    "repo": "ClankerFarm/Ironcrown-Total-War",
    "gameDir": gdir,
    "modDir": mdir,
    "modName": mname,
    "modCfg": mcfg,
    "exeSha256": sha,
    "builtAt": ts,
}
with open(out, "w", encoding="utf-8") as f:
    json.dump(data, f, indent=2)
PY

mkdir -p "$(dirname "$ENGINE_DIR")"
rm -rf "$ENGINE_DIR"
mv "$STAGE_ENGINE" "$ENGINE_DIR"
echo "Engine ready: $ENGINE_DIR"
