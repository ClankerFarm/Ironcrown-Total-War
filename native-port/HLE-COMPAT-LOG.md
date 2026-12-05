# Local HLE Compatibility Log (`hle_compat.cpp`)

Updated: 2026-12-05

## Fixes Applied to `native-port/src/hle_compat.cpp`

1. **Steam `__thiscall` stack cleanup fix:**
   - Changed `ISteamClient::SetWarningMessageHook` and `ISteamUser::GetSteamID` from `recomp::hle::kCdecl` to `1` stack arg (`ISteamUser::BLoggedOn` to `0`). Both lifted call sites in `f_00EB20B0` (`gen_047.cpp:19396-19435`) push 1 argument without caller `add esp, 4`, which previously shifted `WinMain`'s (`f_00414EB0`) `esp` by `-8` bytes before loading `[esp+0x908]`/`[esp+0x90C]` for `f_00437470`.
2. **D3DX9 math fixes:**
   - `D3DXPlaneTransform`: removed the duplicate `Invert(source, ...)` call; multiplies plane row-vector directly by `pM` per D3DX9 spec (caller in `gen_059.cpp:37048-37121` already supplies `Transpose(Inverse(Transpose(M)))`).
   - `D3DXMatrixReflect`: normalizes the input plane `(a,b,c,d)` by `sqrt(a^2+b^2+c^2)` before constructing the reflection matrix per D3DX9 spec.
3. **Single-player startup / window / wide-CRT shims added:**
   - `user32.dll`: `RegisterClassExW` (validates `cbSize == 48`, forwards `wc + 4` to upstream `RegisterClassW`), `SetWindowLongW` (forwards to `SetWindowLongA`), `CallWindowProcW` (forwards to `CallWindowProcA`), `GetWindowPlacement` (fills `WINDOWPLACEMENT` via `GetWindowRect`), `GetClipCursor` (fills screen rect via `GetSystemMetrics`), `CharLowerA`, `CharUpperA`.
   - `gdi32.dll`: `PatBlt` (returns `1`, matching upstream `gdi32.cpp` no-op draw convention).
   - `kernel32.dll`: `GetCurrentDirectoryW` (via `GuestCurrentDir`), `GetFullPathNameW` (via upstream `GetFullPathNameA` with UTF-16 conversion and `lpFilePart`), `GetDriveTypeW` (`DRIVE_FIXED = 3`).
   - `shlwapi.dll`: `PathRelativePathToA`.

## Verification

- `clang++ -std=c++20 -fsyntax-only -Wall -Wextra -I native-port/out/deps/x86recomp/src native-port/src/hle_compat.cpp`: exit 0, zero warnings.
- Refreshed `native-port/out/import-coverage.txt` and `native-port/out/reachable-gaps.txt`:
  - Combined unmatched imports: `127 -> 115` (`medieval2.exe`: `102 -> 93`; `msvcr71.dll`: `25 -> 22`).
  - Referenced unmatched imports: `73 -> 62` (`medieval2`: `48 -> 40`; `msvcr71`: `25 -> 22`).
- Not built or launched here (left for the parallel build/root-lifting track).
