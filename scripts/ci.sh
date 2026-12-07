#!/usr/bin/env bash
# CI for Ironcrown. Runs anywhere with python3, bash and a C++20 clang:
# the full engine build needs the user's own game files, so it is not run here.
set -euo pipefail
cd "$(dirname "$0")/.."

echo "== shell scripts parse"
for script in native-port/scripts/*.sh scripts/*.sh; do
  bash -n "$script"
done

echo "== app version metadata"
app_version="$(sed -nE 's/.*defaultVersion[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p' app/AppModels.swift | head -n 1)"
[[ "$app_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]] || {
  echo "Invalid defaultVersion in app/AppModels.swift: '$app_version'" >&2
  exit 1
}
echo "   version $app_version"

echo "== python scripts compile"
python3 - <<'PY'
import pathlib
for directory in ["native-port/scripts", "scripts"]:
    for path in sorted(pathlib.Path(directory).glob("*.py")):
        compile(path.read_text(), str(path), "exec")
        print("  ", path)
PY

echo "== upstream patches are well-formed"
for patch in native-port/patches/*.patch; do
  grep -q '^diff --git ' "$patch" || { echo "not a git diff: $patch" >&2; exit 1; }
done

echo "== shader assembler unit test"
out="$(mktemp -d "${TMPDIR:-/tmp}/ironcrown-ci.XXXXXX")"
trap 'rm -rf "$out"' EXIT
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/src/shader_asm.cpp native-port/tests/shader_asm_test.cpp -o "$out/shader_asm_test"
"$out/shader_asm_test"

echo "== cursor file decoder unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/src/cursor_files.cpp native-port/tests/cursor_files_test.cpp -o "$out/cursor_files_test"
"$out/cursor_files_test"

echo "== Campaign mesh weld parity test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/tests/mesh_weld_test.cpp -o "$out/mesh_weld_test"
"$out/mesh_weld_test"

echo "== QoL features unit test"
"${CXX:-clang++}" -std=c++20 -Wall -Wextra -Werror -I native-port/src \
  native-port/src/qol_features.cpp native-port/src/garrison.cpp native-port/tests/qol_features_test.cpp -o "$out/qol_features_test"
"$out/qol_features_test"

if command -v swiftc >/dev/null 2>&1; then
  echo "== Swift Ironcrown app compiles"
  swiftc -O -parse-as-library -target arm64-apple-macosx14.0 \
    -module-cache-path "$out/swift-modcache" \
    app/*.swift \
    -framework AppKit -framework SwiftUI -framework CryptoKit \
    -o "$out/Ironcrown"
fi
