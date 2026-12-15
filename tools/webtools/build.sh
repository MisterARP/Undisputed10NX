#!/bin/bash
# WASI builds of the two small native tools the web installer needs:
#   prxdecrypt.wasm  EBOOT decryption (pspdecrypt, GPLv3)   elf2nro.wasm  ELF -> NRO (switch-tools, ISC)
set -euxo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$HERE/out}
WASI_VER=29
PSPDECRYPT_REV=c156627db7634d395c380c0a9589130f603307fc
SWITCH_TOOLS_REV=22756068dd0ed6ff9734c59cb4f99ebd3f62555b
LZ4_VER=1.10.0
mkdir -p "$OUT" "$HERE/work" && cd "$HERE/work"
[ -d wasi-sdk ] || { curl -fsSL "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-$WASI_VER/wasi-sdk-$WASI_VER.0-x86_64-linux.tar.gz" | tar xz; mv wasi-sdk-$WASI_VER.0-x86_64-linux wasi-sdk; }
fetch() { [ -d "$1" ] || { git init -q "$1"; git -C "$1" remote add origin "$2"; git -C "$1" fetch -q --depth 1 origin "$3"; git -C "$1" checkout -q FETCH_HEAD; }; }
fetch pspdecrypt https://github.com/John-K/pspdecrypt $PSPDECRYPT_REV
fetch switch-tools https://github.com/switchbrew/switch-tools $SWITCH_TOOLS_REV
[ -d lz4 ] || { curl -fsSL "https://github.com/lz4/lz4/archive/refs/tags/v$LZ4_VER.tar.gz" | tar xz; mv lz4-$LZ4_VER lz4; }
CC="$PWD/wasi-sdk/bin/clang --target=wasm32-wasip1 -O2"
CXX="$PWD/wasi-sdk/bin/clang++ --target=wasm32-wasip1 -O2 -fno-exceptions"
P=pspdecrypt
$CXX -I$P -o "$OUT/prxdecrypt.wasm" "$HERE/prxdecrypt.cpp" $P/PrxDecrypter.cpp \
    -x c $P/libkirk/AES.c $P/libkirk/SHA1.c $P/libkirk/bn.c $P/libkirk/ec.c $P/libkirk/kirk_engine.c $P/libkirk/amctrl.c
S=switch-tools/src
$CC -D_WASI_EMULATED_MMAN -Ilz4/lib -o "$OUT/elf2nro.wasm" $S/elf2nro.c $S/sha256.c $S/romfs.c $S/filepath.c lz4/lib/lz4.c -lwasi-emulated-mman
cp $P/LICENSE.TXT "$OUT/pspdecrypt-LICENSE.txt"; cp switch-tools/LICENSE "$OUT/switch-tools-LICENSE.txt" 2>/dev/null || true
ls -l "$OUT"
