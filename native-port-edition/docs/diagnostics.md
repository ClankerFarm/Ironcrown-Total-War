# Diagnostic Logging & AI Bug Reports

When troubleshooting crashes, hangs, mod loading errors, graphics glitches, or gameplay issues, **Ironcrown** can record verbose structured diagnostics and bundle all relevant logs into a single file designed for instant analysis by an AI assistant or developer.

## How to Capture & Export a Diagnostic Log

1. Open **Ironcrown.app** → **Advanced** tab → **Diagnostics & Launch Arguments**.
2. Enable **Enable Full Diagnostic Logging (for troubleshooting & AI bug reports)**.
   - This automatically turns on 5-second FPS/frame-timing reports and input logging alongside engine-level structured `[diag +...ms]` events (session banner, Ironcrown/engine env vars, file redirections, first-frame & 15s heartbeats, campaign turn events, garrison/battle hooks, console commands, shader failures, and exit codes).
   - *(Optional)* Keep **Enable Runtime Import Trace (`MFMTW_TRACE=1`)** off unless specifically diagnosing missing Windows DLL imports, as import tracing produces very large logs.
3. Click **Play** and reproduce the issue.
4. Re-open **Ironcrown.app** → **Advanced** tab and click **Export Diagnostic Log**.
5. Ironcrown writes `ironcrown-diagnostic-YYYYMMDD-HHMMSS.log` into `~/Library/Application Support/ironcrown-tw/diagnostics/` and reveals it in Finder.

## What the Exported Report Contains

The single exported `.log` file is structured into clearly delimited sections with a quick-triage header at the top:

1. **AI Quick Triage Summary:** App vs. built engine version check (flags stale engines), diagnostic-mode status, crash/hang counts, extracted `FATAL:` / `pending guest access violation` highlights, scanned error/failure lines from `latest-launch.log`, and game DLL validation.
2. **System & Toolchain Environment:** macOS version, RAM/CPU info, `hw.model`, `xcode-select -p`, `clang++ --version`, and `innoextract` availability.
3. **Installation, Manifests, Settings & Mod Configuration:** `build-manifest.json`, `sdk-manifest.json`, `last-launch-context.json` (launch arguments and Ironcrown env vars), `launcher-settings.json`, active mod `.cfg`, `installed-mods/*.receipt.json`, overlay symlinks, and Application Support directory inventory.
4. **Engine Crash Reports (`crashes/`):** Up to the 3 newest engine crash dumps.
5. **macOS Crash Reports (`~/Library/Logs/DiagnosticReports/`):** Newest matching `ironcrown_tw` or `Ironcrown` `.ips`/`.crash` report.
6. **Engine Hang Reports (`hangs/`):** Up to the 2 newest hang reports.
7. **Latest Engine Launch Log (`latest-launch.log`):** Full stdout/stderr capture (head + tail if larger than 512 KB).
8. **Medieval II Internal Game Logs (`system.log.txt` & mod logs):** Up to the 4 newest game/mod log files.
9. **Launcher Session Build Log:** Included if an engine build ran in the current launcher session.
