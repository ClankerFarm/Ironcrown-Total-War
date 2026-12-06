#!/usr/bin/env bash
set -euo pipefail
export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
PORT_ROOT="$SOURCE_ROOT/native-port"
VERSION="${IRONCROWN_VERSION:-}"

OUTPUT_TAR=""
OUTPUT_DIR=""
CACHE_DIR="$PORT_ROOT/out/sdk-build-cache"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --output) OUTPUT_TAR="$2"; shift 2 ;;
    --output-dir) OUTPUT_DIR="$2"; shift 2 ;;
    --cache-dir) CACHE_DIR="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

extract_app_version() {
  sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' "$1" | head -n 1
}

if [[ -z "$VERSION" ]]; then
  VERSION="$(extract_app_version "$SOURCE_ROOT/app/AppModels.swift")"
fi
[[ -n "$VERSION" ]] || { echo "Unable to determine Ironcrown version" >&2; exit 2; }
OUTPUT_TAR="${OUTPUT_TAR:-$SOURCE_ROOT/dist/Ironcrown-SDK-v${VERSION}-arm64.tar.gz}"

mkdir -p "$CACHE_DIR"
CACHE_DIR="$(cd "$CACHE_DIR" && pwd)"

X86RECOMP_ROOT="$CACHE_DIR/deps/x86recomp"
X86RECOMP_PIN="94d677cb5347886ca95f2a0b63f505468d90b2ab"
CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake)}"
NINJA_BIN="${NINJA_BIN:-$(command -v ninja)}"

echo "[SDK 1/4] Preparing pinned x86recomp and applying patches..."
if [[ ! -d "$X86RECOMP_ROOT/.git" ]]; then
  mkdir -p "$(dirname "$X86RECOMP_ROOT")"
  git clone --filter=blob:none --no-checkout \
    https://github.com/Awis13/x86recomp.git "$X86RECOMP_ROOT"
  git -C "$X86RECOMP_ROOT" checkout "$X86RECOMP_PIN"
fi

PATCHES_FP_FILE="$CACHE_DIR/patches-fingerprint.txt"
PATCHES_FP="$(cat <(printf '%s\n' "$X86RECOMP_PIN") <(shasum -a 256 "$PORT_ROOT"/patches/x86recomp-*.patch) | shasum -a 256 | awk '{print $1}')"
if [[ ! -f "$PATCHES_FP_FILE" || "$(cat "$PATCHES_FP_FILE")" != "$PATCHES_FP" ]]; then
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

echo "[SDK 2/4] Building recomp_lift..."
BUILD_LIFTER="$CACHE_DIR/build/lifter"
"$CMAKE_BIN" -S "$PORT_ROOT/lifter" -B "$BUILD_LIFTER" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DX86RECOMP_ROOT="$X86RECOMP_ROOT" \
  -DCMAKE_BUILD_TYPE=Release
"$CMAKE_BIN" --build "$BUILD_LIFTER" --target recomp_lift --parallel

echo "[SDK 3/4] Building ironcrown_port static library and SDK probe..."
LLVM_PREFIX=""
for cand in "${RECOMP_LLVM_ROOT:-}" /opt/homebrew/opt/llvm /usr/local/opt/llvm /opt/homebrew/opt/llvm@*; do
  if [[ -n "$cand" && -f "$cand/lib/libLLVMDemangle.a" ]]; then
    LLVM_PREFIX="$cand"
    break
  fi
done
LLVM_CMAKE_ARGS=()
if [[ -n "$LLVM_PREFIX" ]]; then
  LLVM_CMAKE_ARGS=(-DRECOMP_LLVM_ROOT="$LLVM_PREFIX")
fi

BUILD_PORT="$CACHE_DIR/build/port"
"$CMAKE_BIN" -S "$PORT_ROOT" -B "$BUILD_PORT" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
  -DFETCHCONTENT_SOURCE_DIR_X86RECOMP="$X86RECOMP_ROOT" \
  -DMFMTW_BUILD_SDK_ONLY=ON \
  -DCMAKE_BUILD_TYPE=Release \
  ${LLVM_CMAKE_ARGS[@]+"${LLVM_CMAKE_ARGS[@]}"}
"$CMAKE_BIN" --build "$BUILD_PORT" --target ironcrown_port ironcrown_sdk_probe --parallel

echo "[SDK 4/4] Staging SDK payload and archiving..."
STAGING="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-sdk.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
STAGE_SDK="$STAGING/sdk"
mkdir -p "$STAGE_SDK/bin" "$STAGE_SDK/tools" "$STAGE_SDK/src" "$STAGE_SDK/include/runtime" "$STAGE_SDK/lib" "$STAGE_SDK/Frameworks"

cp "$BUILD_LIFTER/x86recomp-lifter/recomp_lift" "$STAGE_SDK/bin/recomp_lift"
chmod 755 "$STAGE_SDK/bin/recomp_lift"
codesign --force --sign - "$STAGE_SDK/bin/recomp_lift"

cp "$X86RECOMP_ROOT/tools/pe_symbols.py" "$STAGE_SDK/tools/pe_symbols.py"
cp "$X86RECOMP_ROOT/src/runtime/lifted_table.cpp" "$STAGE_SDK/src/lifted_table.cpp"

python3 - "$X86RECOMP_ROOT/src/runtime" "$STAGE_SDK/include/runtime" <<'PY'
import pathlib, shutil, sys
src_root = pathlib.Path(sys.argv[1])
dst_root = pathlib.Path(sys.argv[2])
count = 0
for hdr in src_root.rglob("*.h"):
    rel = hdr.relative_to(src_root)
    dest = dst_root / rel
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(hdr, dest)
    count += 1
print(f"Copied {count} runtime headers")
PY

cp "$BUILD_PORT/libironcrown_port.a" "$STAGE_SDK/lib/libironcrown_port.a"

cp "$BUILD_PORT/ironcrown_sdk_probe" "$STAGE_SDK/bin/ironcrown_sdk_probe"
chmod 755 "$STAGE_SDK/bin/ironcrown_sdk_probe"

python3 "$SOURCE_ROOT/scripts/bundle-dylibs.py" \
  --engine-dir "$STAGE_SDK" \
  --binary ironcrown_sdk_probe \
  --search-dir "$BUILD_PORT/_deps/x86recomp-build" \
  --search-dir "/opt/homebrew/lib"

python3 - "$STAGE_SDK/bin/ironcrown_sdk_probe" "$STAGE_SDK/direct-dylibs.txt" <<'PY'
import pathlib, subprocess, sys
probe, out_path = sys.argv[1], pathlib.Path(sys.argv[2])
out = subprocess.check_output(["/usr/bin/otool", "-L", probe], text=True)
prefix = "@executable_path/../Frameworks/"
dylibs = []
for line in out.splitlines()[1:]:
    line = line.strip()
    if line.startswith(prefix):
        name = line[len(prefix):].split(" (")[0].strip()
        if name not in dylibs:
            dylibs.append(name)
out_path.write_text("\n".join(dylibs) + ("\n" if dylibs else ""), encoding="utf-8")
print(f"Recorded {len(dylibs)} direct dylibs")
PY

rm -f "$STAGE_SDK/bin/ironcrown_sdk_probe"

BUILT_AT="$(date -u +"%Y-%m-%dT%H:%M:%SZ")"
python3 - "$STAGE_SDK/sdk-manifest.json" "$VERSION" "$X86RECOMP_PIN" "$PATCHES_FP" "$BUILT_AT" <<'PY'
import json, sys
out, ver, pin, fp, ts = sys.argv[1:]
with open(out, "w", encoding="utf-8") as f:
    json.dump({
        "version": ver,
        "x86recompPin": pin,
        "patchesFingerprint": fp,
        "builtAt": ts,
    }, f, indent=2)
PY

mkdir -p "$(dirname "$OUTPUT_TAR")"
tar -C "$STAGING" -czf "$OUTPUT_TAR" sdk
echo "SDK archive ready: $OUTPUT_TAR ($(du -h "$OUTPUT_TAR" | awk '{print $1}'))"

if [[ -n "$OUTPUT_DIR" ]]; then
  mkdir -p "$(dirname "$OUTPUT_DIR")"
  rm -rf "$OUTPUT_DIR"
  cp -R "$STAGE_SDK" "$OUTPUT_DIR"
  echo "SDK directory ready: $OUTPUT_DIR"
fi
