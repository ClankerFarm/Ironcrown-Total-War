# Ironcrown

**Ironcrown** is a native Apple silicon engine and launcher built to make Windows total-conversion mods for Medieval II: Total War (as well as the base game) run natively on macOS — with Metal acceleration and modern quality-of-life features, without needing Wine, CrossOver, or virtual machines at runtime.

> **Release `0.3.0`.** Single-player campaign, quick battle, and custom battle are playable on Apple silicon Macs.

## Why Ironcrown?

Large *Medieval II: Total War* total-conversion mods are built for the Windows version of the game and often struggle or fail to run well on macOS. Ironcrown bridges that gap by running the Windows game and mods natively on Apple silicon inside a single macOS app (`Ironcrown.app`), while keeping your original game and mod folders completely untouched.

## What You Need

- **An Apple silicon Mac** running macOS 14 or later.
- **Windows *Medieval II: Total War* game files** installed on your Mac. Because total-conversion mods target the Windows release, you need the Windows game files (for example downloaded via **CrossOver Steam**, the **Steam console**, or another third-party store).
- **Any total-conversion mod** you want to play (optional — you can also launch the **Base Game (Vanilla)**).

## Getting Started

1. Download `Ironcrown-v0.3.0-arm64.dmg` from [Releases](https://github.com/ClankerFarm/Ironcrown-Total-War/releases), open it, and drag `Ironcrown.app` into `/Applications`.
2. Open **Ironcrown.app** (on first launch, macOS may ask you to confirm opening an unsigned app via **Right-click → Open** or **System Settings → Privacy & Security → Open Anyway**) and go to the **Setup** tab:
   - If prompted, click *Install Apple Developer Tools* to install Apple's Command Line Tools through the standard macOS prompt (no Terminal or Homebrew required).
   - Choose your Windows `Medieval II Total War` folder (and optionally a default mod folder).
   - Click *Build Native Engine* — the runtime SDK is bundled inside `Ironcrown.app` and compiles the native engine for your install.
3. Open the General tab, choose Base Game (Vanilla) or Mod under Launch Target, adjust your settings, and click **Play**.

Your engine, SDK cache, and settings live in `~/Library/Application Support/ironcrown-tw/`. Your original game and mod directories are never modified.

## Elder Scrolls Add-ons

Use **Choose Mod…** in **General** to select an extracted mod. **Prepare Mod Folder…** creates a separate folder at the destination you choose.

- **Unofficial Patch 2.0.5** is available under **Elder Scrolls Edition** when `The_Elder_Scrolls` is selected. Ironcrown overlays the patch files on the original and exports a separate prepared folder (for Windows with `M2TWEOP GUI.exe`). [Unofficial Patch installation guide](https://www.moddb.com/mods/unofficial-patch-for-the-elder-scrolls-total-war/downloads/unofficial-patch-205-hotfix-for-testw)
- **Tamriel Enhanced v2** runs natively in Ironcrown. Select `TESTWUP_Enhanced` directly with **Choose Mod…**, then optionally select the **Enhanced v2.02 update** folder; Ironcrown overlays it without changing either folder. Enhanced uses extended limits beyond the stock game (more factions, religions, cultures, units, and hidden resources) provided natively by the **Ironcrown Extender** for campaign, quick battle, and custom battle. [Tamriel Enhanced installation guide](https://www.moddb.com/downloads/tamriel-enhanced-v2)

## Performance & Graphics

- **Native Metal (experimental):** Talks directly to Apple silicon GPUs and dramatically improves performance (higher frame rates and lower CPU/GPU overhead, especially in large battles and on the campaign map). If you encounter any visual glitches, you can switch back to SDL GPU on Metal (stable) at any time in the Advanced tab.
- **Uncapped Frame Rate:** Choose 30 / 60 / 120 FPS, or set Frame Rate Limit to Off (which automatically disables VSync) for uncapped FPS, plus an optional on-screen FPS counter.
- **Visual Enhancements:** Post-process SMAA, Anisotropic Filtering (up to 16x), Sharper Texture LOD Bias, GPU draw-call batching, and static vertex-buffer caching.
- **Display Modes:** Windowed, Borderless Fullscreen, and Exclusive Fullscreen.

## Features

### General & Gameplay
- **Base Game & Mod Switcher:** Switch freely between **Base Game (Vanilla)** and any mod folder (`.cfg` auto-discovered) — or select an Inno Setup `.exe` mod installer pack to unpack and configure it automatically — from the **General** tab without rebuilding.
- **WASD Camera** with automatic pause in console/text input and conflict suppression for letter shortcuts.
- **Improved Camera Control (Uncapped Zoom):** Allows closer soldier-level zoom-in and raises battle and campaign map zoom-out limits.
- **Improved Campaign AI** and **Improved Battle Formations & Pathfinding** toggles applied at runtime without modifying mod files.
- **Night Attacks for Any General** toggle.

### Extra (Campaign & Battle QoL)
- **⌘ + Drag Formations:** Hold `⌘` and left-drag with a trackpad or mouse to move fixed formations in battle, and hold `⌥` mid-drag while moving left/right to rotate the formation live.
- **360° Campaign Camera:** Freely rotate the campaign map camera.
- **Battle Camera Q / E:** Q and E rotate the battle camera, and with WASD Camera on, A and D move it left and right.
- **Run by Default:** Right-click move orders in battle make units run; hold `⌃ Control` while right-clicking to walk.
- **Battle Speed up to 12x:** At 6x, Ultra Fast-Forward or `Page Up` goes on to 12x; `Page Down` steps back to 6x.
- **Additional Campaign & Battle QoL:** Optional toggles for *Universal Armour Upgrades*, *Population on Disband*, *Disable Battle Event Cutscenes*, and *Unlimited Battlefield Reinforcements*.
- **Automatic Garrisons:** Settlements raise and maintain tier-based local defense forces and replace lost slots each turn ([docs/garrisons.md](docs/garrisons.md)).
- **Gradual Replenishment:** Depleted units refill turn by turn on friendly territory, faster when camped or inside settlements and forts.
- **Fast AI Turns:** Skips routine AI camera panning during end-turn processing while keeping hostile actions against you visible.
- **No Fog in Owned Territory:** Keeps regions whose settlements you control visible on the campaign map.
- **Expanded Console Commands** (`~` key): Uncapped treasury/population edits, instant settlement queue completion, diplomacy overrides, settlement annexation, and more ([docs/console-commands.md](docs/console-commands.md)).

### Diagnostics & Updates
- **Full Diagnostic Logging & AI Report Export:** Enable **Full Diagnostic Logging** in **Advanced** before reproducing an issue, then click **Export Diagnostic Log** to generate a single AI-ready report in `~/Library/Application Support/ironcrown-tw/diagnostics/` ([docs/diagnostics.md](docs/diagnostics.md)).
- **Updates:** Open **Ironcrown.app → Updates → Check for Updates** to download and install new releases directly from GitHub Releases (with SHA-256 verification).

## Repository Layout

| Path | Purpose |
| --- | --- |
| [`app/`](app/) | Unified SwiftUI launcher (`Ironcrown.app`) for setup, settings, launching, and GitHub updates |
| [`native-port/`](native-port/) | Native macOS port sources, runtime patches, data overrides, lifting scripts, and C++ unit tests |
| [`scripts/`](scripts/) | App bundle, SDK, engine, and DMG build scripts plus CI checks (`scripts/ci.sh`) |
| [`docs/`](docs/) | Console command reference, garrison documentation, and release notes |

## License

PolyForm Strict 1.0.0 (see [`LICENSE.md`](LICENSE.md)).
