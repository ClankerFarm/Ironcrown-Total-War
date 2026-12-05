#!/bin/bash
# Double-click in Finder to start Total War: The Elder Scrolls (native port).
# Game output goes to native-port/out/latest-launch.log as well as this window.
cd "$(dirname "$0")" || exit 1
GAME="../Medieval II Total War"
MOD_LINK="$HOME/Library/Application Support/mod-for-mac-tw/install/mods/The_Elder_Scrolls"
# The runtime finds the mod through this link (the game folder is untouched).
if [ ! -e "$MOD_LINK" ]; then
  mkdir -p "$(dirname "$MOD_LINK")"
  ln -s "$(cd .. && pwd)/The_Elder_Scrolls" "$MOD_LINK"
fi
./native-port/out/build/port/mod_for_mac_tw "$GAME" "@mods/The_Elder_Scrolls/The_Elder_Scrolls.cfg" 2>&1 | tee native-port/out/latest-launch.log
echo
echo "Game exited. If it crashed, the report is in:"
echo "  ~/Library/Application Support/mod-for-mac-tw/crashes/"
read -r -p "Press Return to close this window."
