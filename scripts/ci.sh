#!/usr/bin/env bash
# CI for Ironcrown Feral. Runs locally with python3, bash, swiftc, and C++20 clang++.
set -euo pipefail
cd "$(dirname "$0")/.."

echo "== shell scripts parse"
for script in scripts/*.sh; do
  bash -n "$script"
done

echo "== app version metadata"
app_version="$(sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' app/AppModels.swift | head -n 1)"
[[ "$app_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]] || {
  echo "Invalid defaultVersion in app/AppModels.swift: '$app_version'" >&2
  exit 1
}
echo "   version $app_version"

echo "== isolation check (no legacy ironcrown-tw leftovers in app/ or scripts/)"
if grep -rnE --exclude=ci.sh 'ironcrown-tw' app/ scripts/; then
  echo "Found legacy ironcrown-tw identifiers in app/ or scripts/" >&2
  exit 1
fi

echo "== Every extender source file is built, every launcher switch reaches the extender"
for src in feral-extender/src/*.cpp feral-extender/src/*.mm; do
  for script in scripts/ci.sh scripts/build-local.sh; do
    grep -qF "$src" "$script" || { echo "$src is not built by $script" >&2; exit 1; }
  done
done
grep -oE 'env\["MFMTW_[A-Z0-9_]+"\]' app/EffectiveLaunchPlan.swift | grep -oE 'MFMTW_[A-Z0-9_]+' | sort -u |
  while read -r name; do
    grep -rqF "\"$name\"" feral-extender/src || { echo "The extender does not read $name" >&2; exit 1; }
  done

echo "== python scripts compile"
python3 - <<'PY'
import pathlib
for path in sorted(pathlib.Path("scripts").glob("*.py")):
    compile(path.read_text(), str(path), "exec")
    print("  ", path)
PY

out="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-feral-ci.XXXXXX")"
trap 'rm -rf "$out"' EXIT

echo "== QoL, M2EX config & garrison unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I feral-extender/src \
  feral-extender/src/qol_features.cpp \
  feral-extender/src/feralex_config.cpp \
  feral-extender/src/garrison.cpp \
  feral-extender/tests/qol_features_test.cpp \
  -o "$out/qol_features_test"
"$out/qol_features_test"

echo "== Rescue, window guard, pause flag & army card unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I feral-extender/src \
  feral-extender/src/qol_features.cpp \
  feral-extender/src/feralex_config.cpp \
  feral-extender/src/garrison.cpp \
  feral-extender/tests/input_window_test.cpp \
  -o "$out/input_window_test"
"$out/input_window_test"

echo "== Space destination marker selection unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I feral-extender/src \
  feral-extender/tests/formation_markers_test.cpp \
  -o "$out/formation_markers_test"
"$out/formation_markers_test"

echo "== Granny legacy anim -> GR2 converter unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I feral-extender/src \
  feral-extender/src/granny_anim_convert.cpp \
  feral-extender/tests/granny_anim_convert_test.cpp \
  -o "$out/granny_anim_convert_test"
"$out/granny_anim_convert_test"

echo "== tdebug text file readers unit test"
"${CXX:-clang++}" -std=c++20 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/src/tdebug_data.cpp \
  feral-extender/tests/tdebug_data_test.cpp \
  -o "$out/tdebug_data_test"
"$out/tdebug_data_test"

echo "== Stability counters unit test"
"${CXX:-clang++}" -std=c++20 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/stability_test.cpp \
  -o "$out/stability_test"
"$out/stability_test"

echo "== Engine safety helpers unit test"
"${CXX:-clang++}" -std=c++20 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/engine_safety_test.cpp \
  -o "$out/engine_safety_test"
"$out/engine_safety_test"

echo "== Late-faction storage unit test"
"${CXX:-clang++}" -std=c++20 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/faction_ext_codec_test.cpp \
  -o "$out/faction_ext_codec_test"
"$out/faction_ext_codec_test"

echo "== Blood pool math and ring-buffer unit test"
"${CXX:-clang++}" -std=c++20 -O1 -fsanitize=address,undefined -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/src/blood_pools.cpp \
  feral-extender/tests/blood_pools_test.cpp \
  -o "$out/blood_pools_test"
"$out/blood_pools_test"

echo "== Metal frame order test (blood and picture filter exactly once per frame)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O1 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/metal_frame_order_test.mm \
  feral-extender/src/graphics_metal.mm \
  feral-extender/src/blood_pools.cpp \
  -framework Foundation -framework Metal -framework QuartzCore \
  -o "$out/metal_frame_order_test"
"$out/metal_frame_order_test"

echo "== x86_64 hook engine unit test (Rosetta 2)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O2 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/src/hook_engine.cpp \
  feral-extender/tests/hook_engine_test.cpp \
  -o "$out/hook_engine_test"
"$out/hook_engine_test"

echo "== Viewport shrink fix unit test (Rosetta 2)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O2 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/src/hook_engine.cpp \
  feral-extender/src/qol_features.cpp \
  feral-extender/src/hooks_viewport.cpp \
  feral-extender/tests/viewport_fix_test.cpp \
  -o "$out/viewport_fix_test"
"$out/viewport_fix_test"

echo "== Campaign loading, movie input and end-turn regression tests (Rosetta 2)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O2 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/src/hook_engine.cpp \
  feral-extender/src/hooks_campaign_safety.cpp \
  feral-extender/tests/campaign_safety_test.cpp \
  -o "$out/campaign_safety_test"
"$out/campaign_safety_test" </dev/null

echo "== Feral extender dylib compiles for x86_64"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I feral-extender/src \
  feral-extender/src/input_cocoa.mm \
  -o "$out/input_cocoa.o"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I feral-extender/src \
  feral-extender/src/window_cocoa.mm \
  -o "$out/window_cocoa.o"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I feral-extender/src \
  feral-extender/src/fps_overlay.mm \
  -o "$out/fps_overlay.o"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -ObjC++ -fobjc-arc -O2 -Wall -Wextra -Werror -c \
  -I feral-extender/src \
  feral-extender/src/graphics_metal.mm \
  -o "$out/graphics_metal.o"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -dynamiclib -O2 -Wall -Wextra -Werror \
  -I feral-extender/src \
  "$out/input_cocoa.o" \
  "$out/window_cocoa.o" \
  "$out/fps_overlay.o" \
  "$out/graphics_metal.o" \
  feral-extender/src/feral_extender_entry.cpp \
  feral-extender/src/hook_engine.cpp \
  feral-extender/src/hooks_input_battle.cpp \
  feral-extender/src/hooks_viewport.cpp \
  feral-extender/src/granny_anim_convert.cpp \
  feral-extender/src/hooks_granny_anim.cpp \
  feral-extender/src/hooks_camera_speed.cpp \
  feral-extender/src/hooks_campaign_ui.cpp \
  feral-extender/src/hooks_garrison.cpp \
  feral-extender/src/hooks_combat_fixes.cpp \
  feral-extender/src/hooks_character_voice.cpp \
  feral-extender/src/hooks_battle_terrain.cpp \
  feral-extender/src/hooks_graphics.cpp \
  feral-extender/src/blood_pools.cpp \
  feral-extender/src/hooks_blood_pools.cpp \
  feral-extender/src/hooks_cas_fix.cpp \
  feral-extender/src/hooks_engine_safety.cpp \
  feral-extender/src/hooks_sound_watch.cpp \
  feral-extender/src/hooks_limits.cpp \
  feral-extender/src/hooks_regions.cpp \
  feral-extender/src/hooks_factions.cpp \
  feral-extender/src/hooks_campaign_safety.cpp \
  feral-extender/src/hooks_feralex_campaign.cpp \
  feral-extender/src/hooks_feralex_caps.cpp \
  feral-extender/src/hooks_feralex_console.cpp \
  feral-extender/src/hooks_tdebug.cpp \
  feral-extender/src/tdebug_data.cpp \
  feral-extender/src/feralex_config.cpp \
  feral-extender/src/qol_features.cpp \
  feral-extender/src/garrison.cpp \
  -framework AppKit -framework Foundation -framework Metal -framework QuartzCore \
  -o "$out/libironcrown_feral.dylib"
dylib_arch="$(file "$out/libironcrown_feral.dylib")"
echo "   $dylib_arch"
[[ "$dylib_arch" == *"x86_64"* ]] || {
  echo "Expected x86_64 dylib architecture, got: $dylib_arch" >&2
  exit 1
}

echo "== Console commands through the real game code (skipped without an installed game)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O1 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/console_game_test.cpp \
  "$out/libironcrown_feral.dylib" -Wl,-rpath,"$out" \
  -o "$out/console_game_test"
game="${IRONCROWN_FERAL_BINARY:-../Medieval II Total War/Medieval II Total War.app/Contents/MacOS/Medieval II Total War}"
"$out/console_game_test" "$game" 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" many-factions 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" return-to-city 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" animations 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" region-tags 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" map-figures 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" always-attack 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }
"$out/console_game_test" "$game" "" escape-menu 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }

echo "== Battle data through the real game code (IRONCROWN_MOD_DATA=<staged mod>/data checks a mod too)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O1 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/battle_data_test.cpp \
  "$out/libironcrown_feral.dylib" -Wl,-rpath,"$out" \
  -o "$out/battle_data_test"
"$out/battle_data_test" "$game" 2>"$out/battle.log" || { tail -20 "$out/battle.log" >&2; exit 1; }
if [[ -n "${IRONCROWN_MOD_DATA:-}" ]]; then
  "$out/battle_data_test" "$game" "$IRONCROWN_MOD_DATA" 2>"$out/battle.log" || { tail -20 "$out/battle.log" >&2; exit 1; }
fi

echo "== Character campaign voices through the real game code (skipped without an installed game)"
"${CXX:-clang++}" -std=c++20 -arch x86_64 -O1 -Wall -Wextra -Werror \
  -I feral-extender/src \
  feral-extender/tests/character_voice_test.cpp \
  "$out/libironcrown_feral.dylib" -Wl,-rpath,"$out" \
  -o "$out/character_voice_test"
"$out/character_voice_test" "$game" 2>"$out/console.log" || { tail -20 "$out/console.log" >&2; exit 1; }

if command -v swiftc >/dev/null 2>&1; then
  echo "== Swift Phase 2 translator & preferences unit test"
  swiftc -O -parse-as-library -target "$(uname -m)-apple-macosx14.0" \
    -module-cache-path "$out/swift-modcache" \
    app/AppModels.swift \
    app/ESTWAddOns.swift \
    app/EffectiveLaunchPlan.swift \
    app/FeralPackReader.swift \
    app/FeralPreferencesStore.swift \
    app/FeralModTranslator.swift \
    tests/phase2_translator_test.swift \
    -framework Foundation \
    -o "$out/phase2_translator_test"
  "$out/phase2_translator_test"

  echo "== Swift M2EX mode, migration & stock-launch test"
  swiftc -O -parse-as-library -target "$(uname -m)-apple-macosx14.0" \
    -module-cache-path "$out/swift-modcache" \
    app/AppModels.swift \
    app/ESTWAddOns.swift \
    app/EffectiveLaunchPlan.swift \
    app/FeralPreferencesStore.swift \
    app/ViewportFixReport.swift \
    tests/feralex_mode_test.swift \
    -framework Foundation \
    -o "$out/feralex_mode_test"
  "$out/feralex_mode_test"

  echo "== Swift Ironcrown app compiles"
  swiftc -O -parse-as-library -target arm64-apple-macosx14.0 \
    -module-cache-path "$out/swift-modcache" \
    app/*.swift \
    -framework AppKit -framework SwiftUI \
    -o "$out/Ironcrown"
fi
