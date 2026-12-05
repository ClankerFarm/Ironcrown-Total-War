# Mod for Mac TW

Total War mods running natively on Apple silicon Macs. The first target is
**The Elder Scrolls: Total War (TESTW)** on *Medieval II: Total War*.

The port statically recompiles the user's own Windows copy of
`medieval2.exe` (and the game's `msvcp71.dll`, `msvcr71.dll`, `granny2.dll`)
to arm64 C++ with [x86recomp](https://github.com/Awis13/x86recomp), and runs
it on that project's runtime: Win32/Direct3D 9/Miles/Bink replacements over
SDL3 and Metal. No Windows, Wine or emulator runs at play time, and no game
or mod data is in this repository: you need your own copy.

## Status

- Vanilla Medieval II and TESTW reach their main menus (intro movies, menu
  music, ~120 fps on an M-series Mac); menus react to the mouse.
- The game's own (TESTW) cursors are shown as the macOS cursor, animated
  where the mod animates them; the pointer can leave the window at any time.
- Campaign/battle loading is being worked through crash by crash.
- Not a working game yet. Single-player only; multiplayer and Steam
  networking are out of scope.

Detailed state, decisions and the next step: [`PORT-CONTINUITY.md`](PORT-CONTINUITY.md).

## Layout expected on disk

```
<folder>/
  Medieval II Total War/   your Windows (Steam) install, untouched
  The_Elder_Scrolls/       the TESTW mod folder, untouched
  Mod-for-Mac-TW/          this repository
```

## Build

Needs macOS on Apple silicon with Homebrew `cmake ninja sdl3 ffmpeg llvm
glslang spirv-cross pkgconf`, and the game install above.

```sh
native-port/scripts/build-native.sh
```

It clones x86recomp at the pinned commit into `native-port/out/deps/`,
applies `native-port/patches/`, lifts the game (until no new code roots
are found) and builds `native-port/out/build/port/mod_for_mac_tw`.
Everything under `native-port/out/` is generated and ignored by Git.

## Play TESTW

Double-click `Play TESTW.command`, or:

```sh
./native-port/out/build/port/mod_for_mac_tw "../Medieval II Total War" "@mods/The_Elder_Scrolls/The_Elder_Scrolls.cfg"
```

The launcher links the mod into the runtime's data folder
(`~/Library/Application Support/mod-for-mac-tw/install/mods/`), so the game
install is never modified. Crash reports go to
`~/Library/Application Support/mod-for-mac-tw/crashes/`.

## Update

Double-click `Update.command`: it runs `git pull --ff-only` (only changed
files download) and rebuilds incrementally, then lists what changed. Game
files, the mod, generated code and build output never come from GitHub.

## Test

```sh
./ci.sh
```

Checks the scripts and runs the shader assembler's unit test. The full port
build needs the game files, so CI does not run it.

## License

PolyForm Strict 1.0.0 (see `LICENSE.md`). The files in
`native-port/patches/` modify x86recomp, which is MIT-licensed.
