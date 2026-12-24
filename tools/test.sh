#!/bin/sh
# Builds and tests the portable code on the Mac.
set -e
cd "$(dirname "$0")/.."
cmake -B build -Wno-author -Wno-deprecated >/dev/null
cmake --build build -j8 | grep -E "error|warning" || true
cmake --build build >/dev/null
ctest --test-dir build --output-on-failure
