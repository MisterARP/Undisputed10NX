<h1 align=center>Undisputed10NX</h1>

<p align=center><b>UFC Undisputed 2010 (PSP) as native homebrew for Nintendo Switch.</b></p>

This is not an emulator. The game's MIPS (Allegrex) code is **statically recompiled** to C and built for ARM64
as a `.nro`, linked against an HLE runtime that replaces the PSP's firmware, GPU (GE), audio and I/O.

> [!IMPORTANT]
> **This repository contains nothing from the game**: no ISO, no EBOOT, no code generated from it, no textures
> or audio. You need your own copy. The installer builds the port on your PC from it, and what it builds is
> for your console only: do not share it.

> [!NOTE]
> **Status: fully playable; first release in preparation.** Every game mode runs on a real Switch with audio, at
> stock CPU/GPU/memory clocks (no overclock needed), at a steady 30 fps in fights. See [Current status](#current-status)
> and [docs/ROADMAP.md](docs/ROADMAP.md).

## Supported edition

| Game ID | Edition | ISO SHA-1 |
|---|---|---|
| `ULES01410` | Europe (En, Fr, De, Es, It) v1.00 | `2b838e38279099c2a0fd0629563a089338b5bbb7` |

UFC Undisputed 3 was never released for PSP: the only PSP entry is the 2010 one.

## Current status

What works:

- Boot, main menu and intro videos with audio.
- **Exhibition**, **Career** (cutscenes and fights), **Title Mode**, **Create a Fighter** and the tutorial.
- Saving and loading (Memory Stick savedata) and the "Use game data" install.
- Graphics and audio with no known glitches (3D cutscenes, menu text and fighter introductions included).
- 2× / 3× internal resolution (handheld / docked), Joy-Con and Pro Controller, two players.
- **Performance**: fights run at a steady 30 fps (average 29.9, minimum 29.1) at stock clocks (CPU 1020 MHz,
  GPU 307 MHz). Most VFPU (vector unit) code is now translated to native C at recompile time.
- **Options menu** (press **ZR**; the game pauses): graphics (resolution, FPS / CPU / GPU counter), cheats, a
  **100% save** switch, the save data browser (view and delete, PSP XMB style) and the menu and game language
  (English, Spanish, French, Italian). In the menu **B** confirms and **A** goes back, as in the game.
- **Cheats** (Europe codes): conditioning, Create a Fighter and career points, reputation, skill points,
  attributes, skills at 99, credits and money. Apply them with the **Apply** button on your fighter's screen in
  Career or Create a Fighter; a code turns green (**ACTIVE**) once the game's memory holds its values. Save the
  game to keep them.

- **Ad-hoc**: with no other console in range, the Ad-hoc options show the game's error and return to the main menu
  without crashing or looping.

What is left:

- **Loading times**: loads take 4 to 18 s. Reading the ISO takes under 0.3 s of that; the rest is the game's own
  code and waiting, which is being looked at.
- **VFPU**: about 230 vector-unit instructions are still interpreted instead of translated to native C.
- **Hosted web installer** ([docs/WEB_INSTALLER.md](docs/WEB_INSTALLER.md)).
- Optional: a deko3d renderer, and real Ad-hoc play between consoles.

## Installation (web installer)

You need Windows 10 or 11, Python 3.11 or newer, [devkitPro](https://devkitpro.org) (with `switch-dev`,
`switch-sdl2`, `switch-mesa` and `switch-ffmpeg`), about 4 GB of free space and your ISO.

1. Download this repository (**Code → Download ZIP** button) and unzip it.
2. Double-click **`Install Undisputed10NX.bat`**. A page opens in your browser, served only from your
   own PC (`127.0.0.1`).
3. Paste the path to your ISO and click **Build the port**. The installer:
   1. checks that the ISO is `ULES01410` and that the EBOOT is the supported version;
   2. extracts the disc;
   3. decrypts the EBOOT with [pspdecrypt](https://github.com/John-K/pspdecrypt) (downloaded once and
      verified by SHA-256);
   4. unpacks the `.ppk` archives;
   5. translates the MIPS code to C;
   6. builds `undisputednx.nro` with devkitA64;
   7. leaves the folder ready in `output/switch/undisputednx/`.
4. Copy `output/switch` to the root of your microSD card.

You can also use it without a browser: `python installer/install.py "path\to\your.iso"`.

## On the Switch

Requires Atmosphère and hbmenu.

```text
sdmc:/switch/undisputednx/
├── undisputednx.nro   # built on your PC
├── game.iso           # your ULES01410 ISO
├── config.txt         # settings
├── ms0/PSP/SAVEDATA/  # save data
├── ms0/PSP/SAVEDATA_100/  # the bundled 100% save (written when the option is on)
└── logs/              # session log
```

Launch it from hbmenu in **application mode** (hold **R** while opening any installed game). In applet mode
(from the Album) there is not enough memory.

### Settings (`config.txt`)

Most of these can also be changed from the ZR options menu, which writes them back to `config.txt`.

| Key | Default | Meaning |
|---|---|---|
| `render_scale_handheld` | `2` | internal resolution multiplier in handheld mode |
| `render_scale_docked` | `3` | internal resolution multiplier when docked |
| `show_fps` | `0` | `1` FPS counter, `2` FPS + CPU + GPU (also in the ZR menu) |
| `save_100` | `0` | `1` loads the bundled 100% save instead of your own (applies after a restart) |
| `language` | `es` | game language: `es`, `en`, `fr`, `de`, `it` |
| `cpu_mhz` | `0` | CPU clock in MHz; `0` keeps the stock 1020 MHz (higher values overclock and use more battery) |

## Layout

```text
installer/   local installer (install.py + ui.html), browser installer (web/, in progress) and edition data
tools/       game format tools (ppk.py)
recomp/      Allegrex → C static recompiler
runtime/     PSP HLE runtime (threads, I/O, GE → OpenGL ES, ATRAC3+/SAS audio)
nx/          Switch layer (libnx), game-specific glue (nx/game) and .nro build script
docs/        formats, executable analysis and roadmap
```

## Credits

- [tkdr-nx](https://github.com/Erikssen04/tkdr-nx) (Erikssen) and [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp)
  (gasparegas): the recompiler and Switch runtime architecture this port is based on (MIT).
- [ben10-nx](https://github.com/LaLemniscata/ben10-nx) (LaLemniscata) and
  [PES6-NX](https://gitlab.com/alexyt2021es/PES6-NX): reference for the installer and for distributing without game data.
- [PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp) and [psprecomp](https://github.com/sp00nznet/psprecomp).
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPLv3), downloaded by the installer, not included.
- [PPSSPP](https://www.ppsspp.org), reference for PSP hardware behavior.

UFC Undisputed is a trademark of its respective owners. This project is not affiliated with them.

## License

Code in this repository: [MIT](LICENSE).
