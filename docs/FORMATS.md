# Formatos y análisis de ULES01410

Observaciones hechas sobre una copia propia del juego. Aquí solo hay estructuras y direcciones, nunca datos del juego.

## Disco

```text
PSP_GAME/SYSDIR/EBOOT.BIN        ejecutable cifrado (~PSP, tag D91613F0, tipo 2)
PSP_GAME/USRDIR/DAT/data.ppk     7489 entradas, ~740 MB
PSP_GAME/USRDIR/DAT/game_psp_mpc.ppk, prestartup.ppk
PSP_GAME/USRDIR/DAT/overlay/*.bin  overlays de código (MWo3)
PSP_GAME/USRDIR/DAT/movie/*.pmf  vídeos PSMF (98)
```

## EBOOT descifrado

- ELF ejecutable **no reubicable** (`ET_EXEC`), base y entrada `0x08868000`, módulo `mainPSP`.
- `.text` 0x3C8DE8 bytes (~1 millón de instrucciones), `.data` 0xAD640, sin símbolos.
- 243 importaciones: IoFileMgr, ThreadMan, sceGe_user, sceDisplay, sceCtrl, sceAudio, sceAtrac3plus, sceSasCore,
  sceMpeg, sceUtility, sceNetAdhoc*, sceLibFont, scePower, sceRtc, sceUmdUser…
- `psp_analyze` (PSPRecomp): 21 810 funciones, 191 146 bloques, 4 301 llamadas indirectas.

## Overlays MWo3

Seis overlays comparten la región `0x08D75A80` (GameCore y MenuCore, de 0x80 bytes, van en `0x08D75A00`).
Las secciones del ELF (`Adhoc.bin`, `TopMenu.bin`, `InGame1P.bin`, `CafCareer.bin` y sus `.rel*`) indican que el
enlazador los conoce.

El juego carga el archivo entero (cabecera incluida) en su dirección de carga y deja el bss detrás. El código
empieza en `carga + 0x40`. Cabecera (0x40 bytes, little-endian):

| Offset | Campo |
|---|---|
| 0x00 | magic `MWo3` |
| 0x04 | id |
| 0x08 | dirección de carga |
| 0x0C | tamaño de text |
| 0x10 | tamaño de data |
| 0x14 | tamaño de bss |
| 0x18 | tabla de constructores (en la parte de datos) |
| 0x1C | tabla de destructores |
| 0x20 | nombre (ASCII) |

Como comparten dirección, `tools/overlay_elf.py` envuelve cada uno en un ELF y el recompilador lo genera con su
propio prefijo (`f_topmenu_<dir>`, `g_funcs_topmenu`). El runtime despacha según el overlay cargado.

| Overlay | id | text | data | bss | Funciones |
|---|---|---|---|---|---|
| Adhoc | 3 | 0x66F2C | 0x2614 | 0x34000 | 5727 |
| TopMenu | 4 | 0x42678 | 0x8F48 | 0xB80 | 3135 |
| InGame1P | 5 | 0x47778 | 0xB48 | 0x87B80 | 2584 |
| CafCareer | 6 | 0xA6A98 | 0xE1A8 | 0x1780 | 5956 |

## PPK

```text
0x00  u32 versión (1)
0x04  u32 tamaño de cabecera (0x14)
0x08  u32 número de entradas
0x0C  u32 ? (1)
0x10  u32 sectores de la tabla
0x800 tabla: N × { u32 sector_inicio, u32 tamaño, u32 hash_nombre }
```

Sector = 0x800 bytes. Los nombres no se guardan, solo su hash. `tools/ppk.py` extrae y clasifica por cabecera.

Contenido de `data.ppk`: 3198 RIFF/WAVE ATRAC3plus, 929 texturas GIM, 6 overlays MWo3, 166 `STAR`, 13 `WISB` y
otros bloques de menús, animaciones y parámetros.
