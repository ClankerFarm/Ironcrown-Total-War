#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT_APP="$REPO_ROOT/dist/Ironcrown.app"
SDK_DIR=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --output) OUTPUT_APP="$2"; shift 2 ;;
    --sdk-dir) SDK_DIR="$2"; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

VERSION="$(tr -d '[:space:]' < "$REPO_ROOT/VERSION")"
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
cp "$REPO_ROOT/VERSION" "$PORT_DEST/VERSION"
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
codesign --force --deep --sign - "$STAGE_APP"

mkdir -p "$(dirname "$OUTPUT_APP")"
rm -rf "$OUTPUT_APP"
mv "$STAGE_APP" "$OUTPUT_APP"
echo "Ironcrown app ready: $OUTPUT_APP"
