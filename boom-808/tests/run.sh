#!/bin/sh
# Builds and runs the Boom 808 measurements on the desktop.
# Usage: tests/run.sh   (from the boom-808 folder; the SDK sits next to it)
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
sdk="${MPC_SDK:-$here/../mpc-plugin-builder-sdk}"
out="$here/build/tests"
mkdir -p "$out"
c++ -std=c++17 -O2 -Wall -Wextra -I "$sdk/framework" -I "$here/src" "$here/tests/boom808_test.cpp" -o "$out/boom808_test"
"$out/boom808_test" "$out"
