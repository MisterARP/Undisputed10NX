# Third-Party Software Notices

`tkdr-nx` incorporates or links against the following third-party software components. Each component remains under its respective license and copyright.

## Bundled in `third_party/`

- **ATRAC3 / ATRAC3+ Decoder** (`third_party/at3_standalone/`)
  - Origin: Extracted from FFmpeg via PPSSPP.
  - License: LGPL-2.1 or later.

- **Dear ImGui** (`third_party/imgui/`)
  - Copyright: Omar Cornut.
  - License: MIT License. See `third_party/imgui/LICENSE.txt`.

- **stb** (`third_party/stb/stb_image.h`, `third_party/stb/stb_image_write.h`)
  - Author: Sean Barrett.
  - License: Public Domain / MIT dual license.

- **bcdec** (`third_party/bcdec/bcdec.h`)
  - Author: Sergii "iOrange" Kudlai.
  - License: Public Domain / MIT dual license. See `third_party/bcdec/LICENSE`.

- **bc7enc** (`third_party/bc7enc/bc7enc.c`, `third_party/bc7enc/bc7enc.h`)
  - Author: Richard Geldreich, Jr.
  - Usage: Used offline by `nx/tools/texpack/png2dds.c`.
  - License: Public Domain / MIT dual license. See `third_party/bc7enc/LICENSE`.

## Linked in the Nintendo Switch Build (`CMakeLists.txt`)

- **libnx** (`devkitPro`)
  - License: ISC License.

- **SDL2** (`devkitPro` portlibs)
  - License: zlib License.

- **Mesa / GLESv2 / EGL / libdrm_nouveau** (`devkitPro` portlibs)
  - License: MIT License.

- **FFmpeg** (`libavcodec`, `libavutil`, `libswresample` via `devkitPro` portlibs)
  - License: LGPL-2.1 or later.

## Reference Documentation

- **PPSSPP** (`recomp/nids.json` public PSP NID names)
  - License: GPL-2.0 or later.
  - Usage: Referenced strictly for public PSP system call NID names. No PPSSPP source code is included outside `third_party/at3_standalone`.

## Undisputed10NX web installer tools

- `tools/webtools/prxdecrypt.cpp` and the `prxdecrypt.wasm` it builds use pspdecrypt (John-K, libkirk by draan,
  PPSSPP decryption code): GPL-3.0-or-later. Source: https://github.com/John-K/pspdecrypt
- `elf2nro.wasm` is built from switchbrew/switch-tools (ISC) and LZ4 (BSD-2-Clause).
- `llvm.wasm` (clang + lld) is built from LLVM (Apache-2.0 WITH LLVM-exception) following YoWASP/clang.

## FFmpeg (libavcodec, libavutil)

The Switch build links FFmpeg as packaged by devkitPro (`switch-ffmpeg`) to decode the game's H.264 movies.
FFmpeg is licensed under the LGPL 2.1 or later (GPL where GPL components are enabled); see https://ffmpeg.org/legal.html.
Its source is available from https://ffmpeg.org and devkitPro's package recipes (https://github.com/devkitPro/pacman-packages).
