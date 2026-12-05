# Mod for Mac TW

Native Apple silicon port of Medieval II: Total War mods (first: TESTW), by
static recompilation with x86recomp. Read `AGENTS.md` and
`PORT-CONTINUITY.md` before any work; keep `PORT-CONTINUITY.md` updated after
every launch result or fix.

- Languages: C++20 (`native-port/src`), Python 3 and bash (`native-port/scripts`),
  CMake + Ninja. macOS on Apple silicon only.
- Test: `./ci.sh` (script checks + shader assembler unit test). Full build:
  `native-port/scripts/build-native.sh` (needs the user's game files beside
  the repo; never in Git).
- Upstream fixes go in `native-port/patches/x86recomp-*.patch` (applied by
  the build); keep each patch byte-exact with the pinned checkout.
- Risky: never commit game or mod files, lifted C++ or build output
  (`native-port/out/`); never modify the user's game install or the TESTW
  folder; game launches open windows on the user's screen.

Følg ClankerFarm-standarden. Pluginen `clanker-workflow` laster arbeidsvanene inn i starten av
hver økt:
https://github.com/ClankerFarm/clanker-farm-standard/blob/main/plugins/clanker-workflow/arbeidsvaner.md

Kort:
- Spør før push til `main`, merge, sletting, endring av innstillinger og publisering.
- Commit og push bare når du blir bedt om det; lag gren først hvis du står på `main`.
- Aldri hemmeligheter eller ekte persondata i repo, kommandoer eller svar. Testdata er oppdiktet.
- Les tilstanden tilbake etter en endring.
