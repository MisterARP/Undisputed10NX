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
| 8 | Playable fights, saving, fixing the graphics bugs it has under emulation | done for Exhibition, Career, Title Mode, Create a Fighter, game data install and 3D cutscenes |
| 9 | 2× / 3× resolution, 60 fps, Joy-Con controls | resolution and controls done; 3D at ~29 fps average, min 26 (target 30 at stock clocks) |
| 10 | Performance at stock clocks: thread scheduler and indirect-call cache (done), draw-call batching, VFPU translation, deko3d renderer | in progress |
| 11 | Ad-hoc multiplayer (match search works; returning to the menu can loop) | secondary, in progress |
| 12 | Hosted browser installer ([WEB_INSTALLER.md](WEB_INSTALLER.md)) | in progress |
