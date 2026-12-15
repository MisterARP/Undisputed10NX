# Instalador web (GitHub Pages)

Objetivo: una página alojada en GitHub Pages donde el jugador elige su ISO y recibe un `.zip` para la microSD.
**Todo el trabajo se hace en su navegador.** Ni el repositorio ni la página contienen nada del juego, y nada del juego
sale del equipo del jugador.

## Etapas en el navegador

| # | Etapa | Cómo |
|---|---|---|
| 1 | Leer la ISO y comprobar `ULES01410` + hash del EBOOT | JS (File API, `crypto.subtle`) |
| 2 | Descifrar el EBOOT | pspdecrypt (GPLv3) compilado a WebAssembly, en `installer/web/vendor/` con su licencia |
| 3 | Traducir MIPS → C (EBOOT + 4 overlays) | `recomp/` en Python, ejecutado con Pyodide |
| 4 | Compilar el C para AArch64 | clang en WebAssembly (`tools/webtc`, workflow `webtc`), un Web Worker por núcleo |
| 5 | Enlazar con el runtime precompilado | lld en WebAssembly + `runtime-bundle` (libruntime.a, libnx, newlib, SDL2, Mesa; workflow `runtime`) |
| 6 | ELF → NRO | `elf2nro` (switch-tools, ISC) en WebAssembly o JS |
| 7 | Empaquetar | zip en streaming: `switch/undisputednx/{undisputednx.nro, image.bin, config.txt}` + ISO como `game.iso` |

Lo que se publica en Pages es solo código abierto: la página, el compilador, el runtime y las librerías de Switch con
sus licencias. Lo derivado del juego (EBOOT descifrado, C generado, `.nro`, `image.bin`) solo existe en memoria del
navegador del jugador y en el zip que descarga.

## Estado

- [ ] `webtc`: clang + lld AArch64 en WebAssembly (CI)
- [ ] `runtime`: bundle precompilado del runtime y librerías (CI con devkitA64)
- [ ] pspdecrypt y elf2nro en WebAssembly
- [ ] Recompilador en Pyodide
- [ ] Página: etapas, Web Workers, zip en streaming, despliegue en Pages
