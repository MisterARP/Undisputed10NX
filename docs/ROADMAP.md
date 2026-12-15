# Hoja de ruta

| # | Hito | Estado |
|---|---|---|
| 1 | Extraer la ISO, descifrar el EBOOT y documentar formatos (PPK, MWo3) | hecho |
| 2 | Instalador web local: validación de la ISO, extracción, descifrado, desempaquetado | hecho |
| 3a | Recompilador Allegrex → C para el EBOOT principal (21 704 funciones, compila para ARM64) | hecho |
| 3b | Recompilar los 4 overlays MWo3 (17 402 funciones más, compilan para ARM64) | hecho |
| 3c | Despacho por overlay cargado en el runtime | pendiente |
| 4 | Runtime HLE (hilos, E/S de `disc0:` sobre la ISO, memoria, utilidades) | pendiente |
| 5 | GE → OpenGL ES 3.2 (base de tkdr-nx), primer frame en pantalla | pendiente |
| 6 | Audio ATRAC3+ / SAS, vídeo PSMF | pendiente |
| 7 | `.nro` que llega al menú principal en una Switch real | pendiente |
| 8 | Combate jugable, guardado, corrección de los errores gráficos que tiene en emulación | pendiente |
| 9 | Resolución 2× / 3×, 60 fps, mandos Joy-Con | pendiente |
