#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP_PATH="$REPO_ROOT/dist/Ironcrown.app"
OUTPUT_DMG=""
VOLUME_NAME=""
VERSION="${IRONCROWN_VERSION:-}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --app) APP_PATH="$2"; shift 2 ;;
    --output) OUTPUT_DMG="$2"; shift 2 ;;
    --volume-name) VOLUME_NAME="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    *) echo "Unknown argument: $1" >&2; exit 2 ;;
  esac
done

if [[ -z "$VERSION" && -f "$APP_PATH/Contents/Info.plist" ]]; then
  VERSION="$(python3 - "$APP_PATH/Contents/Info.plist" <<'PY'
import plistlib, sys
with open(sys.argv[1], "rb") as f:
    print(plistlib.load(f).get("CFBundleShortVersionString", ""))
PY
)"
fi
if [[ -z "$VERSION" && -f "$REPO_ROOT/app/AppModels.swift" ]]; then
  VERSION="$(sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' "$REPO_ROOT/app/AppModels.swift" | head -n 1)"
fi
[[ -n "$VERSION" ]] || { echo "Unable to determine Ironcrown version" >&2; exit 2; }

OUTPUT_DMG="${OUTPUT_DMG:-$REPO_ROOT/dist/Ironcrown-v${VERSION}-arm64.dmg}"
VOLUME_NAME="${VOLUME_NAME:-Ironcrown ${VERSION}}"

[[ -d "$APP_PATH" ]] || { echo "App bundle not found: $APP_PATH" >&2; exit 2; }

STAGING="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-dmg.XXXXXX")"
trap 'rm -rf "$STAGING"' EXIT

ditto "$APP_PATH" "$STAGING/Ironcrown.app"
ln -s /Applications "$STAGING/Applications"

mkdir -p "$(dirname "$OUTPUT_DMG")"
rm -f "$OUTPUT_DMG"

hdiutil create \
  -volname "$VOLUME_NAME" \
  -srcfolder "$STAGING" \
  -ov \
  -format UDZO \
  "$OUTPUT_DMG"

hdiutil verify "$OUTPUT_DMG"
echo "DMG ready: $OUTPUT_DMG ($(du -h "$OUTPUT_DMG" | awk '{print $1}'))"
