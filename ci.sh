#!/usr/bin/env bash
# CI for Mod for Mac TW. Runs anywhere with python3, bash and a C++20 clang:
# the full port build needs the user's own game files, so it is not run here.
set -euo pipefail
cd "$(dirname "$0")"

echo "== shell scripts parse"
for script in native-port/scripts/*.sh "Play TESTW.command" Update.command; do
  bash -n "$script"
done

echo "== python scripts compile"
python3 - <<'PY'
import pathlib
for path in sorted(pathlib.Path("native-port/scripts").glob("*.py")):
    compile(path.read_text(), str(path), "exec")
    print("  ", path)
PY

echo "== upstream patches are well-formed"
for patch in native-port/patches/*.patch; do
  grep -q '^diff --git ' "$patch" || { echo "not a git diff: $patch" >&2; exit 1; }
done

echo "== shader assembler unit test"
out="$(mktemp -d "${TMPDIR:-/tmp}/mfmtw-ci.XXXXXX")"
trap 'rm -rf "$out"' EXIT
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/src/shader_asm.cpp native-port/tests/shader_asm_test.cpp -o "$out/shader_asm_test"
"$out/shader_asm_test"

echo "== cursor file decoder unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/src/cursor_files.cpp native-port/tests/cursor_files_test.cpp -o "$out/cursor_files_test"
"$out/cursor_files_test"
