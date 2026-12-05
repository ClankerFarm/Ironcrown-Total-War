#!/bin/bash
# Double-click in Finder: fetch the latest Mod for Mac TW changes from GitHub
# and rebuild. Only changed source files are downloaded; game files, the
# TESTW mod, generated code and build output stay local. A rebuild takes
# about 1 minute for runtime changes, 3-4 minutes when the lift changes.
cd "$(dirname "$0")" || exit 1
before="$(git rev-parse HEAD)"
echo "Fetching updates..."
if ! git pull --ff-only; then
  echo
  echo "Update stopped: local changes or a diverged branch. Nothing was rebuilt."
  read -r -p "Press Return to close this window."
  exit 1
fi
after="$(git rev-parse HEAD)"
if [ "$before" = "$after" ]; then
  echo "Already up to date."
else
  echo
  echo "Changes:"
  git log --oneline "$before..$after"
  git diff --stat "$before" "$after" | tail -1
fi
echo
echo "Building (this can take a few minutes)..."
if native-port/scripts/build-native.sh > native-port/out/latest-build.log 2>&1; then
  echo "Build finished. Start the game with Play TESTW.command."
else
  echo "Build failed; see native-port/out/latest-build.log"
fi
read -r -p "Press Return to close this window."
