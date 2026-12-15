# Web installer (GitHub Pages)

Goal: a page hosted on GitHub Pages where the player picks their ISO and gets a `.zip` for the microSD card.
**All the work happens in their browser.** Neither the repository nor the page contains anything from the game, and
nothing from the game leaves the player's computer.

## Stages in the browser

| # | Stage | How |
|---|---|---|
| 1 | Read the ISO and check `ULES01410` + EBOOT hash | JS (File API, `crypto.subtle`) |
| 2 | Decrypt the EBOOT | pspdecrypt (GPLv3) compiled to WebAssembly, in `installer/web/vendor/` with its license |
| 3 | Translate MIPS → C (EBOOT + 4 overlays) | `recomp/` in Python, run with Pyodide |
| 4 | Compile the C for AArch64 | clang in WebAssembly (`tools/webtc`, `webtc` workflow), one Web Worker per core |
| 5 | Link with the prebuilt runtime | lld in WebAssembly + `runtime-bundle` (libruntime.a, libnx, newlib, SDL2, Mesa; `runtime` workflow) |
| 6 | ELF → NRO | `elf2nro` (switch-tools, ISC) in WebAssembly or JS |
| 7 | Package | streaming zip: `switch/undisputednx/{undisputednx.nro, image.bin, config.txt}` + the ISO as `game.iso` |

Only open-source code is published on Pages: the page, the compiler, the runtime and the Switch libraries with
their licenses. Anything derived from the game (decrypted EBOOT, generated C, `.nro`, `image.bin`) only exists in the
player's browser memory and in the zip they download.

## Status

- [ ] `webtc`: clang + lld for AArch64 in WebAssembly (CI)
- [ ] `runtime`: prebuilt bundle of the runtime and libraries (CI with devkitA64)
- [ ] pspdecrypt and elf2nro in WebAssembly
- [ ] Recompiler in Pyodide
- [ ] Page: stages, Web Workers, streaming zip, deployment to Pages
