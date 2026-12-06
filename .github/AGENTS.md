# Agent instructions (Ironcrown)

- Never commit game files, mod files, user data, exported diagnostic logs, lifted C++, or build products (`native-port/out/`, `dist/`).
- Never modify the user's Medieval II install or external mod folders.
- Do not launch the game interactively; the user handles in-game testing.
- Preserve unrelated working-tree changes. Do not reset or clean Git without asking.
- Keep PR commits separated by area and rebase-merge when possible so GitHub's repository listing stays clear.
- Follow the ClankerFarm standard (`clankerfarm-standard`): ask before pushing to `main`, merging, deleting, or publishing; run `./scripts/ci.sh` before committing.
