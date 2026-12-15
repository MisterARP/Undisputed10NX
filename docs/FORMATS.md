# ULES01410 formats and analysis

Observations made on a personal copy of the game. Only structures and addresses are documented here, never game data.

## Disc

```text
PSP_GAME/SYSDIR/EBOOT.BIN        encrypted executable (~PSP, tag D91613F0, type 2)
PSP_GAME/USRDIR/DAT/data.ppk     7489 entries, ~740 MB
PSP_GAME/USRDIR/DAT/game_psp_mpc.ppk, prestartup.ppk
PSP_GAME/USRDIR/DAT/overlay/*.bin  code overlays (MWo3)
PSP_GAME/USRDIR/DAT/movie/*.pmf  PSMF videos (98)
```

## Decrypted EBOOT

- **Non-relocatable** executable ELF (`ET_EXEC`), base and entry point `0x08868000`, module `mainPSP`.
- `.text` 0x3C8DE8 bytes (~1 million instructions), `.data` 0xAD640, no symbols.
- 243 imports: IoFileMgr, ThreadMan, sceGe_user, sceDisplay, sceCtrl, sceAudio, sceAtrac3plus, sceSasCore,
  sceMpeg, sceUtility, sceNetAdhoc*, sceLibFont, scePower, sceRtc, sceUmdUser…
- `psp_analyze` (PSPRecomp): 21,810 functions, 191,146 blocks, 4,301 indirect calls.

## MWo3 overlays

Six overlays share the region at `0x08D75A80` (GameCore and MenuCore, 0x80 bytes each, go at `0x08D75A00`).
The ELF sections (`Adhoc.bin`, `TopMenu.bin`, `InGame1P.bin`, `CafCareer.bin` and their `.rel*`) show that the
linker knows about them.

The game loads the whole file (header included) at its load address and leaves the bss after it. Code
starts at `load + 0x40`. Header (0x40 bytes, little-endian):

| Offset | Field |
|---|---|
| 0x00 | magic `MWo3` |
| 0x04 | id |
| 0x08 | load address |
| 0x0C | text size |
| 0x10 | data size |
| 0x14 | bss size |
| 0x18 | constructor table (in the data part) |
| 0x1C | destructor table |
| 0x20 | name (ASCII) |

Since they share an address, `tools/overlay_elf.py` wraps each one in an ELF and the recompiler emits it with its
own prefix (`f_topmenu_<addr>`, `g_funcs_topmenu`). The runtime dispatches based on the loaded overlay.

| Overlay | id | text | data | bss | Functions |
|---|---|---|---|---|---|
| Adhoc | 3 | 0x66F2C | 0x2614 | 0x34000 | 5727 |
| TopMenu | 4 | 0x42678 | 0x8F48 | 0xB80 | 3135 |
| InGame1P | 5 | 0x47778 | 0xB48 | 0x87B80 | 2584 |
| CafCareer | 6 | 0xA6A98 | 0xE1A8 | 0x1780 | 5956 |

## PPK

```text
0x00  u32 version (1)
0x04  u32 header size (0x14)
0x08  u32 entry count
0x0C  u32 ? (1)
0x10  u32 table sectors
0x800 table: N × { u32 start_sector, u32 size, u32 name_hash }
```

Sector = 0x800 bytes. Names are not stored, only their hash. `tools/ppk.py` extracts and classifies by header.

Contents of `data.ppk`: 3198 ATRAC3plus RIFF/WAVE, 929 GIM textures, 6 MWo3 overlays, 166 `STAR`, 13 `WISB` and
other menu, animation and parameter blocks.
