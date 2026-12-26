#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUTPUT_APP="$REPO_ROOT/dist/Ironcrown.app"
VERSION="${IRONCROWN_VERSION:-}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --output) OUTPUT_APP="$2"; shift 2 ;;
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

STAGING="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-feral-app.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT
STAGE_APP="$STAGING/$(basename "$OUTPUT_APP")"

mkdir -p \
  "$STAGE_APP/Contents/MacOS" \
  "$STAGE_APP/Contents/Resources/extender" \
  "$STAGE_APP/Contents/Resources/data"

# Every patch site must match the installed Feral binary and must not split instructions,
# overlap another patch, or have a branch land inside it (2026-12-19 campaign-start crash).
GAME_ROOT="$REPO_ROOT/local-game/Medieval II Total War"
[[ -d "$GAME_ROOT" ]] || GAME_ROOT="$REPO_ROOT/../Medieval II Total War"
FERAL_BIN="${IRONCROWN_FERAL_BINARY:-$GAME_ROOT/Medieval II Total War.app/Contents/MacOS/Medieval II Total War}"
if [[ -f "$FERAL_BIN" ]]; then
  echo "Verifying hook sites against the Feral binary..."
  python3 "$REPO_ROOT/scripts/verify_hooks_against_binary.py" "$FERAL_BIN"
else
  echo "warning: Feral binary not found at $FERAL_BIN - hook verification skipped" >&2
fi

echo "Compiling libironcrown_feral.dylib (x86_64)..."
clang++ -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I "$REPO_ROOT/feral-extender/src" \
  "$REPO_ROOT/feral-extender/src/input_cocoa.mm" \
  -o "$STAGING/input_cocoa.o"
clang++ -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I "$REPO_ROOT/feral-extender/src" \
  "$REPO_ROOT/feral-extender/src/window_cocoa.mm" \
  -o "$STAGING/window_cocoa.o"
clang++ -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I "$REPO_ROOT/feral-extender/src" \
  "$REPO_ROOT/feral-extender/src/fps_overlay.mm" \
  -o "$STAGING/fps_overlay.o"
clang++ -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I "$REPO_ROOT/feral-extender/src" \
  "$REPO_ROOT/feral-extender/src/graphics_metal.mm" \
  -o "$STAGING/graphics_metal.o"
clang++ -std=c++20 -arch x86_64 -dynamiclib -O2 -Wall -Wextra -Werror \
  -I "$REPO_ROOT/feral-extender/src" \
  "$STAGING/input_cocoa.o" \
  "$STAGING/window_cocoa.o" \
  "$STAGING/fps_overlay.o" \
  "$STAGING/graphics_metal.o" \
  "$REPO_ROOT/feral-extender/src/feral_extender_entry.cpp" \
  "$REPO_ROOT/feral-extender/src/hook_engine.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_input_battle.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_viewport.cpp" \
  "$REPO_ROOT/feral-extender/src/granny_anim_convert.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_granny_anim.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_camera_speed.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_campaign_ui.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_garrison.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_combat_fixes.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_character_voice.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_battle_terrain.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_graphics.cpp" \
  "$REPO_ROOT/feral-extender/src/blood_pools.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_blood_pools.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_cas_fix.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_engine_safety.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_sound_watch.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_limits.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_regions.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_factions.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_campaign_safety.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_feralex_campaign.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_feralex_caps.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_feralex_console.cpp" \
  "$REPO_ROOT/feral-extender/src/hooks_tdebug.cpp" \
  "$REPO_ROOT/feral-extender/src/tdebug_data.cpp" \
  "$REPO_ROOT/feral-extender/src/feralex_config.cpp" \
  "$REPO_ROOT/feral-extender/src/qol_features.cpp" \
  "$REPO_ROOT/feral-extender/src/garrison.cpp" \
  -framework AppKit -framework Foundation -framework Metal -framework QuartzCore \
  -install_name @loader_path/libironcrown_feral.dylib \
  -o "$STAGE_APP/Contents/Resources/extender/libironcrown_feral.dylib"
chmod 755 "$STAGE_APP/Contents/Resources/extender/libironcrown_feral.dylib"

echo "Compiling Ironcrown ($VERSION, arm64)..."
swiftc -O -parse-as-library -target arm64-apple-macosx14.0 \
  -module-cache-path "$STAGING/swift-modcache" \
  "$REPO_ROOT"/app/*.swift \
  -framework AppKit -framework SwiftUI \
  -o "$STAGE_APP/Contents/MacOS/Ironcrown"
chmod 755 "$STAGE_APP/Contents/MacOS/Ironcrown"

"$REPO_ROOT/scripts/fetch-runtime-data.sh"
echo "Bundling improved AI data overrides..."
cp "$REPO_ROOT/data/descr_campaign_ai_db_ex.xml" "$STAGE_APP/Contents/Resources/data/"
cp "$REPO_ROOT/data/descr_campaign_ai_db_improved.xml" "$STAGE_APP/Contents/Resources/data/"
cp "$REPO_ROOT/data/descr_formations_ai_improved.txt" "$STAGE_APP/Contents/Resources/data/"
cp "$REPO_ROOT/data/descr_pathfinding_improved.txt" "$STAGE_APP/Contents/Resources/data/"
cp "$REPO_ROOT/data/descr_difficulty.txt" "$STAGE_APP/Contents/Resources/data/"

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

# Which code this app was built from. verify-dmg.sh refuses to release an app whose record does not
# match the checkout, or that was built with uncommitted changes.
SOURCE_COMMIT="$(git -C "$REPO_ROOT" rev-parse HEAD 2>/dev/null || echo unknown)"
if [[ "$SOURCE_COMMIT" != unknown ]] && \
   [[ -n "$(git -C "$REPO_ROOT" status --porcelain -- app feral-extender data scripts)" ]]; then
  SOURCE_COMMIT="$SOURCE_COMMIT-modified"
fi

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
  <string>${VERSION%%-*}</string>
  <key>IroncrownSourceCommit</key>
  <string>${SOURCE_COMMIT}</string>
  <key>LSArchitecturePriority</key>
  <array><string>arm64</string></array>
  <key>LSMinimumSystemVersion</key>
  <string>14.0</string>
  <key>NSHighResolutionCapable</key>
  <true/>
</dict>
</plist>
PLIST

codesign --force --sign - "$STAGE_APP/Contents/Resources/extender/libironcrown_feral.dylib"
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
