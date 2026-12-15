#!/bin/bash
# Prebuilt, game-free half of the web installer: the runtime archive, the Switch libraries it links
# with, the start files and linker script, and the headers the generated C includes. Runs where
# devkitPro (devkitA64, libnx, switch-sdl2, switch-mesa) is installed; CI: .github/workflows/runtime.yml
#   tools/bundle.sh <runtime build dir> <output dir>
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=$1 OUT=$2
DKP=${DEVKITPRO:-/opt/devkitpro}
CROSS=$DKP/devkitA64/bin/aarch64-none-elf-
GCCLIB=$DKP/devkitA64/lib/gcc/aarch64-none-elf/$("${CROSS}gcc" -dumpversion)
NEWLIB=$DKP/devkitA64/aarch64-none-elf
PORT=$DKP/portlibs/switch
rm -rf "$OUT" && mkdir -p "$OUT/lib" "$OUT/include"

cp "$BUILD"/libundisputednx_runtime.a "$BUILD"/libat3.a "$BUILD"/libimgui.a "$OUT/lib/"
cp "$BUILD"/undisputednx.nacp "$OUT/"
for f in crti.o crtbegin.o crtend.o crtn.o libgcc.a; do cp "$GCCLIB/pic/$f" "$OUT/lib/"; done
for f in libc.a libm.a libsysbase.a libstdc++.a libsupc++.a; do cp "$NEWLIB/lib/pic/$f" "$OUT/lib/"; done
cp "$DKP/libnx/lib/libnx.a" "$DKP/libnx/switch.ld" "$OUT/lib/"
for f in libSDL2.a libEGL.a libglapi.a libdrm_nouveau.a libGLESv2.a \
         libavcodec.a libdav1d.a libz.a libswresample.a libavutil.a; do cp "$PORT/lib/$f" "$OUT/lib/"; done

# headers for the generated code: the runtime's, plus newlib (clang brings its own builtin headers)
cp "$ROOT/runtime/recomp.h" "$ROOT/runtime/func_table.h" "$OUT/include/"
cp -r "$NEWLIB/include/." "$OUT/include/"

# licences of everything in the bundle
mkdir -p "$OUT/licenses"
cp "$ROOT/LICENSE" "$OUT/licenses/Undisputed10NX.txt"
cp "$ROOT/THIRD_PARTY_NOTICES.md" "$OUT/licenses/"
cp -r "$DKP/licenses/." "$OUT/licenses/devkitpro/" 2>/dev/null || true

( cd "$OUT" && find . -type f | sort > manifest.txt && du -sh . )
