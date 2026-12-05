# Import Audit Tooling Log

Goal: Make the single-player import-audit scripts (`audit-imports.py`, `summarize-reachable-gaps.py`) and generated reports under `native-port/out/` accurate. Multiplayer/networking is out of scope.

## Initial Baseline (before fixes)

- `native-port/out/import-coverage.txt` (2026-12-05 01:05): 874 `medieval2.exe` imports across 26 DLLs, 246 exact HLE matches, 515 lifted-module matches, 113 unmatched.
- `native-port/out/reachable-imports.txt` (2026-12-05 00:48): 475 referenced `medieval2` import slots.
- `native-port/out/reachable-gaps.txt` (2026-12-05 01:05): 31 referenced unmatched imports.
- Confirmed tooling defects:
  1. `summarize-reachable-gaps.py` used `r"\s+([^!]+)!([^@]+) @"`, dropping `@N`-decorated stdcall names (`mss32.dll` `_AIL_*@N`) and `@`-containing C++ mangled names.
  2. `audit-imports.py` formatted ordinal imports as `#ordinal-N` instead of the runtime/`pe_symbols.py` `#N` format, causing false unmatched entries (`oleaut32.dll` `#8`/`#9`, `wsock32.dll` `#10`/`#52`/`#57`/`#115`/`#116`) and blocking ordinal matching in `summarize-reachable-gaps.py`.
  3. `audit-imports.py` missed direct `Registrar`/`DataExport` registrations and did not normalize legacy `#ordinal-N` tokens; both scripts needed consistent case-insensitive matching while preserving original symbol display casing.
  4. `audit-imports.py` audited only the main EXE and omitted lifted DLL imports (`msvcr71.dll`, `msvcp71.dll`, `granny2.dll`), missing 25 unmatched `kernel32.dll` imports in `msvcr71.dll`.

## Script Changes Completed (2026-12-05)

- `native-port/scripts/audit-imports.py`:
  - Preserves `@N`-decorated stdcall names and C++ mangled names across PE (`llvm-objdump -p`), extracted `imports.tsv`, `exports.tsv`, and HLE source scans.
  - Uses runtime `#N` ordinal format everywhere and normalizes any legacy `#ordinal-N` input to `#N`.
  - Scans `HLE`/`HLE64`/`HLE_NAMED`/`HLE_NAMED_X` plus direct `Registrar`/`DataExport` registrations and matches HLE/lifted exports case-insensitively while preserving display casing.
  - Accepts either a PE binary or extracted `imports.tsv` as the main target, automatically audits sibling `imports.tsv` files next to `dll=exports.tsv` lifted-module arguments (and supports explicit `--lifted-imports`), prints per-module summaries, and tags unmatched imports with importer provenance (`[module]`).
- `native-port/scripts/summarize-reachable-gaps.py`:
  - Parses `@N`-decorated stdcall names and `@`-containing symbols via `r"^\s+([^!]+)!(.+?)\s+@\s+[0-9A-Fa-f]+\s*$"`.
  - Normalizes ordinals to `#N`, strips `[module]` provenance tags from coverage rows, and intersects `(dll, symbol)` case-insensitively.
  - Accepts one or more reachable-import reports (preserving 2-argument compatibility) and summarizes referenced gaps per lifted module.

## Regenerated Reports (2026-12-05, against current 22,023-function lift in `native-port/out/entrypoint/`)

Commands run (without touching `../Medieval II Total War/` or running builds/launches):

- `audit-imports.py` on `out/symbols/imports.tsv`, `out/deps/x86recomp`, and `exports.tsv` (with sibling `imports.tsv`) for `granny2.dll`, `msvcp71.dll`, `msvcr71.dll` -> `native-port/out/import-coverage.txt`.
- `audit-lifted-imports.py` on `out/entrypoint` for `medieval2.exe`, `msvcr71.dll`, `msvcp71.dll`, `granny2.dll` -> `native-port/out/reachable-imports.txt`, `native-port/out/reachable-imports-msvcr71.txt`, `native-port/out/reachable-imports-msvcp71.txt`, `native-port/out/reachable-imports-granny2.txt`.
- `summarize-reachable-gaps.py` over `import-coverage.txt` and all four reachable-import reports -> `native-port/out/reachable-gaps.txt`.

### Verified Results

- `native-port/out/import-coverage.txt`:
  - Combined across `medieval2.exe`, `granny2.dll`, `msvcp71.dll`, `msvcr71.dll`: 1,159 import entries; 1,023 distinct names/ordinals across 26 DLLs — 325 HLE matches (case-insensitive), 571 lifted-module matches, 127 unmatched.
  - Per module:
    - `medieval2.exe`: 874 imports (257 HLE, 515 lifted, 102 unmatched; `oleaut32.dll` `#8`/`#9` and the 4 local Steam callback registration shims now match).
    - `granny2.dll`: 22 imports (22 HLE, 0 lifted, 0 unmatched).
    - `msvcp71.dll`: 109 imports (16 HLE, 93 lifted, 0 unmatched).
    - `msvcr71.dll`: 154 imports (129 HLE, 0 lifted, 25 unmatched — all `kernel32.dll`).
- `native-port/out/reachable-imports*.txt`:
  - Referenced IAT slots in current lifted code: `medieval2` (633), `msvcr71` (152), `msvcp71` (100), `granny2` (18).
- `native-port/out/reachable-gaps.txt`:
  - Total referenced unmatched imports: 73 — `medieval2` (48), `msvcr71` (25); `granny2` (0), `msvcp71` (0).
  - Single-player-relevant referenced gaps now surfaced:
    - `user32.dll`: 12 (`RegisterClassExW`, `SetWindowLongW`, `GetWindowPlacement`, `GetClipCursor`, `LoadStringA`, `CharLowerA`, `CharUpperA`, `GetCursor`, `DestroyCursor`, `GetIconInfo`, `CreateIconIndirect`, `GetWindowDC`).
    - `mss32.dll`: 8 (`_AIL_3D_room_type@4`, `_AIL_close_digital_driver@4`, `_AIL_close_filter@4`, `_AIL_file_read@8`, `_AIL_file_type@8`, `_AIL_set_3D_doppler_factor@8`, `_AIL_set_3D_rolloff_factor@8`, `_AIL_set_digital_driver_processor@12`) — previously hidden by the `@` regex bug.
    - `d3dx9_30.dll`: 5 (`D3DXAssembleShader`, `D3DXCreateRenderToSurface`, `D3DXLoadSurfaceFromMemory`, `D3DXLoadSurfaceFromSurface`, `D3DXSaveTextureToFileA`).
    - `gdi32.dll`: 5 (`BitBlt`, `CreateBitmap`, `GetObjectA`, `PatBlt`, `SetDIBits`).
    - `kernel32.dll`: 26 (1 `[medieval2]`: `GlobalHandle`; 25 `[msvcr71]`, including `GetCurrentDirectoryW`, `GetFullPathNameW`, `GetDriveTypeW`, `LocalFileTimeToFileTime`, `MoveFileW`).
    - `shlwapi.dll`: 1 (`PathRelativePathToA`).
    - `avifil32.dll`: 6 (optional video capture).
  - Out-of-scope multiplayer/networking entries still listed factually: `wsock32.dll` (4) and online `steam_api.dll` (6).
