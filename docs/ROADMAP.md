# Roadmap

| # | Milestone | Status |
|---|---|---|
| 1 | Extract the ISO, decrypt the EBOOT and document formats (PPK, MWo3) | done |
| 2 | Local web installer: ISO validation, extraction, decryption, unpacking | done |
| 3a | Allegrex → C recompiler for the main EBOOT (21,704 functions, builds for ARM64) | done |
| 3b | Recompile the 4 MWo3 overlays (17,402 more functions, build for ARM64) | done |
| 3c | Runtime dispatch by loaded overlay | done |
| 4 | HLE runtime (threads, `disc0:` I/O over the ISO, memory, utilities, savedata) | done |
| 5 | GE → OpenGL ES 3.2 (based on tkdr-nx), first frame on screen | done |
| 6 | ATRAC3+ / SAS audio, PSMF video | done |
| 7 | `.nro` that reaches the main menu on real Switch hardware | done |
| 8 | Playable fights, saving, fixing the graphics bugs it has under emulation | done (all modes) |
| 9 | 2× / 3× resolution, 60 fps, Joy-Con controls | resolution and controls done; 30 fps target reached (game runs at 30) |
| 10 | Performance at stock clocks: thread scheduler, indirect-call cache, native VFPU | done (fights 29.9 fps average, 29.1 minimum) |
| 11 | Options menu on ZR: graphics, cheats, saved data, language | done |
| 12 | Ad-hoc: show the error and return to the main menu when no one is in range | done |
| 13 | First release | in preparation |
| 14 | Loading times (4–18 s) | in progress |
| 15 | Remaining VFPU instructions (~230) translated natively | in progress |
| 16 | Hosted browser installer ([WEB_INSTALLER.md](WEB_INSTALLER.md)) | in progress |
| 17 | deko3d renderer | optional |
| 18 | Real Ad-hoc play between consoles | optional |
