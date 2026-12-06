# Agent instructions (Ironcrown)

- Never commit game files, mod files, user data, lifted C++, or build products (`native-port/out/`, `dist/`).
- Never modify the user's Medieval II install or external mod folders.
- Do not launch the game interactively; the user handles in-game testing.
- Preserve unrelated working-tree changes. Do not reset or clean Git without asking.
- Follow the ClankerFarm standard (`clankerfarm-standard`): ask before pushing to `main`, merging, deleting, or publishing; run `./scripts/ci.sh` before committing.
