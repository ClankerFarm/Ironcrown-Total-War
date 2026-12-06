# Ironcrown

**Ironcrown** is a native Apple silicon engine and launcher built to make **Windows total-conversion mods** for **Medieval II: Total War** (as well as the base game) run natively on macOS — with Metal acceleration and modern quality-of-life features, without needing Wine, CrossOver, or virtual machines at runtime.

> **Pre-release (`0.2.2`).** Single-player campaign, quick battle, and custom battle are playable on Apple silicon Macs.

## Why Ironcrown?

Large *Medieval II: Total War* total-conversion mods are built for the Windows version of the game and often struggle or fail to run well on macOS. Ironcrown bridges that gap by running the Windows game and mods natively on Apple silicon inside a single macOS app (`Ironcrown.app`), while keeping your original game and mod folders completely untouched.

## What You Need

- **An Apple silicon Mac** running macOS 14 or later.
- **Windows *Medieval II: Total War* game files** installed on your Mac. Because total-conversion mods target the Windows release, you need the Windows game files (for example downloaded via **CrossOver Steam**, the **Steam console**, or another third-party store).
- **Any total-conversion mod** you want to play (optional — you can also launch the **Base Game (Vanilla)**).

## Getting Started

1. Download `Ironcrown-v0.2.2-arm64.zip` from [Releases](https://github.com/ClankerFarm/Mod-for-Mac-TW/releases) and extract `Ironcrown.app` (for example into `/Applications`).
2. Open **Ironcrown.app** and go to the **Setup** tab:
   - If prompted, click **Install Apple Developer Tools** to install Apple's Command Line Tools through the standard macOS prompt (no Terminal or Homebrew required).
   - Choose your Windows `Medieval II Total War` folder (and optionally a default mod folder).
   - Click **Build Native Engine** — Ironcrown automatically downloads its runtime SDK from GitHub Releases and sets up the native engine for your install.
3. Open the **General** tab, choose **Base Game (Vanilla)** or **Mod** under **Launch Target**, adjust your settings, and click **Play**.

Your engine, SDK cache, and settings live in `~/Library/Application Support/mod-for-mac-tw/`. Your original game and mod directories are never modified.

## Performance & Graphics

- **Native Metal (experimental):** Talks directly to Apple silicon GPUs and **dramatically improves performance** (higher frame rates and lower CPU/GPU overhead, especially in large battles and on the campaign map). If you encounter any visual glitches, you can switch back to **SDL GPU on Metal (stable)** at any time in the **Advanced** tab.
- **Uncapped Frame Rate:** Choose 30 / 60 / 120 FPS, or set **Frame Rate Limit** to **Off** (which automatically disables VSync) for uncapped FPS, plus an optional on-screen FPS counter.
- **Visual Enhancements:** Post-process **SMAA**, **Anisotropic Filtering** (up to 16x), **Sharper Texture LOD Bias**, GPU draw-call batching, and static vertex-buffer caching.
- **Display Modes:** Windowed, Borderless Fullscreen, and Exclusive Fullscreen.

## Features

### General & Gameplay
- **Base Game & Mod Switcher:** Switch freely between **Base Game (Vanilla)** and any mod folder (`.cfg` auto-discovered) from the **General** tab without rebuilding.
- **WASD Camera** with automatic pause in console/text input and conflict suppression for letter shortcuts.
- **Improved Camera Control (Uncapped Zoom):** Raises battle and campaign map zoom-out limits.
- **Improved Campaign AI** and **Improved Battle Formations & Pathfinding** toggles applied at runtime without modifying mod files.
- **Night Attacks for Any General** toggle.

### Extra (Campaign & Battle QoL)
- **⌘ + Drag Formations:** Hold `⌘` (or `⌥`) and drag with a trackpad or mouse to place and orient formations in battle.
- **Automatic Garrisons:** Settlements raise and maintain tier-based local defense forces and replace lost slots each turn ([docs/garrisons.md](docs/garrisons.md)).
- **Gradual Replenishment:** Depleted units refill turn by turn on friendly territory, faster when camped or inside settlements and forts.
- **Fast AI Turns:** Skips routine AI camera panning during end-turn processing while keeping hostile actions against you visible.
- **No Fog in Owned Territory:** Keeps regions whose settlements you control visible on the campaign map.
- **Expanded Console Commands** (`~` key): Uncapped treasury/population edits, instant settlement queue completion, diplomacy overrides, settlement annexation, and more ([docs/console-commands.md](docs/console-commands.md)).

### Updates
Open **Ironcrown.app → Updates → Check for Updates** to download and install new releases directly from GitHub Releases (with SHA-256 verification).

## Building from Source (Developers)

For local development without downloading a release SDK:

```bash
brew install cmake ninja sdl3 ffmpeg llvm glslang spirv-cross pkgconf
```

- `./ci.sh` — runs script syntax checks, patch format checks, C++ unit tests, and compiles `Ironcrown.app`'s Swift sources.
- `./scripts/build-app.sh` — builds `dist/Ironcrown.app`.
- `./scripts/build-sdk.sh` — builds the pre-compiled runtime SDK tarball (`dist/Ironcrown-SDK-v…-arm64.tar.gz`).
- `./scripts/build-engine.sh --game-dir <path> [--mod-dir <path>]` — builds the native engine into `~/Library/Application Support/mod-for-mac-tw/engine`.

### Repository Layout

| Path | Purpose |
| --- | --- |
| `app/` | Unified SwiftUI app (`Ironcrown.app`) for setup, settings, launching, and GitHub updates |
| `native-port/src/` | Engine entry point, compatibility shims, input/console/QoL hooks, garrison & replenishment systems |
| `native-port/patches/` | Ordered patches applied to the pinned runtime |
| `native-port/data/` | Optional AI and pathfinding overrides loaded at runtime |
| `native-port/scripts/` | Binary lifting and callback root discovery scripts |
| `native-port/tests/` | C++ unit tests run by `./ci.sh` |
| `scripts/` | App bundle, SDK build, engine build, dylib bundling, and icon generation scripts |
| `docs/` | Console command reference, garrison documentation, and release notes |

## License

PolyForm Strict 1.0.0 (see [`LICENSE.md`](LICENSE.md)). Patches in `native-port/patches/` modify MIT-licensed upstream runtime code and retain the MIT license for the modified code. Medieval II: Total War is © SEGA / Creative Assembly.
