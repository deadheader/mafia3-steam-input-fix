#!/usr/bin/env bash
# Cross-compile the plugin (and the test mocks) for Windows x64 with MinGW-w64.
# Requires: cmake, ninja, g++-mingw-w64-x86-64.
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build/mingw -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DM3SIF_BUILD_TESTS=ON
cmake --build build/mingw
ls -l build/mingw/Mafia3SteamInputFix.asi
