# Traductor x86 → C (`tools/x86c.py`)

Convierte el código YYC de `RivalsofAether.exe` (x86 de 32 bits) en C, que se compila para la Vita.
Lo que genera deriva del juego: **solo en `work/`**, nunca en el repositorio ni en un VPK público.

## Cadena
1. `tools/petable.py EXE work/gmltable.json`: tabla nombre `gml_*` → dirección, sacada de `.data` (6779 funciones).
2. `tools/ranges.py work/gmltable.json <texto>...`: rangos de las funciones elegidas.
3. `objdump -d -M intel --no-show-raw-insn` (WSL, binutils 2.46) en esos rangos.
4. `tools/x86c.py EXE DESENSAMBLADO TABLA SALIDA.c` + `tools/x86rt.h`.

## Modelo
| Pieza | Decisión | Por qué |
|---|---|---|
| Punteros | Puntero del juego = puntero de la Vita (las dos son de 32 bits); no se suma ninguna base | Ningún coste por acceso a memoria |
| Datos de la imagen | Las constantes que marca `.reloc` y caen en datos se desplazan con `D()` | La Vita no deja cargar en 0x400000 |
| Código | Las direcciones de código se quedan como en el original; las llamadas indirectas pasan por `dispatch()` | Tablas de funciones y vtables sin reescribir |
| Registros | `ebx/esi/edi/ebp` locales (los conserva quien es llamado, ABI de MSVC); se pasan `esp/ecx/edx`; vuelven `eax/edx`; el `esp` final va en `g_esp` | Así no hay que guardar 8 registros en cada llamada |
| Flags | Variables locales; gcc elimina los que nadie lee | — |
| x87 | Solo aparece `fstp` del double devuelto por una llamada → `g_st0` | Medido: 0 `fld` en 483 124 instrucciones |
| SSE2 | Unión de 128 bits por registro xmm | — |
| `jmp [r*4+tabla]` | Se lee la tabla del `.exe` y se convierte en `switch` | — |
| SEH (`fs:0`) | Bloque global `g_fs` | Las excepciones C++ quedan fuera por ahora |

## Primeras medidas 🖥️ (30-11-2026)
- Zetterburn completo (44 funciones), más `state_update` y `hurtbox_collision`: **483 124 instrucciones, 0 sin traducir**, 147 funciones externas del runtime.
- Mezcla: `mov` 27 %, `push` 14 %, `call` 9,7 %, `add` 9 %, `lea` 9 %; SSE2 3 %; x87 0,4 % (solo `fstp`).
- Tamaño ARM (gcc 15.2, `-O2 -mthumb`, Cortex-A9): **723,4 KiB de x86 → 821,2 KiB de ARM (×1,14)**.
  Si se mantiene en todo el juego, los 81 MiB de código serían ~92 MiB en la Vita ⚠️.
- Nada probado todavía en la Vita; falta el runtime (las 147 funciones externas) para poder ejecutarlo.

## Funciones gigantes (1.2) 🖥️ (30-11-2026)
`state_update` (598 KiB de x86, 145 799 instrucciones) y `hurtbox_collision` (607 KiB) no compilaban en más de 1 h.

**Causa real: un fallo del traductor, no gcc.** Cada `switch` de GML sale en x86 como `cmp reg, N; ja default; jmp [reg*4+tabla]`, y MSVC deja todas las tablas de una función pegadas. El traductor leía la tabla hasta encontrar una dirección fuera de la función, así que se tragaba las tablas vecinas: `switch` de ~2700 casos en lugar de 14, miles de etiquetas falsas y cientos de entradas falsas entre trozos (un trozo de 2000 instrucciones: 1,08 MB de C, 138 KB de ARM y 81 s).
**Arreglo:** `swcount()` toma el número de casos del `cmp reg, N` previo (los 447 `switch` de lo traducido siguen ese patrón). El C de lo traducido pasa de 117 MB a 40 MB.

**Cortes por coste** (`cuts()`, `SMART`): cada frontera se busca entre 0,6 y 1,4 × `CHUNK` donde menos cuesta: 4 × saltos que la cruzan + registros vivos + 1 si se sigue de largo (no hay `jmp`/`ret` justo antes). Reduce las entradas entre trozos un 35–48 %.

`state_update`, gcc 15.2 `-O2`, 8 procesos en paralelo (i7-4770), ya con el arreglo:
| Trozo | Cortes | Archivos | Entradas entre trozos | ARM | ×x86 | Pared | CPU | Trozo más lento |
|---|---|---|---|---|---|---|---|---|
| 1000 | fijos | 147 | — | 844 KB | 1,41 | 74 s | 581 s | 8 s |
| 2000 | fijos | 74 | 890 | 782 KB | 1,31 | 60 s | 472 s | 11 s |
| 4000 | fijos | 38 | 533 | 740 KB | 1,24 | 64 s | 482 s | 22 s |
| 8000 | fijos | 20 | 376 | 721 KB | 1,20 | 89 s | 631 s | 47 s |
| 2000 | por coste | 88 | 595 | 750 KB | 1,25 | 69 s | 545 s | 16 s |
| **4000** | **por coste** | 44 | 341 | **725 KB** | **1,21** | 76 s | 547 s | 29 s |
| 8000 | por coste | 23 | 197 | 704 KB | 1,18 | 93 s | 600 s | 56 s |
| 4000 `-O1` | por coste | 44 | 341 | 763 KB | 1,27 | 41 s | 304 s | 16 s |
(Tiempos con ruido: el PC compilaba otras cosas a la vez.) Antes del arreglo: más de 1 h y 132 KB por cada trozo de 8000.

Elegido: **`CHUNK = 4000` con cortes por coste y `-O2`** (`-O1` ahorra 45 % de CPU pero da +5 % de código; estas funciones se ejecutan en cada paso de cada jugador, así que se prima el código).
`tools/split.py` ahora pone cada trozo en su propio `.c` para compilarlos en paralelo.

**Lote completo** (47 funciones, 1,86 MiB de x86, 173 archivos): **2,23 MiB de ARM (×1,20)**, 398 s de pared y 2884 s de CPU con 8 procesos; el archivo más lento 52 s.
Pendiente: probar la función entera sin trocear ahora que el `switch` está arreglado (la prueba quedó invalidada por un fallo del guion de medida) y medir en la Vita el coste de los saltos entre trozos.

## Conversor: de la copia de Steam al VPK (22-12-2026)

`CONVERTIR.bat` (doble clic) o `python -X utf8 tools/convertidor/convertir.py`. Todo en Windows, sin WSL. Opciones: `--juego`, `--procesos`, `--hasta juego|traducir|compilar|vpk|datos`, `--comprobar`, `--trabajo` y `--salida`.

| Paso | Hace | Sale en `work/conv` |
|---|---|---|
| Preparar | `preparar.py`: lo que falte, en versiones fijas con SHA-256, con permiso, a `work/herramientas` | — |
| Traducir | `objdump` de `.text` → **`fixtext.py`** → `petable.py`, `funcs.py`, `ebp_in.py`, `abi.py` → `x86all.py` | `c/` (4473 archivos) |
| Compilar | Cada `.c` una sola vez: `-O2` los 1836 más usados (con `frio.bin`) y el motor; `-Os` el resto. Renombra las funciones que trae `rt_engine.c` | `o/` |
| VPK | vitaGL de `tools/third_party/vitaGL`, capa de la Vita, enlace. LiveArea: `work/livearea` si existe; si no, de `splash.png` | `run/` |
| Datos | Texturas, sonidos, shaders, `data.win` recortado, avisos con botones de la Vita | `datos/` |

- ⚠️ **`fixtext.py` es obligatorio.** No estaba documentado: sin él, `funcs.py` encuentra 6 funciones menos y 64 archivos de C salen distintos.
- `frio.bin`: un par de bits por bloque de código (frío o no), medido en el PC con `cold.py`. Se rehace comparando `work/h2/c` con `work/h2/ccold`. Está en `tools/convertidor/` (publicado por decisión del usuario, 22-12-2026: solo nombres de `.c` generados y dos bits por bloque, nada del juego); si se rehace la traducción hay que rehacerlo. También se busca en `work/convertidor/`; sin él todo el GML va con `-Os` (más lento).
- Red: `RED_VERSION` en `tools/version.h` decide qué consolas se juntan. **Subirla a mano** cuando cambie algo de la partida o del protocolo.

## Idea: VPK público que convierte en la propia Vita (26-12-2026) 🔶 (publicada en la v0.6.0; sin ver en consola)

El VPK de ahora no se puede publicar: `eboot.bin` lleva el código del juego traducido. Y el conversor de PC no se puede llevar a la consola: escribe 1,2 GB de C y usa gcc unas 3 horas. Hace falta un traductor directo de x86 a ARM.

- **VPK público:** el conversor, nuestra capa ya compilada (`rt_*`, `vita_run`, vitaGL), las fuentes y una LiveArea propia (la actual lleva arte del juego). Nada del juego.
- **Primer arranque:** el usuario copia su carpeta de Steam a `ux0:data/rivals`. El conversor comprueba el SHA-256 del `.exe`, traduce función a función leyendo y escribiendo en la tarjeta, une el resultado con nuestra capa y deja un segundo ejecutable en la carpeta de la app. Después lo abre con `sceAppMgrLoadExec` (la red ya lo usa para reabrir `eboot.bin`; con otro ejecutable, sin probar). También tiene que convertir texturas, sonidos, shaders y `data.win`, que hoy son guiones de Python.
- **Tamaño estimado** (`work/tmp/est_thumb.py`: suma de bytes por instrucción sobre el `.exe`, con los 8 registros de x86 en 8 de ARM; no es código generado): GML 60,6 → 91,1 MiB y motor 2,7 → 4,8 MiB; **unos 96 MiB**, frente a 71,3 MiB de todo el ejecutable actual con gcc. No cuenta quitar escrituras muertas (número de línea) ni la recuperación de excepciones, que ya no se traduce. La .42 llegó a cargar 92,4 MiB de código, pero sin el juego en marcha.
- **Fase 1, medido en el PC el 26-12** (`tools/directo/`, experimental, no lo usa el conversor): traduce las 28 163 funciones en 7,8 s; **54,1 MiB** de código (GML 51,0 + motor 3,1), no 96: la estimación de arriba se quedó muy alta. Los 71,3 MiB de hoy incluyen además nuestra capa. En la última pasada, 2 808 de 2 817 funciones dan lo mismo que el x86 original con datos al azar (`banco.c`); faltan revisar 9 (varias pueden ser del propio banco) y probar el resto. Quedan instrucciones sin tratar (122 sin decodificar, 95 de paridad, 80 constantes lejos…). **Velocidad: sin medir**, y es lo que decide.
- **Fase 2, visto en Vita3K el 27-12** 🖥️ (no en la consola): el juego arranca con el código del traductor directo en vez del de gcc, llega al título y juega el combate de demostración de 4 (1680 pasos, sin cerrarse). Traducir, enlazar y hacer la VPK tarda menos de un minuto. Unión con la capa nativa: `dasm.S` y `rtn_dir.c`.
  - Fallos encontrados: `movd xmm, r32` no ponía a cero los bits 32–63 (entero sin signo a double con `movd`+`movq`+`fild`); faltaban `xlat`, `sahf`/`fcomi` seguidos de `jp` y `jecxz` con indicadores vivos. La memoria de destinos de `h_icall` no debe guardar `dispatch_miss`: los métodos de Direct3D pasan por ella y miran `g_dispatch_miss`, que se escribe en cada llamada.
  - Banco: `INTERIOR=n` entra además en n bloques interiores de cada función; la cobertura pasa del 11 % al 36–48 % de las instrucciones de la muestra (unas 9 900 funciones). En código del juego solo quedan diferencias del propio banco (saltos por tabla con índice al azar, recursión); en el motor hay casos sin revisar.
  - 🖥️ **La partida ya es igual con los dos traductores:** en el combate repetible (`banco.txt`) coinciden las trece marcas del paso 60 al 780. Antes se separaban en el 186, y **el equivocado era el de gcc** (`x86c.py`), no el directo.
  - **Fallo de `x86c.py`, desde el 4-12 y en todas las versiones publicadas hasta la 0.5.0:** en las formas `DC`/`DE` entre registros, `E0+i` es `st(0) - st(i)` y `E8+i` es `st(i) - st(0)` (igual con la división, `F0`/`F8`), al revés que en `D8`; la tabla las tenía cambiadas. Son 5 sitios de la biblioteca matemática (`57a2821`, `57a2b40`, `57a2b60`, `57abf10`, `57ad550`). `57a2b40` es `atan2`: con x negativa daba el ángulo reflejado en vertical, y `point_direction(0, 0, -4.31, -4.31)` salía 225 en vez de 135. Comprobado con los mismos bytes en una CPU x86. Corregido; hay que volver a generar `t00318.c` y `t00319.c` y compilarlos. ⬜ Sin ver en la consola.
  - Cómo se encontró: copia de `rt_engine.c` que vuelca las variables de los luchadores en cada paso y, en los pasos dudosos, cada función integrada con argumentos y resultado (`work/directo/vol/`). El banco no lo veía porque sustituye las llamadas y no comparaba `xmm0` ni `st(0)` al volver; con `ANG=1` ahora sí.
  - Velocidad en Vita3K, mismo tramo del combate de 4 (pasos 0–600), «juego» por fotograma: directo 18,5 ms; gcc 12,8 y 17,4 ms en dos pasadas. Con tanto ruido solo se puede decir que no es más rápido y que es del mismo orden (entre un 5 y un 45 % más). ⬜ Falta medir en la consola, que es lo que decide.
  Uso (MSYS2 MINGW32): compilar `directo.c emit.c x86dec.c` y ejecutar `directo roa.exe funciones.tsv nat.txt salida`; `nat.txt` sale de `nat.py`. La salida deriva del juego: siempre a `work/`.
- **Fase 3, visto en Vita3K el 27-12** 🖥️ (no en la consola): la VPK traduce ella sola el `.exe` y abre el juego. `convierte.c` + `vita_main.c`; se monta con `tools/directo/vpk.sh` (sale a `work/directo/f3/`).
  - **Cómo:** la VPK (4 MB) lleva una **plantilla**, el ejecutable ya enlazado con nuestra capa y el hueco del código a cero (sin comprimir, para que el hueco esté en un sitio fijo), y `fun.bin` (`prepara.py`): dónde empieza y acaba cada función, sin nombres, y los SHA-256 del `.exe` y del resultado. La consola copia la plantilla a `ux0:app/RIVRUN001/juego.bin`, rellena el hueco región a región (12 MiB), pone al final los puentes, comprueba el SHA-256 y lo abre con `sceAppMgrLoadExec("app0:juego.bin")`. Las siguientes veces abre directo (`juego.ok` lleva la cabecera de `fun.bin`: con otra versión, convierte otra vez).
  - **Resultado:** idéntico al que se enlaza en el PC (salvo los 32 bytes de resumen de la cabecera del SELF y 4 del identificador del módulo, que nadie recalcula) y el combate repetible da las mismas marcas. Tarda entre 70 y 111 s en Vita3K, según la carga del PC; en el PC, 10 s. ⬜ En la consola, sin medir.
  - **Memoria:** pico de 187 MiB (el `.exe` entero, una región y las tablas); se reservan 280. Con 200 no llegaba por la fragmentación.
  - **Reanudación:** tras cada región se cierra el archivo y se apunta en `juego.est` con su SHA-256; al volver se comprueba cada región y se sigue por la primera que falte o esté mal. Sin eso, cerrar de golpe dejaba la región sin sus últimos 3,5 KB (visto en Vita3K, que además no implementa `sceIoSyncByFd`). Probado: parar con CÍRCULO y cerrar el emulador de golpe; en el PC, además, cortar con todo escrito y estropear una región. Un `.exe` que falta o de otra versión da un mensaje claro.
  - ⬜ **Falta en la consola:** abrir otro ejecutable con `sceAppMgrLoadExec`, escribir en `ux0:app`, si acepta el resumen sin recalcular del SELF, tiempo y calor.
  - **Primera prueba en una Vita (.76, 27-12), dos cosas que Vita3K no enseña:** (1) crear o abrir para escribir en `ux0:app/RIVRUN001/` da `8001000d` con `app0:` montado; tras `sceAppMgrUmount("app0:")` se puede, y `sceAppMgrLoadExec("app0:juego.bin")` funciona después (visto con una sonda). (2) El juego se cerró en el arranque, en una resta dentro de `memset`, con parada `0x10006` en el volcado: hipótesis, `sp` fuera de la pila del hilo; ahora la pila del juego está dentro (`main.c`), **sin confirmar en consola**. Tiempos de la conversión en la Vita: exe 53 s, plantilla 24, traducir 102, comprobar 25, data.win 38, texturas 138, sonido 65, data.win nuevo 7 = 452 s.
  - **Lo que Vita3K no enseña (27/28-12, visto en la .76):** (1) con `app0:` montado no se puede escribir en `ux0:app`; (2) `sp` fuera de la pila del hilo cierra el programa (0x10006); (3) `vldr`/`vstr` en direcciones que no son múltiplo de 4 dan 0x30004: ahora solo se usan con `esp` y variables globales, y lo demás va con `vld1`/`vst1` (el código crece un 2 %). `armsim.c` marca ya esos accesos.
  - **Textos corridos (28-12):** el ancho de una frase se cortaba en la primera letra. En un bucle, los indicadores se guardaban en `r9` durante la conversión de decimal a entero, y el salto intermedio a la rutina de ayuda carga siempre `r9`. Ahora van en `r8`. El banco no lo veía porque sustituye esas rutinas: ahora ensucia los mismos registros que las de verdad.
  - **Salir (28-12):** la biblioteca de C mira `fs:[0x30]` (PEB) al cerrar y estaba a cero; hay una tabla mínima en `main.c`.
  - **Por qué iba lento (28-12, contado en Vita3K):** unas 290 millones de instrucciones pasaban por el intérprete (`h_slow`) en un arranque y una partida; cada una guarda todos los registros y vuelve a decodificar. La mayoría era un solo desplazamiento de byte según `cl`. Ahora se traducen en línea (`rapida`, `emit.c`) los desplazamientos de 8 y 16 bits, `div`/`idiv` de 32 bits (en coma flotante: el A9 no divide enteros), `psrlq`/`psllq` con constante, `psubd`, `unpckhpd`, `pextrw`, `bts`/`btr`/`btc`, `bsr`, `fnstcw` y `stmxcsr`, siempre que nadie lea los indicadores. Quedan 4,6 millones, sobre todo `maxsd`, los desplazamientos por registro SSE y el x87. 🖥️ Mismas huellas; el arranque en Vita3K, de 206 a 122 s. ✅ En la .73 (PCH-1001, 444 MHz), la misma partida antes y después: la carga inicial baja de unos 250 a 140 s; el combate de 4 mejora poco (del orden de un 5 %, más en el tramo peor: 46 → 36 ms por fotograma). [CPU-bound]
  - **Segunda tanda (28-12):** también en línea `sqrtsd`, `minsd`/`maxsd`, `minss`/`maxss`, `psrlq`/`psllq` por registro y `fldcw`. 🖥️ Banco contra el x86 en las 129 funciones que cambian: 122 iguales y 7 distintas, las mismas 7 que con el traductor anterior. Combate repetible en Vita3K: 21 huellas comunes, ninguna distinta. ✅ En la .73 (PCH-1001, 444 MHz), VPK que se convierte sola, mismo combate que la v0.6.3 (28 huellas comunes, ninguna distinta): en los tramos pesados de 4, de 31,2 a 30,1 ms de media por fotograma (un 4 % menos) y el peor de 37,5 a 34,3 ms. Las ventanas del medidor caen 60 pasos más tarde, así que las cifras son aproximadas. [CPU-bound]: la lógica sola ocupa de 15 a 22 ms. Sigue en el intérprete el x87.
  - **x87 en línea (28-12):** las funciones más pesadas casi no tienen instrucciones interpretadas propias; el intérprete lo usan sobre todo las que ellas llaman (unas 3.500 por paso en el combate, casi todas x87). Ahora van en línea las cuentas y comparaciones x87, `fld`/`fst`/`fxch`, `fnstsw`, `cvtss2si` y `sqrtps`. `h_entry` deja en `g_fs[3]`, `[5]` y `[7]` las direcciones de `g_ftop`, `g_fpr` y `g_fsw`: el traductor y `dasm.S` tienen que ir juntos (la plantilla de `RivalsConversor.exe` se rehace con la versión). Banco contra el x86 en las 305 funciones que cambian: 298 iguales y 7 distintas, las mismas 7 que con el traductor anterior. Combate repetible en Vita3K: 23 huellas comunes, ninguna distinta. ✅ En la .73 (444 MHz), VPK que se convierte sola, mismo combate que la tanda anterior (32 huellas comunes, ninguna distinta): en seis ventanas del combate de 4, de 30,1 a 29,3 ms de media por fotograma (un 3 % menos), la peor de 34,3 a 33,1 ms y la lógica de 18,1 a 17,6 ms. Las ventanas no caen en el mismo paso exacto (hasta 60 de diferencia), así que son cifras aproximadas. [CPU-bound]: la lógica sola ocupa de 14 a 20 ms. Lejos aún de 16,7 ms.
  - **`RivalsConversor.exe` (27-12, 🖥️):** `tools/directo/conversor_pc.{c,sh}` -> `work/pc/`. El mismo `convierte.c` y `datos.c`, con la VPK pública dentro como recurso. Saca la VPK con `juego.bin` y `juego.ok` ya puestos (sin plantilla) y `data/rivals`. En el PC de trabajo, 32 s en total. Datos idénticos byte a byte a los de Python y `juego.bin` igual al de la consola virtual; la VPK abre directa en Vita3K, sin pasar por el conversor. Al llevar el juego hecho, no escribe en `ux0:app`.
  - **Fase 5, publicada en la v0.6.0 (27-12):** se buscaron en la VPK trozos de 32 bytes o más iguales al `.exe` o a `data.win`: solo salen nombres de funciones de Windows y Steam, tablas matemáticas estándar y dos listas cortas de direcciones. `fun.bin` y `nat.txt` son direcciones, sin nombres ni código. Lleva la LiveArea con arte del juego por decisión del usuario. `RED_VERSION` sube a 3: el arreglo de `atan2` cambia la partida.
- **Fase 4, visto en Vita3K el 27-12** 🖥️ (no en la consola): `datos.c` hace en C lo de `texconv.py`, `texpack.py`, `sndpack.py`, `shdrconv.py`, `datacut.py` y `vitabot.py`. El usuario copia su carpeta de Steam a `ux0:data/rivals` y no necesita el PC para nada más.
  - **Comparado con los de Python:** `sonido.pak`, `paginas.bin`, los 14 shaders, los 4 textos y `data.win` salen idénticos byte a byte. Las 98 páginas de textura, iguales una vez descomprimidas (el LZ4 es propio: `paginas.rvz` mide 20,3 MB en vez de 16,9; la página mayor, 0,65 MB, y `gfx.c` admite 1). `texconv.py` ahora ordena los empates de forma estable: antes dependían de la CPU, y 27 páginas de las publicadas difieren en la paleta o en unos pocos píxeles.
  - **Tiempo:** 13 s en el PC; en Vita3K, todo (código y datos) 197 s con el PC cargado. ⬜ En la consola, sin medir.
  - **Reanudación:** cada archivo se escribe con otro nombre y se renombra al acabar; las texturas siguen por la página en que iban, comprobando el CRC de las hechas. El `data.win` original queda como `data_steam.win`. Si los datos ya venían convertidos del PC, los usa tal cual.
- **Riesgos, por orden:** 1) memoria: unos 25 MiB más que ahora; 2) velocidad: sin gcc el código será más lento, y falta medir cuánto; 3) saltos de más de 16 MiB, que necesitan puentes.
- **Fases:** 1) traductor directo en C, ejecutado en el PC, comparado función a función con el actual, y medir tamaño y velocidad; si no cabe o va lento, se para aquí. 2) Unirlo a nuestra capa y arrancar el juego. 3) Llevarlo a la consola con pantalla de progreso y reanudación. 4) Conversión de datos en C. 5) Publicar el VPK en Releases.
- La fase 1 también sirve al conversor de PC: sin gcc, la conversión dejaría de depender del paso de 2 horas largas de compilación.

## Regenerar work/ (comprobado el 30-11-2026 en la PC de casa)
`work/` no está en el repo. A partir de `RivalsofAether.exe` de Steam (SHA-256 en VIABILIDAD.md):
1. `cp "<Steam>/Rivals of Aether/RivalsofAether.exe" work/roa.exe`
2. `python -I tools/petable.py work/roa.exe work/gmltable.json`
3. `python -I tools/ranges.py work/gmltable.json zetter state_update hurtbox_collision > work/zranges.txt` (en Windows sale con CRLF, igual que el original)
4. `zdis.txt`, en WSL (binutils 2.46) desde `work/`, con un script `.sh` (por `wsl -- bash -c '...'` las variables se expanden antes de tiempo):
   `while read a b n; do objdump -d -M intel --no-show-raw-insn --start-address=0x$a --stop-address=0x$b roa.exe | grep -E "^ +[0-9a-f]+:" | sed "s/^/$n\t/"; done < zranges.txt > zdis.txt`
   Tarda más de 10 min. SHA-256 de referencia: `f205e2c3ad56dac5c4bcacdeec4c4c490d15f54719d911acdfbda49a4ac7833a` (483 124 líneas).
5. `python -I tools/x86c.py work/roa.exe work/zdis.txt work/gmltable.json work/ztrans.c` y `python -I tools/split.py work/ztrans.c work/zsplit`

## Traducir funciones del runtime (01-12-2026)
Al traducir las 9 funciones del runtime más llamadas (banco de 9.4, `work/vita_rtn/zranges_rt.txt`) salieron dos fallos del traductor, que no afectaban al código GML (su `ztrans.c` no cambia):
- **Instrucciones que faltaban:** `cvtpd2ps`, `cvtdq2ps`, `cvtps2pd`, `cvtdq2pd` (las usa `YYCompareVal` para comparar en float) y `lahf`. Ya están.
- **`switch` de dos niveles:** MSVC pone `movzx eax, BYTE PTR [ecx+tabla]` (kind → caso) antes del `jmp [eax*4+tabla2]`, y esa tabla de bytes está **dentro de `.text`**, que no se carga en la Vita. Ahora se copia como constante en el C (`static const uint8_t t[n]`), con el tamaño del `cmp reg, N` previo.

⚠️ **Pendiente:** `__dtol3` (`0x57AF9D0`) y `__ltod3` (`0x57AFAD0`), de los helpers de MSVC para int64↔double, reciben o devuelven el valor en **`xmm0`**. El traductor solo pasa esp, ecx y edx y devuelve eax/edx, así que estas llamadas no se pueden traducir todavía (en el banco se marcan como "fuera"). Hay que darles una versión nativa con su convenio o pasar `xmm0` en `g_st0`/un global.

## El `.exe` entero (1.3 y 1.4) 🖥️ (01-12-2026)
**Desensamblado completo** (1.3): `objdump` de todo `.text` (0x401000–0x57BC7EB) en WSL, en **16 s: 22 268 251 instrucciones, 700 MB** (`~/rv/zdis_all.txt`, fuera del repo). En `/mnt/c` sería mucho más lento: todo esto se hace en el disco de WSL.

**Funciones** (1.4, [tools/funcs.py](../tools/funcs.py), un recorrido en streaming de 60 s). Entradas: la tabla `gml_`, los destinos de `call` directos y los punteros a código de `.reloc` (vtables, callbacks, manejadores). Dos cosas de este exe:
- **Las tablas de `switch` de GML están en `.rdata`**, no en `.text`: 36 837 tablas y 543 883 ranuras de `.reloc` que **no** son entradas. Se reconocen desde cada `jmp [reg*4+T]` y se acotan con el `cmp reg, N` previo. Sin esto salían 748 000 "funciones" y 440 000 saltos entre funciones.
- **474 914 funclets de desenrollado de excepciones** (MSVC: `lea esi,[ebp-X]; mov ebp,[esi+Y]`). Liberan los temporales `YYRValue` o llaman a `terminate` cuando salta una excepción C++. Son la cuarta parte del código y solo corren si se lanza una excepción (1.7).

Cada función va de su entrada a la siguiente. Dentro se sigue el flujo desde la entrada para separar el código de los datos que objdump decodifica (2 MiB):

| Tipo | Funciones | x86 | Instrucciones alcanzables |
|---|---|---|---|
| GML (scripts y eventos) | 6779 | 60,6 MiB | 15 732 856 |
| Runtime de GameMaker, CRT y bibliotecas | 21 106 | 2,7 MiB | 819 807 |
| Funclets de excepción | 474 914 | 20,4 MiB | 5 236 024 |
| **Total** | 502 799 | 83,7 MiB | 21 788 687 (97,8 % de lo desensamblado) |

**Traducción por lotes** ([tools/x86all.py](../tools/x86all.py)): recorre `funciones.tsv` y el desensamblado en streaming, traduce cada función con `x86c.Fn` en 8 procesos (solo las instrucciones alcanzables; el resto sale como `;`) y escribe trozos de 16 MB de C. WSL tiene 5 GB de RAM: `x86c.Gen` no puede cargar el desensamblado entero.
GML + runtime (sin funclets): **27 885 funciones, 16 552 663 instrucciones, 2186 sin traducir (0,013 %), 0 errores, 134 s, 1,2 GB de C en 71 trozos.** En el GML no queda ninguna sin traducir.

Instrucciones añadidas al traductor para llegar ahí: `leave`, `mul`/`imul`/`div`/`idiv` de un operando, `cwde`/`cbw`, desplazamientos de 8 y 16 bits (y ahora con `cf`), `rol`/`ror`, `bt`/`bts`/`btr`/`btc`, `shld`/`shrd`, `rep stos`/`rep movs`, SSE empaquetado (`addpd`…`divps`, `maxss`/`minss`, `paddd`/`psubd`/`pcmpeqd`, `pshufd`, `psrlq`/`psllq`, `psrldq`/`pslldq`, `pextrw`). Para el x87, el int64↔double que hace MSVC: `fild`, `fistp`/`fisttp`, `fnstcw`/`fldcw`, con la palabra de control en `g_fpucw` y redondeo según RC.
⚠️ El x87 sigue modelado como un solo `st0` en double (no 80 bits): un `fild` de un int64 por encima de 2^53 puede redondear distinto.

**Pendiente:**
- Lo que queda sin traducir está en la CRT y las bibliotecas: aritmética x87 (`fld1`, `fldz`, `fmul`, `fxch`…), atómicas con `lock`, `shufps`, `pinsrw`, `pmovmskb`, `bsr`… Además hay `push es/cs/ss` y `(bad)`, que casi seguro son datos que el flujo alcanza tras llamadas que no vuelven (`noreturn`).
- 287 destinos de `jmp` caen **a mitad de otra función** (colas compartidas de la CRT): hoy salen como llamadas externas `rt_XXXX`.
- `__dtol3`/`__ltod3` con `xmm0` (ver más arriba).
- Los funclets no se traducen (`x86all.py ... gml,rt`). Si el juego lanza excepciones en partida normal (1.7), habrá que traducirlos (`gml,rt,eh`) o mantener la cadena SEH.

## Tamaño y tiempo de compilación de todo (1.8), por muestra 🖥️ (02-12-2026)
**Primer intento fallido:** se compiló todo en archivos de 16 MB de C con 8 procesos en WSL (5,7 GB de RAM). Cada `cc1` con `-O2` necesitaba varios GB, el sistema se quedó sin memoria y empezó a hacer swap (el PC entero se volvió casi inutilizable). Las 20 compilaciones que terminaron murieron por falta de memoria (`Killed signal terminated program cc1`). **Regla: archivos de 1 MB de C como mucho** (`x86all.py` agrupa hasta `X86ALL_MAXC`, por defecto 1 MiB, y pone cada trozo de una función gigante en su propio archivo `kNNNNN.c`). Con eso la memoria máxima por archivo es de **333 MB**.

**Muestra:** `X86ALL_SAMPLE=0.1 x86all.py … gml,rt` elige cada función según un hash de su dirección (reproducible): 2734 funciones, 5,81 MiB de x86 (el 9,2 % de los 63,3 MiB de GML + runtime), 1,53 M instrucciones, 395 archivos. Se compila en WSL con 4 procesos (`arm-vita-eabi-gcc` 15.2, `-O2 -mthumb`):

| | Muestra | Extrapolado a todo (GML + runtime, sin funclets) |
|---|---|---|
| x86 | 5,81 MiB | 63,3 MiB |
| ARM `.text` | **8,42 MiB (×1,45)** | **~92 MiB** |
| CPU | 2590 s | ~7,8 h |
| Pared | 646 s (4 procesos) | ~2 h con 4 procesos, ~1 h con 8 |
| Archivo más lento | 27 s | — |

El ×1,45 es mayor que el ×1,14–1,21 de las primeras medidas. Aquí el x86 es el tamaño de cada función de entrada a entrada, y la muestra mezcla GML y runtime al azar; aquellas eran funciones de GML concretas. La cifra que vale para el presupuesto es la total: **~92 MiB de código ARM** en la RAM de la Vita (DMR: 381 MiB en total), sin contar los funclets (20,4 MiB de x86).

Fallos de compilación en la muestra: 1 de 395. Un salto a mitad de una instrucción en la CRT generaba un `goto` a una etiqueta que no existe. Ahora sale como instrucción sin traducir (`UNIMPL`).

## Compilación completa (1.8) 🖥️ (03-12-2026)
[tools/build_all.sh](../tools/build_all.sh) en WSL (todo en `~/rv`, fuera del repo), 4 procesos, `arm-vita-eabi-gcc` 15.2, `-O2 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard`:

| | Resultado |
|---|---|
| Traducción (`x86all.py … gml,rt`, 8 procesos) | 175 s; 27 885 funciones, 16 552 663 instrucciones, 2242 sin traducir (0,0135 %), 0 errores, 289 externas; 1,2 GB de C en 413 archivos + 4066 trozos de funciones gigantes |
| Compilación | **4479/4479 sin fallos**; 7503 s de pared (2 h 5 min), 29 954 s de CPU (8,3 h); el archivo más lento, 39 s |
| ARM `.text` | **92,25 MiB** (×1,46 sobre 63,3 MiB de x86), lo mismo que se extrapoló de la muestra |
| RAM | ~4,8 GB libres durante toda la compilación (de 5,8 GB de WSL) |

Todavía no enlaza: falta `dispatch()` (1.5), las 289 externas (`rt_XXXX`, capa nativa) y los funclets.

**Dónde se va el tiempo** (prueba con `k02000.c`, 206 KB de C):
- `-O2` 5,24 s / 13 380 B · `-O1` **2,34 s / 12 556 B** · `-Os` 4,30 s / 12 344 B. Antes de cambiar a `-O1` hay que medir la velocidad en la Vita.
- Recortar `protos.h` (1,4 MB, incluido en cada archivo) a lo que usa cada archivo: solo −10 % (4,69 s).
- **Los flags:** `pf` se calcula 579 veces y `of` otras tantas, y casi nunca se leen. gcc los borra, pero el C se hincha y la compilación se alarga. Calcular cada flag solo si una instrucción posterior lo lee (1.9) es la optimización que más rinde.

## Flags solo donde se leen (1.9) 🖥️ (03-12-2026)
`x86c.py`: el análisis de vida trata los 5 flags por separado (antes era una sola unidad `fl`). Qué flags lee o escribe cada instrucción sale de su propio C: todo lo que los lee (`jcc`, `setcc`, `cmovcc`, `adc`/`sbb`, `lahf`…) los nombra en el texto. Una escritura dentro de un `if (` (desplazamientos con contador 0) no cuenta como escritura que mata el valor anterior. `prune_flags` borra las asignaciones a flags que nadie lee. Al cruzar de un trozo a otro de una función gigante solo se guardan los flags vivos. `X86C_FLAGS=0` vuelve al comportamiento de antes.

**Corrección:** las 11 funciones del runtime del banco (`work/vita_rtn/zdis_rt.txt`) regeneradas y compiladas en el PC con `tools/test_rtn/vita/main.c`: **1640 iguales al x86, 0 distintos** (58 fuera del banco, igual que antes). Entre la salida vieja y la nueva solo cambian datos sin valor: NaN idénticos bit a bit (en Python NaN ≠ NaN), `edx` en funciones que solo devuelven `eax` (es la dirección real de la arena) y `pop` en casos que salen del banco. Asignaciones a `pf`: de 303 a 13.

**Medida** (la misma muestra del 10 %, 4 procesos, `-O2`):

| | Antes | Después | Cambio |
|---|---|---|---|
| C de la muestra | 119,1 MB | 95,1 MB | −20 % |
| CPU de compilación | 3016 s | 2691 s | **−11 %** |
| Pared | 763 s | 681 s | −11 % |
| ARM `.text` | 8 826 643 B | 8 745 759 B | **−0,9 %** |
| C de todo el juego | 1273 MB | 1016 MB | −20 % (traducción: 175 → 133 s) |

gcc ya quitaba casi todos los flags muertos dentro de cada trozo, así que el ARM apenas cambia. Se gana en tamaño del C y en tiempo de compilación, y en las fronteras entre trozos (se guardan menos flags en la estructura), que aún no se ha medido en la Vita. Para compilar más rápido, lo que más rinde es `-O1` (−55 % en un trozo), si su velocidad en la Vita es aceptable.

## `dispatch()` y primer enlace del juego entero (1.5) 🖥️ (03-12-2026)
**Llamadas indirectas en lo traducido** (GML + runtime): 135 747. Por vtable (`call [reg+N]`) 77 191, por registro 57 232, por punteros en memoria fija 893 (`.data` y la IAT) y 431 más por otras formas. En todo el exe hay 254 000 `call ds:N` a una sola ranura (`0x5B019A4`), pero están casi todas en los funclets de excepción (16 en lo traducido). Las 247 importaciones (16 DLL) están en la IAT, `0x57BD000`–`0x57BD41C`.

[tools/dispatch.py](../tools/dispatch.py) genera `dispatch.c` (deriva del juego: va en `~/rv/link`):
- **Funciones:** claves ordenadas de las 27 885 funciones GML + runtime y un índice por página de 4 KB del `.text` (21 436 páginas). Cada búsqueda solo recorre las funciones de su página (como mucho 217, normalmente unas pocas). Una dirección desconocida para con `TRAP(dirección)` (`dispatch_miss`, débil).
- **Importaciones:** `imp_init()` escribe en cada ranura de la IAT una dirección ficticia (`0xFFF00000 + 16·i`), y `dispatch()` la convierte en `imp_<DLL>_<función>`. Son stubs débiles con `TRAP` (`imp_name()` da el nombre) que la capa nativa (3.x) irá sustituyendo. Convenio: stdcall; la función deja `g_esp = esp + 4 + 4·nargs`.
- **Externas `rt_XXXX`:** las 8 delegaciones de `rt_native.c` llaman a su `f_`. Las 289 restantes (funclets, colas a mitad de otra función de la CRT) son trampas débiles.
- Tamaño: 2,1 MB de C, **286 KB de ARM**, 3,7 s de compilación.

**Enlace** ([tools/linktest.c](../tools/linktest.c): las globales mínimas, `TRAP` y una prueba de `dispatch()`), los 4479 `.o` de 1.8 + `dispatch.o` + `rt_native.o`, `-Wl,-q`:

| | Resultado |
|---|---|
| Símbolos sin resolver | **0** (la primera vez faltaban las 7 delegaciones de `rt_native.c`) |
| Tiempo y RAM | 20 s, 314 MB |
| `.text` | 97 151 664 B = **92,65 MiB** (92,25 del juego + tabla, runtime nativo y veneers) |
| Veneers | 4444: el enlazador resuelve solo las llamadas que pasan del alcance de `BL` en Thumb (±16 MB) |
| `vita-elf-create` | sin errores, 1,8 s; `eboot.bin` 133 MiB en disco (lleva las reubicaciones), VPK 55 MB |

✅ **Cargado en la Vita .42 (03-12):** VPK privada `RIVLNK001` (`~/rv/link/rivals_link.vpk`, 133 MiB instalada). El cargador acepta el módulo: código en `0x81049000`–`0x86CA993C` (**94 594 KiB**), `dispatch()` devuelve la función traducida de `0x401000`, la trampa para `0x401001` y los stubs de las importaciones (`WININET!InternetReadFile`…), y el programa termina limpio.
**Memoria con el código cargado:** heap de newlib (malloc de 1 MiB hasta que falla, escribiendo en cada bloque) **127 MiB**; aparte, bloques de usuario del sistema **31 MiB**; cdram 112 MiB y phycont 26 MiB libres. Total de la app ≈ 92 + 127 + 31 ≈ **250 MiB**: el modo de memoria ampliada de DMR (381 MiB) **no se activa** con esta VPK. Hay que averiguar cómo lo activaron los otros proyectos (Valdis llegó a ~335 MB) antes de 3.9. Primer intento: `malloc` sin usar el resultado daba "1024 MiB" porque gcc quitaba las llamadas.
