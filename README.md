# Ironcrown

Native Apple silicon engine and launcher for **Medieval II: Total War** and large total-conversion mods, running directly on macOS without Windows, Wine, or virtual machines.

> **Pre-release (`0.2.2`).** Single-player campaign, quick battle, and custom battle are playable on Apple silicon Macs.

## How it works

**Ironcrown** statically recompiles your own Windows copy of `medieval2.exe` (alongside `msvcp71.dll`, `msvcr71.dll`, and `granny2.dll`) into native arm64 C++ and links it against a macOS runtime built on SDL3 and Metal. Everything runs inside a single app, `Ironcrown.app`, while your original Windows game and mod folders remain untouched.

No game assets or mod files are distributed in this repository. You supply your own Medieval II: Total War installation and any mod you want to play.

## Install

1. Download `Ironcrown-v…-arm64.zip` from [Releases](https://github.com/ClankerFarm/Mod-for-Mac-TW/releases) and extract `Ironcrown.app` (for example into `/Applications`).
2. Open **Ironcrown.app** and go to the **Setup** tab:
   - If prompted, click **Install Apple Developer Tools** to install Apple's Command Line Tools via the standard macOS prompt (no Terminal or Homebrew required).
   - Choose your `Medieval II Total War` folder (and optionally a default mod folder).
   - Click **Build Native Engine** — Ironcrown automatically downloads the pre-built runtime SDK from GitHub Releases and compiles your local game executable.
3. In the **General** tab, choose **Base Game (Vanilla)** or **Mod**, configure your options, and click **Play**.

The native engine, SDK cache, and your settings live in `~/Library/Application Support/mod-for-mac-tw/`. Your original game and mod directories are never modified.

## Updates

Open **Ironcrown.app → Updates → Check for Updates** to download and install new releases directly from GitHub Releases (with SHA-256 verification). After an app update, open **Setup** to rebuild the engine incrementally if the engine version changed.

## Features

**General:**
- **WASD Camera** with automatic pause in console/text input and conflict suppression for letter shortcuts.
- **Uncapped Camera Zoom** toggle (raises campaign and battle zoom-out limits).
- **Improved Campaign AI** and **Improved Battle Formations & Pathfinding** toggles without modifying mod files.
- **Night Attacks for Any General** toggle.
- **Frame Rate Limit** (30 / 60 / 120 / Off with truly uncapped FPS when Off), VSync, Windowed / Borderless / Exclusive Fullscreen, and an on-screen FPS counter.

**Extra:**
- **⌘ + Drag Formations**: hold `⌘` (or `⌥`) and drag with a trackpad or mouse to place and orient formations in battle.
- **Automatic Garrisons**: settlements maintain free tier-based garrison forces that defend in battles and replenish lost slots each turn ([docs/garrisons.md](docs/garrisons.md)).
- **Gradual Replenishment**: depleted units refill turn by turn on friendly territory, faster when camped or inside settlements/forts.
- **Fast AI Turns**: skips routine AI camera panning during end-turn processing while keeping hostile actions against you visible.
- **No Fog in Owned Territory**: keeps regions whose settlements you control visible on the campaign map.
- **Expanded Console** (`~` key): uncapped treasury/population edits, instant settlement queue completion, diplomacy overrides, settlement annexation, and more ([docs/console-commands.md](docs/console-commands.md)).

**Graphics & macOS:**
- **SDL GPU on Metal** (default) and experimental **Native Metal** graphics backends, with GPU draw-call batching and static vertex-buffer caching.
- **SMAA**, **Anisotropic Filtering** (up to 16x), and **Sharper Texture LOD Bias**.
- Full native macOS keyboard layout support, hardware game cursors, Apple silicon performance-core QoS scheduling, and non-blocking loads.

## Building from source (developers)

For local development without downloading a release SDK:

```bash
brew install cmake ninja sdl3 ffmpeg llvm glslang spirv-cross pkgconf
```

- `./ci.sh` — runs script syntax checks, patch format checks, C++ unit tests, and compiles `Ironcrown.app`'s Swift sources.
- `./scripts/build-app.sh` — builds `dist/Ironcrown.app`.
- `./scripts/build-sdk.sh` — builds the pre-compiled runtime SDK tarball (`dist/Ironcrown-SDK-v…-arm64.tar.gz`).
- `./scripts/build-engine.sh --game-dir <path> [--mod-dir <path>]` — builds the native engine into `~/Library/Application Support/mod-for-mac-tw/engine`.

### Repository layout

| Path | Purpose |
| --- | --- |
| `app/` | Unified SwiftUI app (`Ironcrown.app`) for setup, settings, launching, and GitHub updates |
| `native-port/src/` | Engine entry point, compatibility shims, input/console/QoL hooks, garrison & replenishment systems |
| `native-port/patches/` | Ordered patches applied to the pinned recompilation runtime |
| `native-port/data/` | Optional AI and pathfinding overrides loaded at runtime |
| `native-port/scripts/` | Binary lifting and callback root discovery scripts |
| `native-port/tests/` | C++ unit tests run by `./ci.sh` |
| `scripts/` | App bundle, engine build, dylib bundling, and icon generation scripts |
| `docs/` | Console command reference, garrison documentation, and release notes |

## License

PolyForm Strict 1.0.0 (see [`LICENSE.md`](LICENSE.md)). Patches in `native-port/patches/` modify MIT-licensed upstream runtime code and retain the MIT license for the modified code. Medieval II: Total War is © SEGA / Creative Assembly.
