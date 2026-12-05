# Upstream patches

Fixes to [x86recomp](https://github.com/Awis13/x86recomp) at the pinned
commit (`94d677cb5347886ca95f2a0b63f505468d90b2ab`), applied in order by
`scripts/build-native.sh` (skipped when already applied). x86recomp is
MIT-licensed (Copyright (c) 2026 JT); these patches modify its files and
keep that license for the changed code.

Each patch must stay a byte-exact `git diff` of the pinned checkout:
regenerate it with `git -C out/deps/x86recomp diff -- <files>` after a change.
