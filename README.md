# Ironcrown

**Ironcrown** is a macOS launcher and runtime extension library for **Feral Interactive's native macOS version of *Medieval II: Total War***. It makes large Windows total-conversion mods playable on macOS, extends built-in engine limits, fixes common mod crashes, and adds modern quality-of-life features — all without touching your original game or mod folders.

**[Join the Ironcrown Discord](https://discord.gg/NFXEuRcybS)** for help, bug reports, and suggestions.

## Upgrading from `0.3.3` or Earlier?

Starting with **`0.4.0`**, Ironcrown is built directly on **Feral Interactive's native macOS version** of *Medieval II: Total War*. This migration was a necessary step: targeting Feral's native macOS engine provides significantly better stability, performance, and mod compatibility on Apple silicon while letting Ironcrown focus on extending engine limits, resolving mod crashes, and adding new gameplay features.

If you are updating from `0.3.3` or earlier, you will need the native macOS version of the game installed:

- **Steam:** *Total War: MEDIEVAL II – Definitive Edition*

Your existing mods work with Ironcrown `0.4.0`. The previous Windows-binary native port source code is preserved in [`native-port-edition/`](native-port-edition/).

## What You Need

- **An Apple silicon Mac** running **macOS 14 (Sonoma)** or later (with Rosetta 2 available for Feral's x86_64 game binary).
- **Feral Interactive's native macOS *Medieval II: Total War*** (*Total War: MEDIEVAL II – Definitive Edition* on **Steam**).
- **Any total-conversion mod** you want to play (optional — you can also play the **Base Game**).

## Getting Started

1. Download `Ironcrown-v0.5.1-arm64.dmg` from [Releases](https://github.com/ClankerFarm/Ironcrown-Total-War/releases), open it, and drag `Ironcrown.app` into `/Applications`.
2. Open **Ironcrown.app**. On first launch, macOS may ask you to confirm opening an unsigned app via **Right-click → Open** or **System Settings → Privacy & Security → Open Anyway**.
3. In **Setup**, verify your *Medieval II: Total War* installation path (Steam installs are detected automatically).
4. In **Play**, choose **Base Game** or a **Mod** (`.cfg` files are discovered automatically), configure any toggles you want in **Features** or **Advanced**, and click **Play**.

Launcher settings, staged mods, logs, and diagnostics live in `~/Library/Application Support/ironcrown-feral/`. Your original game installation and mod folders on disk are never modified — Ironcrown applies its runtime patches in memory at launch.

## M2EX Mode

**M2EX Mode** is an optional master toggle (off by default) that brings a broad suite of engine enhancements, balance fixes, and mod-compatibility extensions to Feral's native macOS game. It is **inspired by M2EX** and takes a similar approach to unlocking new possibilities and optimizations on macOS:

- **Expanded Engine Limits:** Supports large total-conversion mods that exceed stock limits (factions, regions, cultures, building chains, hidden resources, map figures, icon/effect atlases, and more).
- **Combat & AI Improvements:** Optional runtime fixes and improved campaign/battle AI data overrides applied cleanly without editing mod files (while preserving custom mod formations and faction AI profiles).
- **Extended Campaign & Battle Controls:** Includes 12× battle speed, formation drag & rotate, extended camera zoom, 360° campaign camera, preserved scroll position in settlement panels, custom general campaign voices ([docs/character-voices.md](docs/character-voices.md)), base-game unlock all factions, and expanded mod configuration support.
- **Clean Opt-In Design:** When **M2EX Mode** and all **Features** toggles are off, Ironcrown applies only the picture size fix and engine crash guards.

## Features

### Mod Staging & Compatibility
- **Automatic Mod Staging:** Safely stages Windows total-conversion mods for Feral's virtual filesystem (including `.cfg` translation, asset compatibility handling, and overlay support) without editing your original mod folder.
- **`.exe` Mod Installer Support:** Select an Inno Setup mod installer `.exe` and Ironcrown extracts and configures it automatically using bundled `innoextract`.
- **Legacy Animation Compatibility:** Automatically converts legacy 32-bit Granny `.anim` files at runtime so mods with older animations run cleanly in battles without crashing.
- **Base Game & Mod Switcher:** Switch freely between the Base Game and any installed mod from the **Play** tab.

### Campaign & Gameplay Extras
- **Automatic Garrisons:** Settlements raise and maintain tier-based local defense forces and replace lost slots each turn, without counting toward your army's 20-unit limit ([docs/garrisons.md](docs/garrisons.md)).
- **No Fog of War in Owned Territory:** Keeps regions whose settlements you control visible on the campaign map.
- **Disable Adoption Offers:** Stops turn-start adoption offers and Man of the Hour adoption pop-ups for the player so your family grows only through births and marriages (AI factions still adopt).
- **Group Army Cards:** Sorts your army's unit cards: faction leader, heir, other generals by unit strength, then matching troops together, with melee infantry before ranged infantry and cavalry.
- **Gradual Replenishment:** Depleted units refill turn by turn on friendly territory, faster when camped or inside settlements and forts.
- **Expanded Console Commands (`~` key):** Uncapped treasury and population edits, instant settlement queue completion, diplomacy overrides, settlement annexation, `always_win`, `unlimited_movement`, `tdebug` (ids, owners, models and meshes under the mouse), and more ([docs/console-commands.md](docs/console-commands.md)).
- **Universal Armour Upgrades** & **Population on Disband** support.

### Battle, Camera & Controls
- **Unit Health & Ammo Bars:** Optional unit health bars in battle, plus a half-thickness blue ammo bar above the health bar for missile units.
- **Universal Input Rescue:** Automatically recovers dropped mouse clicks and keyboard keys (`Escape`, `Space`, `Shift`, `Control`, `Alt/Option`, arrows, `F1–F12`, etc.) and the battle pause key (`P`) if macOS input delivery stalls.
- **Escape Menu Camera Freeze & Free Pointer:** Opening the Escape menu in battle or on the campaign map freezes camera movement, lets the mouse pointer leave the game in every display mode, and allows the macOS menu bar and Dock to appear at the screen edges in fullscreen.
- **WASD Camera:** Move the camera with `WASD` (automatically pauses in console and text input).
- **Formation Drag & Rotate:** Hold `⌘ Command` and drag to reposition fixed formations in battle; hold `⌃ Control` (or optionally `⌥ Option`) to rotate formations smoothly. Over a spot where a unit does not fit, the formation slides to the nearest one that does.
- **Battle AI Control (`⌘ Command` + `U`):** Optional toggle that hands your whole army to the battle AI so you can watch, and takes it back.
- **AI Always Attacks in Open Battles:** Optional toggle. Enemy armies come at you instead of holding their ground, hiding or withdrawing, even when you started the battle. Armies in cities, castles and forts still defend.
- **Mute (`⌥ Option` + `M`):** Turns the game's sound off and on when Ironcrown's runtime features are active.
- **Run by Default:** Right-click move orders make units run; hold `⌃ Control` to walk.
- **Redraw Grouped Formations:** Right-drag with a grouped selection to draw a new line and change its width without ungrouping.
- **Battle Speed up to 12×:** Step past 6× speed using Ultra Fast-Forward or `Page Up` / `Page Down`.
- **Tactical Zoom (`N`)** (smooth in-place optical zoom without moving your camera or hiding the HUD), **Free Battle Camera**, and **Hide Battle HUD (`K`)** toggles.
- **Free Look (middle mouse button):** Optional toggle. Hold the middle button and move the mouse to turn and tilt the camera in battle and on the campaign map. The pointer is hidden until you let go, and the view stays where you leave it; double-click the button to return to the normal view.
- **Fixed Battle Camera Angle:** Optional toggle that keeps the battle camera at the same tilt at every zoom level.
- **Skip Heavy Fog in Battles** and **Unit Kill and Prisoner Counts** on battle unit cards.
- **Always Allow Battle Deployment:** Gives you a deployment phase even when you are ambushed.
- **Steady Destination Markers:** Hold `Space` to see where your units are going. Markers follow new orders while you hold it.
- **Skip Battle Cutscenes** and **Remove Reinforcement Limit**.

### Display, Graphics, Performance & Diagnostics
- **Enhanced Graphics:** Optional Metal graphics upgrade under **Play → Graphics** (off by default) adding sharper 4096×4096 battle shadows, 16× anisotropic texture filtering, extended unit detail distances, richer lighting and contrast, filmic tone mapping, sharpening, and ambient occlusion.
- **Battlefield Blood Pools:** Optional Metal 3D decal effect under **Play → Graphics** (off by default) that leaves blood pools on the battlefield where soldiers and horses fall, including accumulation in ditches and chokepoints.
- **Display Mode, Frame Rate Limit & Overlays:** Choose Game Default, Fullscreen, or Windowed, cap FPS to 30 / 60 / 120 FPS (or leave uncapped) right from **Play → Display**, and enable optional on-screen FPS counter and session timer overlays.
- **Full-Size Picture:** Stops Feral's engine from shrinking the game picture inside its window. Always on, in every window mode, for the base game and mods. The launcher warns you if the fix could not be applied on the last launch.
- **Skip opening videos** & **Skip the Feral launcher** options under **Play → Display** (**Skip the Feral launcher** is on by default so the game starts directly).
- **Diagnostic Logging & Crash Reports:** Enable **Full Diagnostic Logging** in **Advanced** and inspect logs/crash reports directly from the launcher ([docs/diagnostics.md](docs/diagnostics.md)).
- **In-App Updates:** Open the **Updates** tab to check for, download, and install new releases directly from GitHub Releases (with SHA-256 verification when provided).

## Repository Layout

| Path | Purpose |
| --- | --- |
| [`app/`](app/) | SwiftUI launcher (`Ironcrown.app`) for setup, mod staging, settings, launching, and GitHub updates |
| [`feral-extender/`](feral-extender/) | Native macOS runtime extension library (`libironcrown_feral.dylib`) and C++ unit tests |
| [`data/`](data/) | Runtime AI, formation, pathfinding, and difficulty data overrides |
| [`scripts/`](scripts/) | Build, packaging, verification, and CI scripts (`scripts/ci.sh`) |
| [`tests/`](tests/) | Swift unit tests for mod translation, launch planning, and settings migrations |
| [`docs/`](docs/) | Console command reference, garrison documentation, diagnostics guide, and release notes |
| [`native-port-edition/`](native-port-edition/) | Archived source code of the previous Windows-binary native port (`0.3.3` and earlier) |

## License

Free to use, and you can edit it for your own personal use. You may not earn anything from it, and you may not upload or share it, edited or not, without explicit permission from ClankerFarm. Full terms: [`LICENSE.md`](LICENSE.md).
