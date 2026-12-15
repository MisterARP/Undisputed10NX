#!/bin/sh
# Compila undisputednx.nro (shell de devkitPro: C:\devkitPro\msys2).  nx/build.sh <gen dir> <build dir>
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
GEN=${1:-$ROOT/work/gen}; BUILD=${2:-$ROOT/work/build}
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
cmake -S "$ROOT" -B "$BUILD" -G "Unix Makefiles" -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/Switch.cmake" \
      -DGEN_DIR="$GEN" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" -j"$(nproc)"
ls -l "$BUILD/undisputednx.nro"
