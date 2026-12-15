#!/bin/bash
# Builds clang + lld as one WebAssembly (WASI) program with only the AArch64 back end, so the web
# installer can compile the player's recompiled game code for the Switch inside the browser.
# Recipe follows YoWASP/clang and pmnmalo/clang-arm (Apache-2.0), retargeted to aarch64-none-elf.
#   tools/webtc/build.sh   (x86-64 Linux; CI: .github/workflows/webtc.yml)
set -euxo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$HERE/out}
WASI_VER=29
LLVM_REPO=https://github.com/YoWASP/llvm-project
LLVM_REV=97196c8          # llvmorg-22.1.0 + WASI patch, as pinned by YoWASP/clang
JOBS=${JOBS:-$(nproc)}
mkdir -p "$OUT" work && cd work

[ -d wasi-sdk ] || { curl -fsSL "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-$WASI_VER/wasi-sdk-$WASI_VER.0-x86_64-linux.tar.gz" | tar xz; mv wasi-sdk-$WASI_VER.0-x86_64-linux wasi-sdk; }
if [ ! -d llvm-src ]; then
  git init -q llvm-src && git -C llvm-src remote add origin "$LLVM_REPO"
  git -C llvm-src fetch -q --depth 1 origin "$LLVM_REV" || git -C llvm-src fetch -q origin
  git -C llvm-src checkout -q FETCH_HEAD
fi

# 1. host tablegen
cmake -G Ninja -S llvm-src/llvm -B native -DCMAKE_BUILD_TYPE=Release \
  -DLLVM_TARGETS_TO_BUILD=AArch64 -DLLVM_ENABLE_PROJECTS="clang;lld" \
  -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
cmake --build native --target llvm-tblgen clang-tblgen llvm-min-tblgen -j"$JOBS"

# 2. clang + lld for wasm32-wasip1, one multicall binary (llvm-driver)
WASI=$PWD/wasi-sdk
cmake -G Ninja -S llvm-src/llvm -B wasm \
  -DCMAKE_TOOLCHAIN_FILE="$WASI/share/cmake/wasi-sdk.cmake" -DWASI_SDK_PREFIX="$WASI" \
  -DCMAKE_SYSTEM_NAME=WASI -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
  -DCMAKE_C_FLAGS="-D_WASI_EMULATED_MMAN" \
  -DCMAKE_CXX_FLAGS="-D_WASI_EMULATED_MMAN" \
  -DCMAKE_EXE_LINKER_FLAGS="-lwasi-emulated-mman -Wl,--max-memory=4294967296 -Wl,-z,stack-size=8388608,--stack-first -Wl,--strip-all" \
  -DLLVM_TABLEGEN="$PWD/native/bin/llvm-tblgen" -DCLANG_TABLEGEN="$PWD/native/bin/clang-tblgen" \
  -DLLVM_NATIVE_TOOL_DIR="$PWD/native/bin" \
  -DLLVM_TARGETS_TO_BUILD=AArch64 -DLLVM_DEFAULT_TARGET_TRIPLE=aarch64-none-elf \
  -DLLVM_TARGET_ARCH=wasm32 -DLLVM_HOST_TRIPLE=wasm32-wasip1 \
  -DLLVM_ENABLE_PROJECTS="clang;lld" -DLLVM_TOOL_LLVM_DRIVER_BUILD=ON \
  -DLLVM_ENABLE_THREADS=OFF -DLLVM_ENABLE_ASSERTIONS=OFF -DLLVM_BUILD_STATIC=ON \
  -DLLVM_ENABLE_PIC=OFF -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF \
  -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
  -DLLVM_BUILD_TOOLS=OFF -DCLANG_BUILD_TOOLS=OFF -DCLANG_ENABLE_STATIC_ANALYZER=OFF \
  -DCLANG_ENABLE_ARCMT=OFF -DCLANG_RESOURCE_DIR=/usr -DDEFAULT_SYSROOT=/usr
# the final link of the multicall binary needs a lot of memory: link it alone
cmake --build wasm --target llvm-driver -j"$JOBS" || cmake --build wasm --target llvm-driver -j1
cp wasm/bin/llvm "$OUT/llvm.wasm"
# clang's own headers (stddef.h, arm_neon.h...) for the in-browser file system
mkdir -p "$OUT/include" && cp -r wasm/lib/clang/*/include/. "$OUT/include/"
ls -l "$OUT"
