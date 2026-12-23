#!/usr/bin/env bash
# Fills in missing data/ files from the published v0.4.1 DMG. data/ is not tracked in Git, so a
# clean checkout (such as the release workflow) has none. Files already in data/ are kept.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DATA_DIR="$REPO_ROOT/data"
DMG_URL="https://github.com/ClankerFarm/Ironcrown-Total-War/releases/download/v0.4.1/Ironcrown-v0.4.1-arm64.dmg"
DMG_SHA256="02c21576cc9b418c6daf64190e963bc57106f5659c3bae3b5590bb807b92891c"
FILES=(
  descr_campaign_ai_db_ex.xml
  descr_campaign_ai_db_improved.xml
  descr_formations_ai_improved.txt
  descr_pathfinding_improved.txt
  descr_difficulty.txt
)

missing=()
for f in "${FILES[@]}"; do
  [[ -f "$DATA_DIR/$f" ]] || missing+=("$f")
done
[[ ${#missing[@]} -gt 0 ]] || exit 0

echo "Fetching runtime data from the v0.4.1 release: ${missing[*]}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-data.XXXXXX")"
cleanup() {
  hdiutil detach "$WORK/mount" -force >/dev/null 2>&1 || true
  rm -rf "$WORK"
}
trap cleanup EXIT

curl -fsSL --retry 3 -o "$WORK/release.dmg" "$DMG_URL"
echo "$DMG_SHA256  $WORK/release.dmg" | shasum -a 256 -c - >/dev/null || {
  echo "Checksum mismatch for $DMG_URL" >&2
  exit 1
}
mkdir -p "$WORK/mount" "$DATA_DIR"
hdiutil attach -nobrowse -readonly -mountpoint "$WORK/mount" "$WORK/release.dmg" >/dev/null
for f in "${missing[@]}"; do
  cp "$WORK/mount/Ironcrown.app/Contents/Resources/data/$f" "$DATA_DIR/$f"
done
