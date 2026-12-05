# Agent instructions (Mod for Mac TW)

Before doing any work, read [`PORT-CONTINUITY.md`](PORT-CONTINUITY.md). It is
the sole current handover and must be updated whenever verified project state,
architecture, blockers, or next actions change. Keep it factual and token-light.

- Preserve user game files and the TESTW source mod. Never commit game/mod files,
  user data, generated lifted C++, or build products.
- Do not treat the previous Swift/Feral launcher as the native port. Reuse its
  code only when there is a concrete backend or builder need.
- Keep each experiment reproducible: pin upstream revisions, capture hashes and
  commands/results in the continuity log, and keep generated data out of Git.
- Do not claim a port works until it launches the game and reaches TESTW gameplay
  on Apple silicon. The user handles interactive game launch testing.
- Preserve unrelated existing working-tree changes. Do not reset or clean Git.
- Follow the ClankerFarm standard (`CLAUDE.md`): ask before pushing to
  `main`, merging, deleting or publishing; run `./ci.sh` before committing.
