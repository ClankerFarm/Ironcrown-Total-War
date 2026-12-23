#!/usr/bin/env bash
# Checks a packaged DMG before it is published: verify-dmg.sh <dmg> <version>
set -euo pipefail

DMG="$1"
VERSION="$2"
MOUNT="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-verify.XXXXXX")"
HOST=""
cleanup() {
  [[ -n "$HOST" ]] && rm -f "$HOST" 2>/dev/null || true
  hdiutil detach "$MOUNT" -force >/dev/null 2>&1 || true
  rmdir "$MOUNT" 2>/dev/null || true
}
trap cleanup EXIT
fail() { echo "verify-dmg: $*" >&2; exit 1; }

hdiutil attach -nobrowse -readonly -mountpoint "$MOUNT" "$DMG" >/dev/null
APP="$MOUNT/Ironcrown.app"
DYLIB="$APP/Contents/Resources/extender/libironcrown_feral.dylib"

codesign --verify --deep --strict "$APP" || fail "code signature is invalid"
actual="$(plutil -extract CFBundleShortVersionString raw "$APP/Contents/Info.plist")"
[[ "$actual" == "$VERSION" ]] || fail "app version is $actual, expected $VERSION"
[[ "$(lipo -archs "$APP/Contents/MacOS/Ironcrown")" == "arm64" ]] || fail "launcher is not arm64"
[[ "$(lipo -archs "$DYLIB")" == "x86_64" ]] || fail "extender is not x86_64"
[[ "$(ls "$APP/Contents/Resources/extender")" == "libironcrown_feral.dylib" ]] || fail "unexpected files next to the extender"

# The published 0.4.1 DMG held code that was never committed. These two checks are meant to catch that.
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
expected_commit="$(git -C "$REPO_ROOT" rev-parse HEAD)"
built_commit="$(plutil -extract IroncrownSourceCommit raw "$APP/Contents/Info.plist" 2>/dev/null || echo "not recorded")"
[[ "$built_commit" == "$expected_commit" ]] || fail "app was built from $built_commit, this checkout is $expected_commit"
source_switches="$(grep -rhoE '"MFMTW_[A-Z0-9_]+"' "$REPO_ROOT/feral-extender/src" | tr -d '"' | sort -u)"
packaged_switches="$(strings -a "$DYLIB" | grep -oE '^MFMTW_[A-Z0-9_]+$' | sort -u)"
[[ "$source_switches" == "$packaged_switches" ]] || \
  fail "extender switches differ from the source: $({ diff <(echo "$source_switches") <(echo "$packaged_switches") || true; } | grep '^[<>]' | tr '\n' ' ')"

for f in descr_campaign_ai_db_ex.xml descr_campaign_ai_db_improved.xml \
         descr_formations_ai_improved.txt descr_pathfinding_improved.txt descr_difficulty.txt; do
  [[ -s "$APP/Contents/Resources/data/$f" ]] || fail "missing data file $f"
done
[[ -x "$APP/Contents/Resources/tools/bin/innoextract" ]] || fail "innoextract is not bundled"

# Load the packaged library into a non-game process in both modes. It has to start, recognise
# that this is not the game, and leave the process alone.
HOST="$(mktemp "${TMPDIR:-/tmp}/ironcrown-host.XXXXXX")"
echo 'int main(void) { return 0; }' | clang -arch x86_64 -x c - -o "$HOST"
for only in 0 1; do
  out="$(MFMTW_VIEWPORT_ONLY=$only DYLD_INSERT_LIBRARIES="$DYLIB" "$HOST" 2>&1)" || fail "library crashed its host (viewport_only=$only): $out"
  grep -q 'viewport-fix\] status=unsupported' <<<"$out" || fail "library did not report in (viewport_only=$only): $out"
done
rm -f "$HOST"
echo "DMG verified: $DMG ($VERSION)"
