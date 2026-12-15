# Roadmap

| # | Milestone | Status |
|---|---|---|
| 1 | Extract the ISO, decrypt the EBOOT and document formats (PPK, MWo3) | done |
| 2 | Local web installer: ISO validation, extraction, decryption, unpacking | done |
| 3a | Allegrex → C recompiler for the main EBOOT (21,704 functions, builds for ARM64) | done |
| 3b | Recompile the 4 MWo3 overlays (17,402 more functions, build for ARM64) | done |
| 3c | Runtime dispatch by loaded overlay | pending |
| 4 | HLE runtime (threads, `disc0:` I/O over the ISO, memory, utilities) | pending |
| 5 | GE → OpenGL ES 3.2 (based on tkdr-nx), first frame on screen | pending |
| 6 | ATRAC3+ / SAS audio, PSMF video | pending |
| 7 | `.nro` that reaches the main menu on real Switch hardware | pending |
| 8 | Playable fights, saving, fixing the graphics bugs it has under emulation | pending |
| 9 | 2× / 3× resolution, 60 fps, Joy-Con controls | pending |
