#!/bin/bash
# Configures an x64 (AVX2) build in ./build-x64, cross-compiling on an ARM64 machine (see cmake.sh).
# Usage: Scripts/Configure_LinuxX64.sh [Debug|Release]
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
exec "$ROOT/cmake.sh" --arch x64 -G Ninja -DCMAKE_BUILD_TYPE="${1:-Release}" \
     -S "$ROOT" -B "$ROOT/build-x64"
