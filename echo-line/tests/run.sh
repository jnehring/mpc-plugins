#!/bin/sh
# Builds and runs the Echo Line measurements on the desktop.
# Usage: tests/run.sh   (from the echo-line folder; the SDK sits next to it)
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
sdk="${MPC_SDK:-$here/../mpc-plugin-builder-sdk}"
out="$here/build/tests"
mkdir -p "$out"
c++ -std=c++17 -O2 -Wall -Wextra -I "$sdk/framework" -I "$here/src" "$here/tests/echo_line_test.cpp" -o "$out/echo_line_test"
"$out/echo_line_test" "$out"
