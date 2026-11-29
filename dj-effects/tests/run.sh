#!/bin/sh
# Builds and runs the DJ Effects measurements on the desktop.
# Usage: tests/run.sh   (from the dj-effects folder; the SDK sits next to it)
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
sdk="${MPC_SDK:-$here/../mpc-plugin-builder-sdk}"
out="$here/build/tests"
mkdir -p "$out"
c++ -std=c++17 -O2 -Wall -Wextra -I "$sdk/framework" "$here/tests/dj_effects_test.cpp" -o "$out/dj_effects_test"
"$out/dj_effects_test" "$out"
