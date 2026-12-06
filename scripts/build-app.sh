#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT_APP="$REPO_ROOT/dist/Ironcrown.app"
SDK_DIR=""
VERSION="${IRONCROWN_VERSION:-}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --output) OUTPUT_APP="$2"; shift 2 ;;
    --sdk-dir) SDK_DIR="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

extract_app_version() {
  sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' "$1" | head -n 1
}

if [[ -z "$VERSION" ]]; then
  VERSION="$(extract_app_version "$REPO_ROOT/app/AppModels.swift")"
fi
[[ -n "$VERSION" ]] || { echo "Unable to determine Ironcrown version" >&2; exit 2; }
STAGING="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-app.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
STAGE_APP="$STAGING/$(basename "$OUTPUT_APP")"

mkdir -p "$STAGE_APP/Contents/MacOS" "$STAGE_APP/Contents/Resources/port"

echo "Compiling Ironcrown ($VERSION)..."
swiftc -O -parse-as-library -target arm64-apple-macosx14.0 \
  -module-cache-path "$STAGING/swift-modcache" \
  "$REPO_ROOT"/app/*.swift \
  -framework AppKit -framework SwiftUI -framework CryptoKit \
  -o "$STAGE_APP/Contents/MacOS/Ironcrown"
chmod 755 "$STAGE_APP/Contents/MacOS/Ironcrown"

echo "Bundling engine build payload..."
PORT_DEST="$STAGE_APP/Contents/Resources/port"
mkdir -p "$PORT_DEST/native-port" "$PORT_DEST/scripts"
cp "$REPO_ROOT/native-port/CMakeLists.txt" "$PORT_DEST/native-port/"
cp "$REPO_ROOT/native-port/lift-roots.tsv" "$PORT_DEST/native-port/"
cp -R "$REPO_ROOT/native-port/lifter" "$PORT_DEST/native-port/"
cp -R "$REPO_ROOT/native-port/patches" "$PORT_DEST/native-port/"
cp -R "$REPO_ROOT/native-port/scripts" "$PORT_DEST/native-port/"
cp -R "$REPO_ROOT/native-port/src" "$PORT_DEST/native-port/"
cp -R "$REPO_ROOT/native-port/data" "$PORT_DEST/native-port/"

cp "$REPO_ROOT/scripts/build-engine.sh" "$PORT_DEST/scripts/"
cp "$REPO_ROOT/scripts/bundle-dylibs.py" "$PORT_DEST/scripts/"
cp "$REPO_ROOT/scripts/compile-lifted.py" "$PORT_DEST/scripts/"
chmod +x "$PORT_DEST/scripts/"*.sh "$PORT_DEST/scripts/"*.py "$PORT_DEST/native-port/scripts/"*.sh

if [[ -n "$SDK_DIR" ]]; then
  [[ -f "$SDK_DIR/sdk-manifest.json" ]] || { echo "Incomplete SDK (missing $SDK_DIR/sdk-manifest.json)" >&2; exit 2; }
  echo "Bundling Ironcrown SDK from $SDK_DIR..."
  ditto "$SDK_DIR" "$STAGE_APP/Contents/Resources/sdk"
  chmod 755 "$STAGE_APP/Contents/Resources/sdk/bin/recomp_lift"
fi

INNOEXTRACT_BIN="$(command -v innoextract 2>/dev/null || true)"
if [[ -z "$INNOEXTRACT_BIN" && -x "/opt/homebrew/bin/innoextract" ]]; then
  INNOEXTRACT_BIN="/opt/homebrew/bin/innoextract"
elif [[ -z "$INNOEXTRACT_BIN" && -x "/usr/local/bin/innoextract" ]]; then
  INNOEXTRACT_BIN="/usr/local/bin/innoextract"
fi
if [[ -n "$INNOEXTRACT_BIN" ]]; then
  echo "Bundling innoextract from $INNOEXTRACT_BIN..."
  mkdir -p "$STAGE_APP/Contents/Resources/tools/bin"
  cp "$INNOEXTRACT_BIN" "$STAGE_APP/Contents/Resources/tools/bin/innoextract"
  chmod 755 "$STAGE_APP/Contents/Resources/tools/bin/innoextract"
  python3 "$REPO_ROOT/scripts/bundle-dylibs.py" \
    --engine-dir "$STAGE_APP/Contents/Resources/tools" \
    --binary innoextract \
    --search-dir /opt/homebrew/lib \
    --search-dir /usr/local/lib
else
  echo "Warning: innoextract not found on build host; .exe mod installer extraction will require innoextract at runtime." >&2
fi

python3 "$REPO_ROOT/scripts/generate-icon.py" \
  --style game \
  --out "$STAGE_APP/Contents/Resources/AppIcon.icns"

cat > "$STAGE_APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleDevelopmentRegion</key>
  <string>en</string>
  <key>CFBundleExecutable</key>
  <string>Ironcrown</string>
  <key>CFBundleIconFile</key>
  <string>AppIcon</string>
  <key>CFBundleIdentifier</key>
  <string>org.clankerfarm.ironcrown</string>
  <key>CFBundleInfoDictionaryVersion</key>
  <string>6.0</string>
  <key>CFBundleName</key>
  <string>Ironcrown</string>
  <key>CFBundleDisplayName</key>
  <string>Ironcrown</string>
  <key>CFBundlePackageType</key>
  <string>APPL</string>
  <key>CFBundleShortVersionString</key>
  <string>${VERSION}</string>
  <key>CFBundleVersion</key>
  <string>${VERSION}</string>
  <key>LSArchitecturePriority</key>
  <array><string>arm64</string></array>
  <key>LSMinimumSystemVersion</key>
  <string>14.0</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
PLIST

if [[ -d "$STAGE_APP/Contents/Resources/sdk" ]]; then
  codesign --force --sign - \
    "$STAGE_APP/Contents/Resources/sdk/Frameworks/"*.dylib \
    "$STAGE_APP/Contents/Resources/sdk/bin/recomp_lift"
fi
if [[ -d "$STAGE_APP/Contents/Resources/tools/bin" ]]; then
  shopt -s nullglob
  tool_dylibs=("$STAGE_APP/Contents/Resources/tools/Frameworks/"*.dylib)
  shopt -u nullglob
  if [[ ${#tool_dylibs[@]} -gt 0 ]]; then
    codesign --force --sign - "${tool_dylibs[@]}"
  fi
  codesign --force --sign - "$STAGE_APP/Contents/Resources/tools/bin/innoextract"
fi
codesign --force --deep --sign - "$STAGE_APP"

mkdir -p "$(dirname "$OUTPUT_APP")"
rm -rf "$OUTPUT_APP"
mv "$STAGE_APP" "$OUTPUT_APP"
echo "Ironcrown app ready: $OUTPUT_APP"
