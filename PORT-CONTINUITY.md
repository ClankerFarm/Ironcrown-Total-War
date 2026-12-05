# Mod for Mac TW — Continuity Log

Read this file first. Keep it current after each meaningful change. It is the
only current handover; do not restore deleted Swift/Feral launcher notes.

Updated: 2026-12-05 14:16 (session 2) — CURRENT STATE, READ FIRST.

PROJECT RENAMED + ON GITHUB (2026-12-05, at the user's request): the project
is now "Mod for Mac TW", folder `Mod-for-Mac-TW/` (was `TESTW-Mac/`), repo
https://github.com/ClankerFarm/Mod-for-Mac-TW (branch `main`, pushed over SSH
as GitHub user jacber01). It follows the ClankerFarm standard: `CLAUDE.md`,
`ci.sh` (script checks + `native-port/tests/shader_asm_test.cpp`),
PolyForm Strict `LICENSE.md` (replaced the old MIT LICENSE), `SECURITY.md`,
`.github/` (CI on macos-15, dependabot, PR template). Renames: executable
`mod_for_mac_tw` (was testw_native), runtime id/data dir
`~/Library/Application Support/mod-for-mac-tw` (moved from testw-native, with
the TESTW mod link and crash reports), runtime env prefix `MOD-FOR-MAC-TW_`
(e.g. `MOD-FOR-MAC-TW_SHOT_EVERY`), our env vars `MFMTW_*` (MFMTW_TRACE,
MFMTW_SHADER_DUMP, MFMTW_RTTI_VTABLE_ROOTS, MFMTW_LIFT_PASSES), C++ namespace
`mfmtw`, CMake target `mfmtw_lifted`. "TESTW" still names the mod itself
(`Play TESTW.command`). Older entries below were rewritten to the new names.
The previous local git history (old Swift launcher) was moved, not deleted,
to `../TESTW-launcher-git-history.git`; the new repo history starts from the
GitHub README commit. Commit identity: Jacob Bergfald
<jacber01@users.noreply.github.com> (repo-local config).

First push: commit 8c012ff on main (fast-forward over the GitHub README
commit 48b463c); GitHub CI (`ci`, macos-15) passed on it. Renamed build
verified locally: full rebuild 138,235 functions, arm64, TESTW smoke run
reached its menu movie with no fatal. Workflow from here: work in this
checkout, `./ci.sh`, commit, push (ask the user first; ClankerFarm rules).

`Update.command` (double-click): `git pull --ff-only` + incremental
`build-native.sh`, prints the new commits; requested via the user's side chat
so they can test changes without re-downloading. Later option (not done): a
prebuilt .app with GitHub Releases delta updates for users without tools.

CURSOR (14:15, user confirmed the pointer works and asked for a fitting
custom cursor that can also leave the window without quitting):
- The game's own cursor files are now the macOS cursor: `src/cursor_files.*`
  decodes .cur/.ani (32/24/8/4/1-bit DIBs, AND masks, .ani rate/seq timing;
  PNG images unsupported) and `src/hle_compat.cpp` replaces LoadImageA
  (upstream behavior + decoding for LR_LOADFROMFILE icons/cursors) and
  SetCursor (SDL color/animated cursor, scaled by window height / the game's
  SM_CYSCREEN, cached per scale; SetCursor(NULL) hides it as on Windows).
  TESTW ships its own bronze arrow (arrow.cur/.ani, pressed.cur,
  enabled.ani, arrow2.ani) and a 12-frame hourglass (sandwatch.ani); all 57
  cursor files (6 TESTW + 51 vanilla) decode. CMake links SDL3::SDL3.
  `native-port/tests/cursor_files_test.cpp` in ci.sh (pass a cursor folder
  as argument to also decode real files locally).
- Pointer is no longer confined at all with `absolute_pointer` (patch 0005
  updated): it can leave the game window for other apps at any time.
- Verified: build, ci.sh, all real files decode, TESTW run with no cursor
  warnings or fatals. NOT yet seen by eye: the cursor over the game (needs
  the user's real pointer over the window).

- build-native.sh: when any patch in native-port/patches is not applied
  (new or updated, e.g. after `git pull`), it resets the managed x86recomp
  checkout to the pin and applies all patches in order (verified with an
  outdated copy). GitHub CI green on 8c012ff, 7a224f6, 7478f00, 301a8c5.

Latest port state: TESTW main menu renders; user reached campaign loading;
last fix (patch 0006, lenient DDS header) awaits the user's next run.

- Last launch (08:42 build, 22,120 functions) stopped at `0118A0A0` from
  `011B85D6` (vtable `01422FF4`); that range plus `013A6CA0..013A6D20` are in
  `lift-roots.tsv` but were never built.
- Strategy change: instead of one vtable per build, the new
  `native-port/scripts/rtti-vtable-roots.py` roots every method of every
  structurally validated MSVC RTTI vtable (locator signature 0, TypeDescriptor
  name `.?A`, valid hierarchy descriptor; slots end at the first non-code or
  string-like DWORD). EXE: 6,506 vtables, 23,482 unique roots (all ~60
  vtable failures in this log are included); MSVCP71: 100 / 264; MSVCR71: 5 / 5;
  granny2: none. `lift-medieval2.sh` applies it to the EXE and each lifted DLL
  (`MFMTW_RTTI_VTABLE_ROOTS=0` disables). Expect a much larger lift/compile.
- RTTI build RESULT: lift 72,575 functions / 3,410,313 instructions, 284
  files (505 MB C++); build took ~2 min on this Mac (8 cores busy), binary
  103 MB arm64. Launch passed all previous vtable failures and stopped at
  `00F18920` from `011B85D6` (`call [edx+4]`, `EDX=013F3FCC`): a vtable with NO
  RTTI locator (bounded by strings/NULL).
- Added `native-port/scripts/pointer-run-roots.py`: roots runs of >= 2 adjacent
  strict function-start pointers in the EXE's `.rdata`/`.data` (6,641 runs,
  27,816 roots, 987 not yet lifted). Validation: 98% of run targets were
  already lifted functions; isolated single pointers only 4%, so excluded.
  Wired into `lift-medieval2.sh` for the EXE only (same env switch).
- Pointer-run build: 74,106 functions / 3,527,170 instructions, arm64, ~2 min.
  Launch passed `013F3FCC` and stopped at `00407CD0` from `01195C8D`
  (`call [ecx+8]`): a functor invoker stored as an immediate into heap objects
  (`mov dword ptr [esi+0x08], 0x407CD0` at 8 sites).
- `discover-loop-callback-roots.py` now also roots every code immediate
  (`push imm`, `mov mem/reg, imm`) that is a strict function start (sampled:
  EH funclets, atexit callbacks, functor invokers). On the 74k lift: 9,588
  sites, 8,012 new roots. It scans the PREVIOUS lift's C++, so each rebuild can
  surface more; rebuild twice when coverage matters.
- `build-native.sh` now re-lifts until discovered roots reach a fixpoint
  (`MFMTW_LIFT_PASSES`, default 6), then compiles once. Code-immediate build:
  83,680 functions, fixpoint after pass 2, ~2 min, arm64.
- MILESTONE: startup now runs the game's own init. Guest log shows
  `system log start, build date: Sep 5 2014`, all `packs/data_0..4.pack` and
  `localized.pack` mounted, warnings that `preferences/player.txt` /
  `keys.dat` are missing (normal on first run). It then reaches
  `CreateWindowExW` (from `f_00F0CFC0`) and the runtime fails
  `SDL_Init: The video driver did not add any displays`. That launch ran in the
  agent's command sandbox (XPC "Connection invalid" errors), which has no
  WindowServer access, so this failure is environmental. NEXT: launch outside
  the sandbox (the user's own Terminal, or an unsandboxed agent command) to
  see the next real failure.
- Unsandboxed launch: D3D9 device created over SDL_GPU/Metal (first a 4x4
  windowed device), `CoCreateInstance({A65B8071-...})` class not available
  (warning only), then FATAL unimplemented `IDirect3DDevice9::GetGammaRamp`
  (return 00FF3C84). Upstream lists but does not implement 32 device methods
  (gamma, lights/materials, state blocks, palettes, patches, ColorFill,
  UpdateSurface, GetRenderTargetData...). Added D3D9 Get/SetGammaRamp to
  `src/hle_compat.cpp` (stored, not applied: brightness has no visual effect).
  Policy: implement further methods only when the game reaches them.
- After the gamma fix the game reached text loading but hit an access
  violation plus an unlifted EH stub (`01208DD6`). ROOT CAUSE: upstream
  `SetEnvironmentVariableA/W` reject names containing '=', but MSVCR71
  `_chdir/_wchdir` set "=C:" after `SetCurrentDirectory` and return -1 on
  failure. The game's chdir wrapper `f_00EFD770` then never restored the cwd,
  so it drifted into `logs\logs\...` (one level per run, persisted in the
  overlay `~/Library/Application Support/mod-for-mac-tw/install`), packs were not
  mounted and text parsing crashed. FIXED by a leading-'=' compatible override
  in `src/hle_compat.cpp` (our registrations override upstream's: the runtime
  dylib's static initializers run first, last writer wins). The drifted overlay
  was renamed (not deleted) to `install.stale-cwd-drift-20261205`.
- `src/main.cpp`: `MFMTW_TRACE=1` enables the runtime import trace (upstream
  never sets `g_trace`); filter with env `MOD-FOR-MAC-TW_TRACE_FILTER=<substr>`
  (hyphenated name, set via `env`). `MOD-FOR-MAC-TW_FILE_LOG=1` logs CreateFile.
- Current (12:32): packs mount, text loads, D3D9 device Reset to 1024x768
  fullscreen, then FATAL unimplemented `d3dx9_30.dll!D3DXAssembleShader`
  (return 00F44842, from f_00F44790 via f_009ED4F0). Trace also lists other
  unimplemented D3DX imports the game has: D3DXCreateTextureFromFileInMemoryEx,
  D3DXCreateCubeTextureFromFileInMemory(Ex), D3DXLoadSurfaceFromMemory,
  D3DXFilterTexture, D3DXCreateRenderToSurface, D3DXSaveTextureToFileA.
- SHADERS: game's only shader path is `D3DXAssembleShader` (vs_1_1 text,
  `data/shaders/new/*.vsh` in `packs/data_2.pack`; 112 of 229 entries are
  LZ-compressed in the pack). New `src/shader_asm.{h,cpp}`: dependency-free
  D3D9 asm -> token assembler (SM1-3 syntax, #define/#ifdef, `vs .1 .1`).
  Offline check: all 105 complete text shaders assemble and pass upstream's
  `recomp::hlsl::TranslateBytecode` (harness in session scratchpad only:
  clang++ shader_asm.cpp + test main, link `librecomp_hlsl.dylib`). In-game:
  152 shaders assembled, 0 failures. `MFMTW_SHADER_DUMP=<dir>` dumps sources.
  D3DXCreateTextureFromFileInMemoryEx / CreateCubeTextureFromFileInMemory
  (9.30) forward to upstream's 9.35 implementations via `CallGuest(ThunkFor)`.
- CURSORS: GetIconInfo (real sizes/hotspots from the EXE's RT_GROUP_CURSOR;
  cursor 107 is 48x48 24bpp hotspot 0,0), GetObjectA (pseudo bitmaps only),
  CreateBitmap, SetDIBits, CreateIconIndirect, DestroyCursor, Set/GetCursor,
  LoadStringA (RT_STRING), D3DXQuaternionRotationMatrix (Wine algorithm) added
  to `src/hle_compat.cpp`. Custom cursor images are NOT displayed (SDL arrow).
- Remaining unimplemented imports on likely single-player paths (from the
  runtime's "has no handler" list): d3dx9_30 CreateCubeTextureFromFileInMemoryEx,
  CreateRenderToSurface, LoadSurfaceFromMemory/FromSurface, FilterTexture,
  SaveTextureToFileA; gdi32 BitBlt; kernel32 GetFileAttributesExA,
  GetThreadLocale, GlobalHandle, IsBadStringPtrA, GetDiskFreeSpaceA (CRT);
  mss32 AIL_* (17, audio); avifil32 (video capture); Steam/wsock32/dbghelp
  (out of scope or debug only). Implement each when the game reaches it.
- UPSTREAM PATCHES: `native-port/patches/x86recomp-*.patch` are applied to
  the pinned checkout by `build-native.sh` (idempotent: skipped when
  `git apply --reverse --check` passes; HEAD stays at the pin). Use a patch
  when the fix needs upstream internals (our overrides cannot call the
  overridden upstream handler). 0001: mss32 `AIL_allocate_3D_sample_handle`
  returns 0 after "Maximum supported samples" (DIG_MIXER_CHANNELS, 64) live
  3D voices; the game's f_00A19370 allocates until 0, so before this it
  looped forever with no frame presented. 0002: D3D9 SetLight/GetLight/
  LightEnable/GetLightEnable/SetMaterial/GetMaterial on gfx::Device's
  fixed-function lighting (D3D7 path already had it).
- `D3DXLoadSurfaceFromSurface` (d3dx9_30) in `src/hle_compat.cpp` via the
  surfaces' GetDesc/LockRect/UnlockRect: same-format copies incl. DXT,
  conversion of R8G8B8/A8R8G8B8/X8R8G8B8/R5G6B5/X1R5G5B5/A1R5G5B5/A4R4G4B4/
  A8/L8/A8L8, 2:1 box, else nearest (warned). Observed: A4R4G4B4 25x22 into
  a 234x276 atlas, and R8G8B8 1024x256 copies.
- Hang diagnosis without frames (watchdog only arms after the first
  Present): run unsandboxed, `sample <pid> 3`, read `f_XXXXXXXX` frames.
  Screenshots/FPS: env `MOD-FOR-MAC-TW_SHOT_EVERY=N`, `MOD-FOR-MAC-TW_SHOT_DIR`,
  `MOD-FOR-MAC-TW_FPS_REPORT=s`. Up to 12:55 NO frame had been presented yet.
- An access violation in f_009689B0 (after R8G8B8 copies failed, before
  that format was added) was dispatched to unlifted EH stub 01208DD6.
  `scripts/eh-funcinfo-roots.py` is now WIRED into `lift-medieval2.sh`
  (inside `append_rtti_vtable_roots`, same env switch). Build with it:
  ~137,500 functions, ~3.5 min, arm64. NEXT: launch this build.
- 13:00-13:10 progress (each verified by launch): EH build passed the AV;
  game init reached campaign data parsing (portraits, traits, ancillaries:
  normal vanilla warnings). Fixed in order:
  * MSVCR71 `_CIfmod` etc. x87 dispatch -> new `scripts/crt-trandisp-roots.py`
    (12 tables, 20 handler roots), wired for every image.
  * SSE "FTZ with a tiny result (not modelled)" at 00EEFF6C -> patch 0003
    (`sse.cpp` ArithLane: FTZ flush with UE|PE when UM masked; DAZ reads
    denormal operands as signed zero). Other SSE paths still fatal on DAZ.
  * `_AIL_file_read@8` (game passes FILE_READ_WITH_SIZE) -> patch 0001 now
    also has AIL_file_read (game file callbacks first, then HostPath),
    AIL_mem_free_lock, AIL_file_type. Patch renamed
    `x86recomp-0001-mss32-voice-limit-file-read.patch`.
  * MSVCR71 copy-routine jump tables -> `scripts/dll-jumptable-roots.py`
    (msvcr71.dll only: 62 sites, 275 roots; on the whole EXE it would add
    15k switch-case roots, so not used there).
  * Same in the EXE's static CRT (011CD677) -> `discover-loop-callback-roots.py`
    now roots tables of `jmp [reg*4+table]` that the lifter emitted as
    `::recomp::Dispatch` (unbounded), not `switch` (100 tables).
  Build: 137,930 functions, ~1-3.5 min. Current stop (13:10): FATAL
  unimplemented `IDirect3DDevice9::GetFrontBufferData` (return 00F12C9B,
  f_00F12C60 <- f_0096FD80). Still no frame presented.
- 13:09 MILESTONE: FIRST FRAMES. After GetFrontBufferData (patch 0002:
  ReadBackFront into an offscreen A8R8G8B8/X8R8G8B8 surface),
  AIL_get_DirectSound_info (null outputs) and the MSS group below, the game
  plays `data/fmv/logos.bik` (391/391 frames) and `data/fmv/faction/
  game_intro.bik` correctly (screenshots verified: Sound Blaster logo, intro
  cavalry scene), ~120 fps at vsync, ~945 MB footprint, no fatal in 90 s.
  MSS group in patch 0001 (now `x86recomp-0001-mss32-audio.patch`):
  AIL_3D_room_type (recorded by set_3D_room_type), AIL_3D_sample_effects_level
  (F32 in st0), AIL_set_3D_rolloff_factor (mixer rolloff, now also the Fast 2D
  listener's; mixer.h/.cpp), doppler/velocity accepted (not modelled), no
  filter providers, AIL_set_digital_driver_processor stub,
  AIL_close_digital_driver. Game's 3D provider is 0x3D0001 Miles Fast 2D.
  Still unimplemented in MSS: AIL_init_stream, AIL_decompress_ADPCM.
- 13:16 MILESTONE: VANILLA MAIN MENU RENDERS (screenshot verified: logo,
  Single Player / Continue Campaign / Multiplayer / Load Game / Options /
  Quit, animated DUMP0000.BIK background). Ran 170 s with no fatal, ~120 fps,
  ~1.28 GB footprint. Last fix: `_AIL_init_stream@16` = AIL_open_stream on a
  caller sample (verified by disassembling the game's real mss32.dll with
  /opt/homebrew/opt/llvm@22/bin/llvm-objdump; args dig, S, filename, mem),
  delegated to upstream AIL_open_stream (patch 0001). FFmpeg logs
  "[mp3float] Header missing" twice when menu music opens (unverified whether
  audible). No input was sent: menu interaction is the user's to test.
- 13:20 MILESTONE: TESTW MAIN MENU RENDERS (screenshot verified: "Total
  War: The Elder Scrolls" menu over the Tamriel map). TESTW's own
  `logos.bik`, 1440x1080 `game_intro.bik` (3735/3735 frames) and menu
  `DUMP0000.BIK` played; ~115 fps; ~1.1-1.5 GB; 170 s with no fatal.
  HOW TESTW IS LAUNCHED: its bat runs `kingdoms.exe @mods\The_Elder_Scrolls\
  The_Elder_Scrolls.cfg`, but this Steam install has no kingdoms.exe (the
  2014 Steam medieval2.exe includes Kingdoms), so pass the cfg to medieval2:
    ./native-port/out/build/port/mod_for_mac_tw "../Medieval II Total War" \
      "@mods/The_Elder_Scrolls/The_Elder_Scrolls.cfg"
  The mod must appear at `<game>/mods/The_Elder_Scrolls`. Done WITHOUT
  touching the game install: symlink in the runtime overlay
  `~/Library/Application Support/mod-for-mac-tw/install/mods/The_Elder_Scrolls`
  -> `../The_Elder_Scrolls` (created 13:17). Game writes under the mod
  folder (saves) go through it into the real TESTW folder, as on Windows.
  NOT YET VERIFIED: starting a campaign/battle (needs interactive input:
  the user's job), 4GB/LAA memory headroom for TESTW, MP3 "Header missing"
  warnings (6x with TESTW menu music), cursor images (SDL arrow shown).
- User launcher: `Mod-for-Mac-TW/Play TESTW.command` (double-click in Finder).
  It recreates the overlay mod symlink if missing, runs the TESTW command
  above and tees output to `native-port/out/latest-launch.log`. Double-clicking
  `mod_for_mac_tw` itself only prints usage (needs the arguments).
- 13:30-13:45 user test (TESTW, via Terminal): intro skip works (keyboard),
  menu shows; USER REPORTS THE MOUSE DOES NOT WORK (major; investigating).
  Fixed since: (a) quitting crashed in MSVCR71 sprintf %e/%f/%g
  (`_cfltcvt_tab` -> 7C372E4F): discover script now also takes the lifted
  DLL PEs and roots code immediates in their lifted code (build-native.sh
  and lift-medieval2.sh pass them); (b) thousands of
  "GetLocaleInfoA(0, 22)" warnings: 0x22 is LOCALE_ILDATE; patch 0004 adds
  en-US date/time locale types 0x1D-0x4F; (c) quit then hit atexit thunk
  012E654A (`mov ecx, obj; jmp dtor`, packed): immediates matching
  `B8/B9 imm32 E9 rel32` now count as function starts. Quit test via
  `osascript -e 'tell application "mod_for_mac_tw" to quit'` (sends the same
  WM_CLOSE as Cmd+Q) is flaky: works only sometimes; last run inconclusive.
- 13:50 MOUSE: user says input works but the cursor is INVISIBLE. Cause:
  game calls ClipCursor(rect) and runs "fullscreen" (exclusive mode); the
  runtime then switches SDL to relative mode (hidden host pointer, virtual
  cursor). Game uses Win32 for the mouse (GetCursorPos ~100/s, no
  SetCursorPos re-centring; its only DirectInput device is the keyboard:
  GetDeviceState size 0x100, coop 0x16) and the system cursor (LoadImageA
  LR_LOADFROMFILE data/cursors/*.cur|.ani -> handles 0x3xxxx, SetCursor,
  sometimes SetCursor(0)). FIX (patch 0005 + src/main.cpp):
  `GameConfig::absolute_pointer` (new, set true): SetRelativeMouse becomes
  SDL_SetWindowMouseGrab (pointer confined, stays visible) and motion maps
  the host pointer to client coords even when clipped/exclusive. Built; NOT
  yet confirmed by the user. The visible cursor is the macOS arrow; the
  game's own cursor images are still not loaded (next improvement: parse
  .cur/.ani in LoadImageA -> SDL_CreateColorCursor, SetCursor -> SDL).
  Scripted-click test (TEST_INPUT `pointer` uses WINDOW coords: display is
  1512x982 pt, 1024x768 fitted -> scale 1.2786, x0 ~101) did not open
  Single Player; unclear if coords or background-window focus. Rely on the
  user's test.
- Exit crash in MSVCR71 doexit _initterm (7C34F5F8): lift-roots.tsv now
  roots [7C38CC94,7C38CCA4) and [7C38CC88,7C38CC90). Built, not re-tested.
- 14:00 user test 2 (TESTW): got past the menu into campaign/battle loading
  (hundreds of DDS loads; "DXT texture with 1 of N mip levels: using 1"
  warnings are upstream noise: files hold fewer mips than the header says),
  then FATAL "texture from memory: bad DDS header size (32896 bytes)" from
  f_00F13D90 <- f_008FED30. Upstream required dwSize == 124; D3DX9 reads the
  fixed header regardless (mod-tool DDS files). Patch 0006
  (`x86recomp-0006-d3dx9-lenient-dds-header.patch`) accepts any dwSize and
  warns once with the value. Built; awaiting user's next run. User has not
  yet said whether the pointer is visible with patch 0005.
- NEXT (agent): when the user reports the next crash, read the crash report
  (`~/Library/Application Support/mod-for-mac-tw/crashes/`) and continue the
  same loop: find the unimplemented import / unlifted target, fix it at the
  right layer (structural root scanner > local HLE in src/hle_compat.cpp >
  upstream patch in native-port/patches), rebuild, relaunch.
- Screenshot helper: BMPs from SHOT_DIR converted to PNG with a small Python
  BMP->PNG snippet (sips cannot write in the sandbox).
- (older) `scripts/eh-funcinfo-roots.py` (C++ EH stubs + unwind/catch funclets
  from validated FuncInfo; EXE 58,159 roots, MSVCP71 931) is now wired
  into the lift (see above).
- Agent launch helper: copy of the 90 s launch loop lives in the session
  scratchpad only; the command is simply the binary + game dir with output to
  `native-port/out/latest-launch.log`, killed after 90 s. Must run
  unsandboxed to get a display.

## Goal

Build a native Apple silicon port of the user's Windows *Medieval II: Total
War* install that runs TESTW without Steam at play time. A user-facing `.app`
and builder are later phases. Never call the port working until it reaches
TESTW gameplay on the user's Mac.

Single-player only. Multiplayer and Steam networking are explicitly out of
scope and are not release blockers.

120 FPS is an unverified performance aspiration. Upscaling is explicitly
deferred until the unmodified game startup and gameplay path work.

## Workspace and safety

- Repo: `Mod-for-Mac-TW/` (this directory).
- Windows game: `../Medieval II Total War/`; preserve user files.
- TESTW mod: `../The_Elder_Scrolls/`; preserve game/mod data. On 2026-12-05,
  the obsolete nested `TESTW-Mac-Launcher/` project and `TESTW Launcher.app`
  were removed at the user's request. Actual mod assets remain intact.
- The old Swift/Feral launcher project, its build caches, and the workspace's
  old `TESTW for Mac.app` were removed at the user's request. The native C++
  port is now the only active launcher/runtime work.
- Preserve all unrelated working-tree changes. Never add game/mod files,
  generated lifted C++, or build output to Git.

## Build and current launch

Build from this repo with:

```sh
native-port/scripts/build-native.sh
```

Current executable: `native-port/out/build/port/mod_for_mac_tw`

It requires the game directory as argument. Double-clicking the binary alone
prints usage and exits normally. User's first attempt did exactly that; the
game was not started or crashed. It printed `Usage: mod_for_mac_tw <Medieval II
install folder> [game arguments...]`. Correct command from this repo:

```sh
./native-port/out/build/port/mod_for_mac_tw "../Medieval II Total War"
```

The native binary has been run with the Windows game directory. It has not yet
reached the game window; startup is progressing through CRT DLL initialization.
The user explicitly authorized command-line build and launch diagnostics for
this task. Interactive gameplay and visual verification remain for the user.

First user launch (2026-12-05) used the correct command and failed during
runtime initialization with:
`FATAL: msvcp71.dll at 7C3A0000: its entry point 7C3A2DB0 is not lifted`.
The runtime invokes each lifted DLL's entry point as `DllMain`. `--only` replaces
the lifter's default roots, and the script included DLL exports but omitted
their PE entry points. Fixed by adding each selected DLL's `pe_info.txt` entry
VA to the lift roots. Confirmed `f_7C3A2DB0`, `f_7C34229F`, and `f_5003B260`
are now present in generated code and the dispatch table; rebuilt successfully.
The reported crash log was
`~/Library/Application Support/mod-for-mac-tw/crashes/crash-1796429815-19318.txt`.
The user then reported `FATAL: indirect branch to unlifted address 7C341FE7
from 7C341DB0`. PE inspection showed the address is a valid non-exported
MSVCR71 callback; it was added to `native-port/lift-roots.tsv`. Subsequent
traces exposed all non-null callbacks in MSVCR71's `.data` initializer ranges
`7C38B000..7C38B008` and `7C38B00C..7C38B024`; their function roots are also
listed there. Rebuilds succeeded and the runtime advanced into MSVCP71 startup.

Latest launch (2026-12-05) failed in the MSVCR71 `_initterm` helper, now calling
MSVCP71 target `7C3CD949` (guest EIP `7C341CD4`, `esi=7C413004`). Inspected
MSVCP71's `f_7C3A18F3`: it invokes `_initterm` over `[7C413000, 7C4130D8)`. The
first entry at `7C413000` is null; the next 53 entries through `7C4130D4` are
non-null pointers, all inside MSVCP71 `.text`. Added all 53 targets to
`native-port/lift-roots.tsv`; the next build should cover the whole observed
initializer table instead of stopping at each omitted callback.

The rebuild with those roots succeeded (16,043 functions / 998,990
instructions). The next command-line launch passed the MSVCP71 initializer
table, then failed at `FATAL: indirect branch to unlifted address 7C343003 from
7C342F16`. Trace enters MSVCR71's `f_7C342EBB`, an optimized memcpy/memmove
routine. Its bounded computed-goto tables are at `7C342FA0` (8 targets),
`7C342F1C` (valid indices 1..3), and `7C34300C` (4 targets; the short-length
path indexes these via negative offsets from `7C34301C`). Parsed all reachable
table entries from the exact MSVCR71 PE and added the 15 unique `.text` targets
to `native-port/lift-roots.tsv`. This is verified table coverage, not a guess
that the full MSVCR71 image is needed. The next build included these roots and
the launch passed this computed-goto path.

That launch next failed at `FATAL: indirect branch to unlifted address
011D47F8 from 7C341CD4`, entering `medieval2.exe`'s CRT startup. The main EXE
calls imported MSVCR71 `_initterm` over `[015FDADC, 015FDAE4)` (one callback,
`011D47F8`) and `[015FA000, 015FDAD8)` (3,766 DWORDs, 11 null and 3,755 unique
non-null code pointers). Added both observed ranges to `lift-roots.tsv` and
implemented `pe-callback-roots.py` to validate the table and extract only
non-null pointers in file-backed executable PE sections. `lift-medieval2.sh`
now applies those dynamic roots to the EXE as well as explicit DLL roots. Both
ranges validate against the user's exact EXE. The first rebuild attempt stopped
before lifting because `ONLY_ROOTS` was initialized too late under `set -u`;
initialization was moved before root scanning and the full build then succeeded.
The resulting executable contains `f_011D47F8` and is arm64.

That build reported 20,513 functions / 1,050,934 instructions. Launch then
passed `011D47F8` and entered the large EXE initializer array. Callback
`012DAA10` at table slot `015FA054` reached MSVCR71 target `7C35159B`, failing
at `7C3425A4` (the indirect callback call in `f_7C342550`). PE data confirms
`7C35159B` is the callback stored at `7C380B70` in MSVCR71's locale startup
record rooted at `7C380B68`. Added this verified non-exported callback to
`lift-roots.tsv`. The 20,514-function rebuild generated it and remained arm64.
Launch passed that callback, then failed at `FATAL: indirect branch to unlifted
address 008DCC10 from 011D3CF8`. The callback is passed as an immediate by
`00F16660` to the generic strided callback loop in `011D3CD4`; `008DCC10` is a
valid main-EXE `.text` address. Added it as an EXE root. The fatal was followed
by a host SIGSEGV in the runtime's fault-report path; treat that as secondary
until it recurs after guest startup errors are resolved. No game window opened.

The next rebuild added `008DCC10` and succeeded at 20,515 functions / 1,050,947
instructions; `file` and `lipo` confirmed arm64. Launch passed the callback and
then stopped at `FATAL: indirect branch to unlifted address 00417590 from
00418805`. `f_004187B0` constructs an object with vtable `012E973C` and calls
slot `+0x08`; that entry resolves to `00417590`, a main-EXE `.text` address.

The rebuild with `00417590` succeeded (20,516 functions / 1,050,962
instructions, arm64). Launch passed that virtual call, then stopped at
`FATAL: indirect branch to unlifted address 00417650 from 0041882E`. This is
slot `+0x00` of the same vtable, called as the object's virtual destructor.
Added `00417650`; the following build included it and launch passed both
virtual calls. No game window.

The rebuild including `00417650` succeeded at 20,518 functions / 1,050,975
instructions and remained arm64. Launch passed both virtual calls, then failed
at `FATAL: indirect branch to unlifted address 7C34FA3E from 7C34FA37` inside
MSVCR71 locale classification. `f_7C34F9B2` bounds the unsigned switch index to
0..7 before jumping through table `[7C35018C, 7C3501AC)`. Parsed all eight
targets from the exact DLL PE, confirmed they are in `.text`, and added all to
`lift-roots.tsv`.

The build with all eight locale targets succeeded (20,529 functions /
1,051,870 instructions, arm64). Launch passed locale classification and next
failed at `FATAL: indirect branch to unlifted address 00F18600 from 00F18AA7`.
`f_00F18A50` constructs an object whose vtable is `013F3FB0`; slot `+0x08` is
`00F18600` and slot `+0x00` (called as its destructor) is `00F18630`. Both are
main-EXE `.text` targets and are now recorded as roots. This is a confirmed
resource-construction path. The next arm64 build included both roots and
reported 20,532 functions / 1,051,898 instructions. Its launch passed them and
failed at `FATAL: indirect branch to unlifted address 0041E740 from 0119B121`.
The call is `call [edx+4]` in `f_0119B040`; `f_00419350` sets the object's
vtable to `012E98C0`, and the exact EXE `.rdata` slot at `012E98C4` contains
`0041E740`. The next launch stopped at `7C342AD3` from `7C3429E9`, an MSVCR71
short-copy switch. Its `ecx < 8` path indexes the eight-DWORD table
`[7C342A70, 7C342A90)`; every entry is executable `.text` and is extracted by
the configured table parser. A rebuild succeeded (20,559 functions /
1,052,920 instructions, arm64); startup passed that table and reached
`7C342AD3`, whose `edx`-indexed dispatch uses four-DWORD table
`[7C342ADC, 7C342AEC)`. Its values begin `7C342AEC`, `7C342AF3`, `7C342AFE`,
`7C342B0F`; `edx` is masked to 0..3. The second table was added. The next
rebuild succeeded (20,563 functions / 1,052,952 instructions, arm64); startup
passed both tables, then failed at `004193C0` from `0041E852`. The instruction
is `call [edx]` in `f_0041E740`; PE data confirms vtable slot `012E98C0` is
`004193C0`. This destructor target was rooted and rebuilt (20,565 functions /
1,052,985 instructions, arm64). Startup passed it and reached `01193B31`, which
loads a call target from `[eax+4]` with `eax=013A6D84`. The exact EXE `.rdata`
DWORD at `013A6D88` is `00C775C0`, a `.text` address. That root rebuilt
successfully (20,568 functions / 1,053,131 instructions, arm64); startup passed
it and failed at `00C6F930` from `00C776DA`. This is slot `+0x00` in the same
data table at `013A6D84`; both entries are executable `.text` addresses. That
table was configured as the exact two-DWORD PE range. Startup passed both
entries and failed at `00F194E0` from `01193B31`. Here `eax=013F3FF4`, so the
call reads `013F3FF8`; PE data confirms `00F194E0`. The preceding DWORD at
`013F3FF4` is `00F18B90`; string bytes begin at `013F3FFC`. Both are valid
`.text` pointers and the exact table range is now configured. Earlier, `013F3FFC`
was correctly recorded as a pushed argument in a different dispatch; it is
also the first byte after this two-entry table. The next build succeeded
(20,575 functions / 1,053,342 instructions, arm64); startup passed both
callback methods and failed at `0041F410` from `01193AF1`. Here `eax=012E9840`;
EXE `.rdata` holds `004189C0` at `012E9840` and `0041F410` at `012E9844`, followed
by non-code metadata at `012E9848`. Startup passed that pair and then failed at
`0041D2C0` from `01193AF1`. Here `eax=012E989C`, and `.rdata` has pair
`00419120`, `0041D2C0` followed by metadata `01489CF4`. In `f_00F19350`, five
calls to `f_01193AE0` occur at `00F1949A`, `00F194A1`, `00F194A8`, `00F194AF`,
and `00F194B6`; the first pair starts at `012E9840`, the second at `012E989C`,
and the next three contiguous pair records start at `012E98A8`, `012E98B4`, and
`012E98C0`. All pairs are now configured as exact two-DWORD roots; the already
explicit `0041E740` and `004193C0` roots were consolidated into the `012E98C0`
range. The next build succeeded (20,595 functions / 1,054,048 instructions,
arm64); startup passed the five method pairs and reached `00F44C60`, which
`f_012DAC10` pushes along with `00F44CB0` before calling the strided loop at
`011D3CD4`. Both exact `.text` callback targets are now roots. The runtime's
guest-fatal report was followed by a host SIGSEGV in its fault-report path;
the guest error is primary, matching the earlier secondary reporter crash.
No game window. The next build succeeded (20,597 functions / 1,054,087
instructions, arm64); startup passed both `f_012DAC10` callbacks and reached
`00F46850`, which `f_012DAC90` pushes together with `00F45B80` before calling
`011D3CD4`. Both are verified `.text` callback arguments and are now roots.
This launch produced a guest-fatal report without the secondary host reporter
SIGSEGV. The following build succeeded (20,599 functions / 1,054,134
instructions, arm64); startup passed callback `00F46850` and entered its nested
loop at `00F4687F`, where `011D3CD4` calls `00F45870`. That observed callback
is now rooted. The outer callback `00F45B80` remains rooted for the next step.
The next build succeeded (20,600 functions / 1,054,142 instructions, arm64);
startup passed `00F45870`, then failed at `00417530` from `00418735` inside
`f_004186E0`. The call is `call [edx+8]` with `edx=012E972C`; exact `.rdata`
contains three `.text` methods (`00417620`, `00417520`, `00417530`) followed by
RTTI at `012E9738`. Adjacent groups at `012E973C` and `012E974C` have the same
three-method-plus-RTTI layout and include prior roots `00417650` and `00417590`.
All three exact code spans are now configured; the two older individual roots
were consolidated into their table range. The next build succeeded (20,609
functions / 1,054,204 instructions, arm64); startup passed these tables and
failed at `0041ED80` from `01193AF1`. This is the ninth and final
`f_01193AE0` call in `f_00425890`, at `00425A1C`. Runtime state gives
`eax=012E98CC`; `.rdata` contains `004194A0`, `0041ED80`, then RTTI pointer
`01489E34`. The exact two-method range is now configured. The next build
succeeded (20,614 functions / 1,054,379 instructions, arm64); startup passed
the pair and failed at `007E9910` from `00401032`. `f_00401010` calls the
function pointer passed by `f_007EB540`: that helper passes immediate
`007E9910` into a two-item, 12-byte-stride reset loop, repeated 32 times from
`f_012C35D0`. PE bytes at `007E9910` are executable `.text`; the exact callback
is now rooted. The next arm64 build succeeded at 20,615 functions / 1,054,385
instructions. Startup passed `007E9910`, then failed at `0080D6C0` from
`00401032`. `f_0080E180` passes `0080D6C0` as an immediate to
`f_00401010`, processing 15 entries with 0x28-byte stride; startup reaches
this from `f_012C3790` via `f_0080E440`. The exact EXE address is file-backed
`.text` (starts `8B C1 33 C9 ...`). Added it as a verified callback root.
The next arm64 build succeeded at 20,616 functions / 1,054,398 instructions.
Startup passed `0080D6C0` and failed at `0080D6F0` from `00401032`; `f_0080E100`
passes this immediate callback to `f_00401010` with a 0x30-byte stride. Its
exact address is also file-backed `.text` (starts `8B C1 33 C9 ...`) and is
now rooted. The guest fatal triggered the runtime's secondary host SIGSEGV
while formatting the crash; no game window opened. The following arm64 build
succeeded at 20,617 functions / 1,054,414 instructions. Startup passed both
`0080D6C0` and `0080D6F0`, then failed at `00830250` from `011D3CF8` in the
shared `f_011D3CD4` loop. `f_008305F0` passes `00830250` as its callback and
`008302C0` as the cleanup callback, with two items and 0x5C-byte stride, during
`f_012C3DF0`. Both exact targets are executable `.text` in the user's EXE and
are now rooted. The next arm64 build succeeded at 20,619 functions / 1,054,435
instructions. Startup passed `00830250` and failed at nested callback
`0082FA20` from `011D3CF8`; `f_00830250` passes it with cleanup callback
`00830230` to a ten-item, eight-byte-stride `f_011D3CD4` loop. Both exact
targets are file-backed executable `.text` and are now rooted. The next arm64
build succeeded at 20,621 functions / 1,054,451 instructions. Startup passed
`0082FA20` and failed at `0089E7E0` from `011D3CF8`; `f_0089EE70` passes it
along with cleanup callback `0089E710` to a 100-item, 0x18-byte-stride loop.
Both exact targets are file-backed executable `.text` and are now rooted. The
next arm64 build succeeded at 20,623 functions / 1,054,481 instructions.
Startup passed `0089E7E0` and failed at `0089F520` from `011D3CF8`;
`f_0089FF70` passes it with cleanup callback `0089F430` to a 100-item,
0x34-byte-stride loop. Both exact targets are executable `.text` and are now
rooted. The next arm64 build succeeded at 20,625 functions / 1,054,518
instructions. Startup passed `0089F520` and failed at `00808E50` from
`011D3CF8`; `f_008A0F20` passes it with cleanup callback `00807B00` to a
100-item, 0x44-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,627 functions /
1,054,534 instructions. Startup passed `00808E50` and failed at `008A1650`
from `011D3CF8`; `f_008A1680` passes it with cleanup callback `008A1490` to a
ten-item, 0x2C-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,629 functions /
1,054,573 instructions. Startup passed `008A1650` and failed at `00404880`
from `011D3CF8`; `f_008ABC00` passes it with cleanup callback `00D45D40` to an
eight-item, 0x40-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,630 functions /
1,054,577 instructions. Startup passed `00404880` and failed at `008B6BD0`
from `011D3CF8`; `f_008B6D60` passes it with cleanup callback `008B6CF0` to a
12-item, 0x784-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,632 functions /
1,054,679 instructions. Startup passed `008B6BD0` and failed at nested
callback `008B6530` from `011D3CF8`; `f_008B6BD0` passes it with cleanup
callback `008B6580` to a 31-item, 0x38-byte-stride loop. Both exact targets
are executable `.text` and are now rooted. The next arm64 build succeeded at
20,635 functions / 1,054,777 instructions. Startup passed `008B6530`, then
failed at `008B6690` from `011D3CF8` in sibling constructor `f_008B6DA0`.
It passes cleanup callback `008B66F0` to a seven-item, 0x14C-byte-stride
loop. Both exact targets are executable `.text` and are now rooted. No game
window. The next arm64 build succeeded at 20,637 functions / 1,054,827
instructions. Startup passed `008B6690` and failed at nested callback
`008B4550` from `011D3CF8`; `f_008B6690` passes it with cleanup callback
`008B4570` to a nine-item, 0x24-byte-stride loop. Both exact targets are
executable `.text` and are now rooted. The next arm64 build succeeded at
20,639 functions / 1,054,844 instructions. Startup passed `008B4550` and
failed at nested callback `008B3860` from `011D3CF8`; `f_008B4550` passes it
with cleanup callback `008B3890` to a three-item, 0x0C-byte-stride loop. Both
exact targets are executable `.text` and are now rooted. The next arm64 build
succeeded at 20,641 functions / 1,054,861 instructions. Startup passed
`008B3860` and failed at `008CE970` from `011D3CF8`; `f_008CEC70` passes it
with cleanup callback `008CE6C0` to a 128-item, 0x75C-byte-stride loop. Both
exact targets are executable `.text` and are now rooted. The next arm64 build
succeeded at 20,663 functions / 1,055,939 instructions. Startup passed
`008CE970`'s outer 128-item constructor and entered its first nested loop,
failing at `006EB390` from `011D3CF8`. `f_008CE970` also passes a second pair
(`008CA200`/`008CA280`) to a separate three-item, 0xCC-byte-stride loop. All
four callbacks are executable `.text` and are now rooted. The next arm64 build
succeeded at 20,681 functions / 1,056,569 instructions. Startup passed both
nested loops under `f_008CE970`, then failed at `008CEBC0` from `011D3CF8`;
`f_008CF090` passes it with cleanup callback `008CE7A0` to a four-item,
0xCC-byte-stride loop. Both exact targets are executable `.text` and are now
rooted. The guest fatal again triggered a secondary SIGSEGV in fault reporting.
The next arm64 build succeeded at 20,683 functions / 1,056,577 instructions.
Startup passed `008CEBC0` and failed at `008D00C0` from `011D3CF8`;
`f_008D0B20` passes it with cleanup callback `008CF8D0` to a 223-item,
0x12C-byte-stride loop. Both exact targets are executable `.text` and are now
rooted. The next arm64 build succeeded at 20,685 functions / 1,056,625
instructions. Startup passed `008D00C0` and failed at `008D8940` from
`011D3CF8`; `f_008D8A00` passes it with cleanup callback `008D8850` to a
200-item, 0x54-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,689 functions /
1,056,721 instructions. Startup passed `008D8940` and failed at `008DBD20`
from `011D3CF8`; `f_008DC050` passes it with cleanup callback `008DA590` to a
100-item, 0x138-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The guest fatal again triggered a secondary fault-report
SIGSEGV. The next arm64 build succeeded at 20,692 functions / 1,056,839
instructions. Startup passed `008DBD20` and failed at `008DD490` from
`011D3CF8`; `f_008DD5F0` passes it with cleanup callback `008DD4B0` to a
three-item, 0x26C-byte-stride loop. Both exact targets are executable `.text`
and are now rooted. The next arm64 build succeeded at 20,694 functions /
1,056,856 instructions. Startup passed `008DD490` and failed at nested
callback `008DCC60` from `011D3CF8`; `f_008DD490` passes it with cleanup
callback `008DCCB0` to a 31-item, 0x14-byte-stride loop. Both exact targets
are executable `.text` and are now rooted. The next arm64 build succeeded at
20,696 functions / 1,056,921 instructions. Startup passed `008DCC60` and
failed at `008E3CD0` from `011D3CF8`; `f_008E3D00` passes it with cleanup
callback `008E3C40` to a 28-item, 0x2C-byte-stride loop. Both exact targets
are executable `.text` and are now rooted. The next arm64 build succeeded at
20,699 functions / 1,056,975 instructions. Startup passed `008E3CD0` and
failed at `008E6FE0` from `011D3CF8`; `f_008E7C70` passes it with cleanup
callback `008E6F60` to a 100-item, 0x0C-byte-stride loop. Both exact targets
are executable `.text` and are now rooted. The next arm64 build succeeded at
20,701 functions / 1,056,982 instructions. Startup passed `008E6FE0`, then
failed at `008E80C0` from `00401032`; `f_012CA350` passes it to
`f_00401010` for four items at eight-byte stride and repeats the loop seven
times. The exact target is executable `.text` and is now rooted. This helper
has no separate cleanup argument. The next arm64 build succeeded at 20,702
functions / 1,056,995 instructions. Startup passed `008E80C0`, then failed at
`008E8730` from `011D3CF8`; `f_008E87E0` passes it with cleanup callback
`008E86A0` to a 14-item, 0x24-byte-stride loop. Both exact targets are
executable `.text` and are now rooted. The next arm64 build succeeded at
20,704 functions / 1,057,030 instructions. Startup passed `008E8730` and
failed at `008EF720` from `011D3CF8`; `f_008EFBD0` passes it with cleanup
callback `008EF480` to a 500-item, 0x3E4-byte-stride loop. Both exact targets
are executable `.text` and are now rooted. The next arm64 build succeeded at
20,715 functions / 1,057,591 instructions. Startup passed `008EF720` and
failed at nested callback `007382E0` from `011D3CF8`; `f_008EF720` passes it
with cleanup callback `00735590` to a three-item, 0x14-byte-stride loop. Both
exact targets are executable `.text` and are now rooted. The next arm64 build
succeeded at 20,716 functions / 1,057,599 instructions. Startup passed
`007382E0` and failed at `008FCB90` from `011D3CF8`; `f_008FCE30` passes it
with cleanup callback `008FCC90` to a two-item, 0x6C-byte-stride loop. Both
exact targets are executable `.text` and are now rooted. No game window.
The next arm64 builds succeeded sequentially at 20,718 / 1,057,783,
20,721 / 1,057,871, 20,723 / 1,057,888, 20,725 / 1,057,908,
20,727 / 1,057,943, 20,730 / 1,058,092, 20,735 / 1,058,188,
20,737 / 1,058,200, and 20,895 / 1,062,030 functions / instructions. Each
launch passed the latest rooted pairs and advanced through these verified
normal/cleanup loops: 009FADA0/009FC680 (500 x 0x24), 00A01C40/00A00730
(255 x 0x28), 00A01C00/00A00740 (255 x 0x234), 00A054C0/00A05400
(256 x 0x28), 00A0AD20/00A0ACB0 (80 x 0x670), 00A076A0/00A07290
(2 x 0x34), 00A095D0/00A09630 (16 x 0x5C), 00A10220/00A11380
(4 x 0x10), and 00A39590/00A3B4A0 (313 x 8). Callback pairs came from
f_009FCBB0, f_00A01C70, f_00A01C90, f_00A06D20, f_00A0B4E0,
f_00A0AD20, f_00A12740, and f_00A5F020. All targets were file-backed
executable .text in the exact EXE. The 20,895-function build used an automatic
scan of the previous generated call graph: 167 strided-loop callsites, 166
literal pairs, 208 unique roots; one dynamic callsite was skipped. Startup
then reached steam_api.dll!SteamAPI_RegisterCallback from game code (return
00EADE27, callback object 02C3626C, callback ID 0x1F9). Offline registration
and call-result registration HLEs now accept these calls; RunCallbacks
deliberately dispatches no fabricated events. The following build scanned 183
loop callsites (182 literal pairs, 230 unique roots), succeeded at 20,919 /
1,062,614, and passed the Steam call. It then failed at guest callsite
0042D4E4, which reads function pointer 00F0E2E0 from initialized data slot
01655944; adjacent slot 01655948 contains 00F0E340. Both targets are in
file-backed executable .text and are now rooted. The next build scanned 187
strided-loop callsites (186 literal pairs, 642 unique callback/indirect roots),
succeeded at 21,429 functions / 1,093,731 instructions, and passed Steam
registration plus the initial 00F0E2E0 timer call. It next failed at the same
indirect call site with 00F0E240 in 01655944. Lifted f_00F0E2E0 shows it calls
QueryPerformanceFrequency/Counter, then writes 00F0E240/00F0E290 on success or
00F0E200/00F0E210 on fallback. All four values are executable code. The root scanner recognizes literal code addresses stored to absolute
globals; it found ten such stores and 654 unique roots in the preceding lift.
The next arm64 build succeeded at 21,442 functions / 1,093,847 instructions.
Startup passed the timer pointer dispatch and failed at 00AC95A0 from 00401032.
f_00ADA5C0 passes this callback to f_00401010 for 16 items at 0x0C-byte stride
and repeats that loop 30 times. The target is file-backed executable .text and
is now rooted. No game window.

The automatic callback scan then found 217 strided-loop callsites, 214 literal
pairs, 7,875 static indirect targets, 72 simple-loop calls, 10 absolute code
pointer stores, and 692 unique roots. The full arm64 lift succeeded at 21,476
functions / 1,094,056 instructions. Startup passed callback 00AC95A0, then
failed when MSVCR71 `_initterm` tried to call `50746547` (`GetP`) at slot
7C37F65C. Temporary generated-code tracing established the exact corruption:
game initializer 012CF160 calls 00ADED70, which calls constructor 00EB0DC0;
its child constructors register Steam listeners through the HLE. Default HLE
cleanup is stdcall, but these Steam exports are cdecl and their lifted callers
explicitly remove the arguments. The double cleanup advanced the guest stack
and clobbered ESI, so `_initterm` walked an MSVCR string table as callback
pointers. The HLE source now marks all four callback/call-result registration
shims `recomp::hle::kCdecl`. A clean rebuild at 21,476 functions / 1,094,056
instructions succeeded, remained arm64, and passed the corrupted CRT
initializer. The critical-section warning did not recur. Startup then failed
at `0041AD40` from `00D36A4A`; that instruction calls `[vtable 012E9944 + 8]`.
`pe-callback-roots.py` confirms the exact EXE slot `012E994C` contains
`0041AD40`, a file-backed executable target. It was added to `lift-roots.tsv`;
the next build succeeded at 21,477 functions / 1,094,087 instructions, arm64.
Startup passed it and then called `0041ADA0` at `00D36A75` through vtable slot
`012E9944` (the earlier `0041AD40` call used slot `012E994C`). The exact EXE
table range confirms `012E9944` contains `0041ADA0`, a file-backed executable
target. The next build succeeded at 21,479 functions / 1,094,116 instructions,
arm64. Startup passed `0041ADA0`, then failed at `00420070` from `01193B31`
(`call [eax+4]`, with vtable `012E9858`). The exact EXE slot `012E985C`
contains `00420070`, a file-backed executable target, confirmed by
`pe-callback-roots.py`; it is now in `lift-roots.tsv`. The next build succeeded
at 21,482 functions / 1,094,261 instructions, arm64. Startup passed
`00420070`, then failed at `00418B80` from `0042018A`, another call through
vtable `012E9858`. Its exact slot contains `00418B80`, confirmed by the same PE
table validator, and is now rooted. The critical-section warning still does
not recur. The next clean build succeeded at 21,484 functions / 1,094,294
instructions, arm64. Startup passed `00418B80`, then failed at `00FFC030` from
`01193B31` (`call [eax+4]`, with vtable `014188E8`). `pe-callback-roots.py`
confirms the exact EXE `.rdata` slot `014188EC` contains the file-backed
executable target `00FFC030`; it is now in `lift-roots.tsv`. No game window.
The next clean build succeeded at 21,488 functions / 1,094,462 instructions,
arm64. Startup passed `00FFC030` and failed at `00FFBA20` from `00FFC14A`
(`call [edx]`, with vtable `014188E8`). `pe-callback-roots.py` confirms the
exact EXE `.rdata` slot `014188E8` contains the file-backed executable target
`00FFBA20`; it is now rooted. No game window.
The next clean build succeeded at 21,490 functions / 1,094,495 instructions,
arm64. Startup passed `00FFBA20`, then failed at `00FF4EA0` from
`011C5C8C` (`call [eax]`). The exact EXE `.rdata` slot `01419AFC` contains
`00FF4EA0`, confirmed by `pe-callback-roots.py`; it is now in `lift-roots.tsv`.
No game window. The next clean build succeeded at 21,491 functions / 1,094,511
instructions, arm64. Startup passed `00FF4EA0`, then failed at `010154D0` from
`00FF4EA9` (`call [eax+0x10]`, with vtable `01419AE4`). The exact `.rdata` slot
`01419AF4` contains `010154D0`, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window. The next clean build succeeded at 21,493 functions /
1,094,866 instructions, arm64. Startup passed `010154D0`, then failed at
`01015530` from `00FF4EB1` (`call [edx+0x10]`, vtable `01419AFC`). Exact EXE
`.rdata` slot `01419B0C` contains the executable target, confirmed by
`pe-callback-roots.py`; it is now rooted. No game window. The next clean build
succeeded at 21,494 functions / 1,094,868 instructions, arm64. Startup passed
`01015530`, then failed at `01015850` from `00FF4EB1` (`call [edx+0x10]`,
vtable `01419B14`). Exact EXE `.rdata` slot `01419B24` contains the file-backed
executable target, confirmed by `pe-callback-roots.py`; it is now rooted. No
game window. The next clean build succeeded at 21,495 functions / 1,094,870
instructions, arm64. Startup passed `01015850`, then failed at `01015A60` from
`00FF4EB1` (`call [edx+0x10]`, with vtable `01419B44`). The exact EXE
`.rdata` slot `01419B54` contains `01015A60`, confirmed by
`pe-callback-roots.py`; it is now rooted. No game window. The next clean build
succeeded at 21,496 functions / 1,094,872 instructions, arm64. Startup passed
`01015A60`, then failed at `01015AC0` from `00FF4EB1` (`call [edx+0x10]`,
with vtable `01419B5C`). Exact EXE `.rdata` slot `01419B6C` contains the
file-backed target, confirmed by `pe-callback-roots.py`; it is now rooted. No
game window. The next clean build succeeded at 21,497 functions / 1,094,874
instructions, arm64. Startup passed `01015AC0`, then failed at `010164E0` from
`00FF4EB1` (`call [edx+0x10]`, vtable `01419C34`). Exact EXE `.rdata` slot
`01419C44` contains the file-backed target, confirmed by
`pe-callback-roots.py`; it is now rooted. No game window. The next clean build
succeeded at 21,498 functions / 1,094,876 instructions, arm64. Startup passed
`010164E0`, then failed at `01017420` from `00FF4EB1` (`call [edx+0x10]`,
vtable `01419C90`). Exact EXE `.rdata` slot `01419CA0` contains the file-backed
target, confirmed by `pe-callback-roots.py`; it is now rooted. No game window.
The next clean build succeeded at 21,499 functions / 1,094,878 instructions,
arm64. Startup passed `01017420`, then failed at `01017970` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419D08`). Exact EXE `.rdata` slot `01419D18`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,500 functions / 1,094,880 instructions,
arm64. Startup passed `01017970`, then failed at `010179D0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419D20`). Exact EXE `.rdata` slot `01419D30`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,501 functions / 1,094,882 instructions,
arm64. Startup passed `010179D0`, then failed at `01017A30` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419D38`). Exact EXE `.rdata` slot `01419D48`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,502 functions / 1,094,884 instructions,
arm64. Startup passed `01017A30`, then failed at `01017A90` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419D50`). Exact EXE `.rdata` slot `01419D60`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,503 functions / 1,094,886 instructions,
arm64. Startup passed `01017A90`, then failed at `01018630` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419DE8`). Exact EXE `.rdata` slot `01419DF8`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,504 functions / 1,094,888 instructions,
arm64. Startup passed `01018630`, then failed at `01018690` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419E00`). Exact EXE `.rdata` slot `01419E10`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,505 functions / 1,094,890 instructions,
arm64. Startup passed `01018690`, then failed at `010186F0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419E18`). Exact EXE `.rdata` slot `01419E28`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.
The next clean build succeeded at 21,506 functions / 1,094,892 instructions,
arm64. Startup passed `010186F0`, then failed at `01018750` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419E30`). Exact EXE `.rdata` slot `01419E40`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,507 functions / 1,094,894 instructions,
arm64. Startup passed `01018750`, then failed at `01018EB0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419EA8`). Exact EXE `.rdata` slot `01419EB8`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,508 functions / 1,094,896 instructions,
arm64. Startup passed `01018EB0`, then failed at `01019190` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419ED8`). Exact EXE `.rdata` slot `01419EE8`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,509 functions / 1,094,898 instructions,
arm64. Startup passed `01019190`, then failed at `01019760` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419F38`). Exact EXE `.rdata` slot `01419F48`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,510 functions / 1,094,900 instructions,
arm64. Startup passed `01019760`, then failed at `01019980` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01419F50`). Exact EXE `.rdata` slot `01419F60`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,511 functions / 1,094,902 instructions,
arm64. Startup passed `01019980`, then failed at `010CDF90` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141CF30`). Exact EXE `.rdata` slot `0141CF40`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,512 functions / 1,094,904 instructions,
arm64. Startup passed `010CDF90`, then failed at `010CEDE0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141D020`). Exact EXE `.rdata` slot `0141D030`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,513 functions / 1,094,906 instructions,
arm64. Startup passed `010CEDE0`, then failed at `010CF0A0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141D04C`). Exact EXE `.rdata` slot `0141D05C`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,514 functions / 1,094,908 instructions,
arm64. Startup passed `010CF0A0`, then failed at `01104590` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141EA9C`). Exact EXE `.rdata` slot `0141EAAC`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,515 functions / 1,094,910 instructions,
arm64. Startup passed `01104590`, then failed at `01104300` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141EA3C`). Exact EXE `.rdata` slot `0141EA4C`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,516 functions / 1,094,912 instructions,
arm64. Startup passed `01104300`, then failed at `01104360` from `00FF4EB1`
(`call [edx+0x10]`, vtable `0141EA54`). Exact EXE `.rdata` slot `0141EA64`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The next clean build succeeded at 21,517 functions / 1,094,914 instructions,
arm64. Startup passed `01104360`, then failed at `01149BB0` from `00FF4EB1`
(`call [edx+0x10]`, vtable `01420FB4`). Exact EXE `.rdata` slot `01420FC4`
contains the file-backed target, confirmed by `pe-callback-roots.py`; it is now
rooted. No game window.

The 21,518-function arm64 build passed `01149BB0` and stopped at
`01149C10`. The first static table batch built 21,847 functions /
1,101,043 instructions and passed `01149C10`, then stopped at `01103AE0`
from vtable `0141E9C4` / slot `0141E9D4`. Its contiguous EXE `.rdata`
method run had 34 executable targets, slots `0141E9D4..0141ECEC` at
stride `0x18`; each was individually checked with `pe-callback-roots.py`
and rooted (31 additional). The second clean build succeeded at 21,895
functions / 1,101,865 instructions, arm64. It passed `01103AE0` and stopped
at `01132990`, slot `0141F9BC`. A contiguous 19-slot vtable-method run,
`0141F9BC..0141FB6C` at stride `0x18`, was individually validated and added
to `lift-roots.tsv`. The third clean build succeeded at 21,920 functions /
1,101,977 instructions, arm64. It passed `01132990`, then stopped at
`01014E20`, slot `01419A64`. A 23-slot contiguous method run,
`01419A64..01419C74`, was individually validated and added (17 new roots).
The fourth clean build succeeded at 21,937 functions / 1,102,011 instructions,
arm64. It passed `01014E20`, then stopped at `0118FBA0` from `01193B14`
(`call [eax+4]`, `EAX=01423020`; exact slot `01423024`). The previously
reported slot `01423204` was an offset error. `pe-callback-roots.py` confirms
`01423024` contains `0118FBA0`; the two adjacent vtable targets
`0118FBA0/01190B90` were rooted. The fifth build succeeded at 21,943 functions
/ 1,102,295 instructions, arm64. Startup passed `0118FBA0`, then stopped at
`0118ABF0` from `0118FCB2` (`call [edx]`, `EDX=01423020`). Exact PE `.rdata`
slot `01423020` contains `0118ABF0`, confirmed by `pe-callback-roots.py`; it is
not yet in `lift-roots.tsv`. No game window.

## Verified inputs and toolchain

- `medieval2.exe`: PE32 x86, SHA-256
  `ac75b431803ccfb1a63a9936603e5503b61f1fd7b4bc7dc1bf2991c73fd6c3ab`;
  preferred image base `0x00400000`, entry VA `0x011D418C`, no relocations.
- x86recomp pin: `94d677cb5347886ca95f2a0b63f505468d90b2ab`, cached in ignored
  `native-port/out/deps/x86recomp/`.
- Homebrew tools installed: CMake, Ninja, SDL3, FFmpeg, LLVM 22, glslang,
  SPIRV-Cross, pkgconf. Scripts add `/opt/homebrew/bin` to PATH.
- Latest completed full lift: 21,943 functions / 1,102,295 instructions in 94
  files; file and lipo confirm Mach-O arm64. Startup passed the Steam CRT and
  previously observed callback targets through `0118FBA0`, then stopped at
  `0118ABF0` from `0118FCB2` (`call [edx]`, `EDX=01423020`). PE slot
  `01423020` is validated. The next build included roots `0118ABF0` /
  `0118ACD0` and succeeded at 21,947 functions / 1,102,361 instructions,
  arm64. Launch passed both, then stopped at `01190540` from `01193B14`
  (`call [eax+4]`, `EAX=0142302C`); PE `.rdata` slot `01423030` validates to
  `01190540`, and adjacent method slot `0142302C` validates to `0118AC60`.
  Both were rooted. The following build succeeded at 21,952 functions /
  1,102,536 instructions, arm64. Launch passed that pair and stopped at
  `0118C810` from runtime indirect call `0118B8C1` (`call edi`). The target is
  in the exact EXE's file-backed `.text` section and was rooted. The following
  build succeeded at 21,955 functions / 1,102,598 instructions, arm64. Startup
  passed `0118C810`, then stopped at `0041FAA0` from `01193B14`
  (`call [eax+4]`, `EAX=012E984C`). PE `.rdata` slots `012E984C` / `012E9850`
  validate to `00418AA0` / `0041FAA0`; both were rooted. The next launch passed
  that pair and stopped at `00C74330` from `01193B31` (`call [eax+4]`,
  `EAX=013A6D30`). PE `.rdata` slots `013A6D30` / `013A6D34` validate to
  `00C6F310` / `00C74330`; both were rooted. The next build succeeded at
  21,965 functions / 1,102,976 instructions, arm64. Startup passed that pair
  and stopped at `00C74B40` from `01193B31` (`call [eax+4]`, `EAX=013A6D3C`).
  PE `.rdata` slots `013A6D3C` / `013A6D40` validate to `00C6F3F0` / `00C74B40`;
  both were rooted. The next build succeeded at 21,970 functions /
  1,103,049 instructions, arm64. Startup passed that pair and stopped at
  `00C75330` from `01193B31` (`call [eax+4]`, `EAX=013A6D48`). PE `.rdata`
  slots `013A6D48` / `013A6D4C` validate to `00C6F4D0` / `00C75330`; both were
  rooted. The following build succeeded at 21,975 functions / 1,103,334
  instructions, arm64. Startup passed that pair and stopped at `00C75B00` from
  `01193B31` (`call [eax+4]`, `EAX=013A6D54`). The PE has repeated two-method
  vtables followed by RTTI at 12-byte intervals. Validated ranges cover the
  cluster through `013A6DBC` (before unrelated string data). The next build
  succeeded at 21,995 functions / 1,104,047 instructions, arm64. Startup passed
  the prior methods through `013A6D8C`, then stopped at `00C77A50` from
  `01193B31` (`call [eax+4]`, `EAX=013A6D90`). PE pair `013A6D90` / `013A6D94`
  validates to `00C6FA10` / `00C77A50`; additional validated pairs through
  `013A6DB8` were rooted. The following build succeeded at 22,015 functions /
  1,104,763 instructions, arm64. Startup passed the vtable cluster and stopped
  at runtime callback `00EBB400` from `00EBB883` (`call esi`); the target is in
  the exact EXE's file-backed `.text` section and was rooted. The following
  build succeeded at 22,016 functions / 1,104,817 instructions, arm64. Startup
  passed that target and stopped at `00EBA2F0` from the same runtime indirect
  call at `00EBB883` (`call esi`). This target is also in the exact EXE's
  file-backed `.text` section and was rooted. The following build succeeded at
  22,018 functions / 1,104,817 instructions, arm64. Startup passed that path,
  then stopped at `00403F50` from `00403F15` (`call [edx]`, `EDX=012E8C70`).
  The exact PE `.rdata` slot `012E8C70` validates to `00403F50` and was rooted.
  The following build succeeded at 22,019 functions / 1,104,838 instructions,
  arm64. Startup passed it and stopped at `00418440` from `011B85D6`
  (`call [edx+4]`, `EDX=012E9814`). PE `.rdata` slots `012E9814` / `012E9818`
  validate to `00418480` / `00418440`; both were rooted. The next build
  succeeded at 22,021 functions / 1,104,895 instructions, arm64. Startup passed
  `00418440` and stopped at `00418460` from `011B85EA` (`call [eax+0x0C]`,
  `EAX=012E9814`). PE method slots through `012E9820` validate to
  `00418480` / `00418440` / `00418450` / `00418460`; all were rooted. The next
  build succeeded at 22,023 functions / 1,104,899 instructions, arm64. Startup
  passed those methods and stopped at `00418470` from `011B8606`
  (`call [eax+0x10]`, `EAX=012E9814`). PE slot `012E9824` resolves to that
  method; the validated range now extends through `012E9828`. The next build
  succeeded at 22,024 functions / 1,104,901 instructions, arm64. Startup passed
  the interface range and stopped at `00417D80` from `011B85D6`
  (`call [edx+4]`, `EDX=012E975C`). PE vtable `012E975C..012E9784` contains ten
  validated executable methods, ending before non-code data; the range was
  rooted. The next build succeeded at 22,054 functions / 1,106,116
  instructions, arm64. Startup passed that table and stopped at `00418290` from
  `011B85D6` (`call [edx+4]`, `EDX=012E97E8`). PE vtable `012E97E8..012E9810`
  also contains ten validated executable methods before RTTI data; it was
  rooted. The following build succeeded at 22,074 functions / 1,108,098
  instructions, arm64. Startup passed that table and stopped at `00C6E7C0`
  from `011B85D6` (`call [edx+4]`, `EDX=013A6C74`). PE vtable
  `013A6C74..013A6C9C` contains ten validated executable methods and is now
  rooted. The following build succeeded at 22,092 functions / 1,108,700
  instructions, arm64. Startup passed that table and stopped at `00417F30`
  from `011B85D6` (`call [edx+4]`, `EDX=012E9790`). PE tables
  `012E9790..012E97B8` and `012E97BC..012E97E4` each contain ten validated
  executable methods; both were rooted. The following build succeeded at
  22,120 functions / 1,109,384 instructions, arm64. Startup passed those tables
  and stopped at `00C6E970` from `011B85D6` (`call [edx+4]`, `EDX=013A6CA0`).
  Three adjacent vtables at `013A6CA0..013A6CC8`, `013A6CCC..013A6CF4`, and
  `013A6CF8..013A6D20` each validate to ten executable method pointers; all
  three ranges are now rooted. No game window or gameplay reached.
  Upstream emitted CMake deprecation and optional Doxygen warnings.

## Native implementation

- `native-port/CMakeLists.txt`: pinned upstream runtime and target wiring.
- `native-port/src/main.cpp`: validates install path and starts `RunProcess`;
  configures a 32-bit guest with lifted `msvcp71.dll`, `msvcr71.dll`, `granny2.dll`.
- `native-port/src/hle_compat.cpp`: game-specific D3DX 9.30 and offline Steam HLE.
- `native-port/scripts/lift-medieval2.sh`: verifies EXE hash/upstream pin,
  exports PE symbols, roots selected DLL entry points and exports plus verified
  non-exported CRT callback roots and PE callback tables configured in
  `native-port/lift-roots.tsv`; reuses the prior lift's verified literal loop
  callbacks.
- `native-port/scripts/discover-loop-callback-roots.py`: extracts literal
  callback/cleanup roots, 00401010 loop callbacks, absolute indirect-call
  targets, and literal code pointers stored to absolute globals; emitted roots
  are checked against file-backed executable PE sections.
- `native-port/scripts/pe-callback-roots.py`: validates a PE callback-table
  range and emits its unique non-null code targets as lifter roots.
- `native-port/scripts/build-native.sh`: reproducible lift + arm64 build; never
  starts the game.
- `native-port/scripts/audit-imports.py`: compares imports to upstream/local
  HLE and lifted DLL exports.
- `native-port/scripts/audit-lifted-imports.py` and
  `native-port/scripts/summarize-reachable-gaps.py`: approximate active import
  slots from the main EXE's static call graph.
- Generated C++ and reports live under ignored `native-port/out/`.

Six privileged `_inp`/`_outp` sites remain in dormant MSVCR71 exports; the EXE
does not import them. The earlier 594 MB whole-image scan was deleted because
it followed data as code; the focused/generated module lift is the build input.

## Compatibility and blockers

Import audit: 874 imports across 26 DLLs; 246 exact HLE matches, 515 lifted
module matches, 113 unmatched. Static call-graph scan narrows unresolved slots
to 31: AVIFIL32 (6), D3DX 9.30 (5), GDI32 (5), KERNEL32 (1), SHLWAPI (1),
Steam API (1), USER32 (12). This static scan is not a runtime trace. Full
reports: `native-port/out/import-coverage.txt` and
`native-port/out/reachable-gaps.txt`. It covers the main EXE call graph only;
newly lifted DLL entry points may expose additional HLE requirements.

Local compatibility implemented:

- D3DX 9.30 aliases for upstream 9.35 `MatrixLookAtLH` and `MatrixOrthoLH`.
- D3DX row-vector `MatrixInverse`, `MatrixOrthoOffCenterLH`,
  `MatrixPerspectiveFovLH`, `MatrixPerspectiveOffCenterLH`, `MatrixReflect`,
  `MatrixTranspose`, `PlaneNormalize`, `PlaneTransform`. They compile; game
  behavior/numerics are unverified.
- Offline Steam startup shims: restart-app false, init true, callbacks/shutdown
  no-op, and observed SteamClient/SteamUser warning-hook/identity vtable calls.
  Listener and call-result registration shims use cdecl cleanup to match Steam
  callers; the clean launch passed the previously corrupted CRT initializer.
  `GetSteamID` returns a stable synthetic local identity. This is not Steamworks:
  no account authentication, ownership checks, network, callback event delivery,
  or multiplayer. Callback and call-result registration calls are accepted but
  do not dispatch fabricated offline events.
- `SteamMatchmaking` remains unresolved by design; multiplayer is out of scope
  and is not a single-player release blocker.

x86recomp provides a native runtime and Metal-capable rendering path, but its
D3D9/D3DX9 support is marked in progress. A successful build proves linking,
not game compatibility or performance.

## Next actions

1. (Done 2026-12-05: vanilla and TESTW main menus render.) User: start a
   TESTW campaign with the command in the 13:20 MILESTONE bullet and report
   the result/crash report; agent fixes the next failure.
2. After reaching menu/campaign, integrate TESTW without modifying its source
   assets, then build the user-facing `.app` and builder. Upscaling stays
   deferred; measure performance before making any 120 FPS claim.

## Agent rules

- Read this log before work and update it when verified state or next actions
  change. Keep it factual and short so another agent can continue from it.
- Keep `../Medieval II Total War/` and all remaining TESTW source/game data
  intact. Do not undo the user's Steam install or edit source mod assets.
- Do not add or run tests unless requested. The user explicitly authorized
  command-line build and startup checks for this task; interactive gameplay
  testing remains with the user.
- Never report a working port until the user confirms it reaches TESTW gameplay.
