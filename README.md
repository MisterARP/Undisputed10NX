<h1 align=center>UndisputedNX</h1>

<p align=center><b>UFC Undisputed 2010 (PSP) como homebrew nativo para Nintendo Switch.</b></p>

No es un emulador. El código MIPS (Allegrex) del juego se **recompila estáticamente** a C y se compila para ARM64
como un `.nro`, enlazado con un runtime HLE que sustituye al firmware, la GPU (GE), el audio y la E/S de la PSP.

> [!IMPORTANT]
> **Este repositorio no contiene nada del juego**: ni ISO, ni EBOOT, ni código generado a partir de él, ni texturas
> o audio. Necesitas tu propia copia. El instalador construye el port en tu PC a partir de ella, y lo que construye
> es solo para tu consola: no lo compartas.

> [!WARNING]
> **Estado: en desarrollo, todavía no jugable.** El instalador, la extracción y el análisis del ejecutable funcionan;
> el runtime de Switch y el `.nro` están en construcción. Consulta [docs/ROADMAP.md](docs/ROADMAP.md).

## Edición soportada

| Game ID | Edición | SHA-1 de la ISO |
|---|---|---|
| `ULES01410` | Europa (En, Fr, De, Es, It) v1.00 | `2b838e38279099c2a0fd0629563a089338b5bbb7` |

UFC Undisputed 3 nunca salió para PSP: la única entrega de PSP es la 2010.

## Instalación (instalador web)

Necesitas Windows 10 u 11, Python 3.11 o superior, unos 4 GB libres y tu ISO.

1. Descarga este repositorio (botón **Code → Download ZIP**) y descomprímelo.
2. Haz doble clic en **`Instalar UndisputedNX.bat`**. Se abre una página en tu navegador servida solo desde tu
   propio PC (`127.0.0.1`).
3. Pega la ruta de tu ISO y pulsa **Construir el port**. El instalador:
   1. comprueba que la ISO es `ULES01410` y que el EBOOT es la versión soportada;
   2. extrae el disco;
   3. descifra el EBOOT con [pspdecrypt](https://github.com/John-K/pspdecrypt) (se descarga una vez y se
      comprueba por SHA-256);
   4. desempaqueta los archivos `.ppk`;
   5. traduce el código MIPS a C;
   6. compila `undisputednx.nro` con devkitA64;
   7. deja la carpeta lista en `output/switch/undisputednx/`.
4. Copia `output/switch` a la raíz de tu microSD.

También puedes usarlo sin navegador: `python installer/install.py "ruta\a\tu.iso"`.

## En la Switch

Requiere Atmosphère y hbmenu.

```text
sdmc:/switch/undisputednx/
├── undisputednx.nro   # compilado en tu PC
├── game.iso           # tu ISO ULES01410
├── config.txt         # ajustes
├── ms0/PSP/SAVEDATA/  # partidas guardadas
└── logs/              # registro de la sesión
```

Ábrelo desde hbmenu en **modo aplicación** (mantén **R** al abrir cualquier juego instalado). En modo applet
(desde el Álbum) no hay memoria suficiente.

## Estructura

```text
installer/   instalador web local (install.py + ui.html) y datos de la edición soportada
tools/       herramientas de formatos del juego (ppk.py)
recomp/      recompilador estático Allegrex → C
runtime/     runtime HLE de PSP (hilos, E/S, GE → OpenGL ES, audio ATRAC3+/SAS)
nx/          capa de Switch (libnx) y script de compilación del .nro
docs/        formatos, análisis del ejecutable y hoja de ruta
```

## Créditos

- [tkdr-nx](https://github.com/Erikssen04/tkdr-nx) (Erikssen) y [tkdr-recomp](https://github.com/gasparegas/tkdr-recomp)
  (gasparegas): arquitectura del recompilador y del runtime de Switch en la que se basa este port (MIT).
- [ben10-nx](https://github.com/LaLemniscata/ben10-nx) (LaLemniscata) y
  [PES6-NX](https://gitlab.com/alexyt2021es/PES6-NX): referencia del instalador y de la distribución sin datos del juego.
- [PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp) y [psprecomp](https://github.com/sp00nznet/psprecomp).
- [pspdecrypt](https://github.com/John-K/pspdecrypt) (GPLv3), descargado por el instalador, no incluido.
- [PPSSPP](https://www.ppsspp.org), referencia de comportamiento del hardware de PSP.

UFC Undisputed es una marca de sus respectivos propietarios. Este proyecto no está afiliado a ellos.

## Licencia

Código de este repositorio: [MIT](LICENSE).
