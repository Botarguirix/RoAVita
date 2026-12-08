# Rivals of Aether PSVITA — Roadmap

Actualizado: 2026-12-04 (el juego entero enlaza y la Vita .42 lo carga; runtime nativo fases 1–4; en el arnés de PC (H2) el juego traducido arranca, carga `data.win`, ejecuta GML y llega a la primera sala; repositorio en GitHub)

Leyenda: ✅ verificado EN LA VITA · 🖥️ solo probado en PC · ⬜ pendiente · 🔶 en curso o a medias · ⚠️ estimación sin confirmar

Documentos: [VIABILIDAD.md](VIABILIDAD.md) (cifras del juego y riesgos) · [TRADUCTOR.md](TRADUCTOR.md) (diseño y medidas del traductor) · [RUNTIME_NATIVO.md](RUNTIME_NATIVO.md) (ABI de YYC y funciones del runtime) · [RECURSOS.md](RECURSOS.md) (inventario de data.win).

## Alcanzables (lo que vas a poder ver, en orden)

| # | Alcanzable | Cómo se demuestra | Estado |
|---|---|---|---|
| H1 | Todo el `.exe` traducido y compilado para ARM | Tamaño del código y tiempo de compilación medidos | ✅ (todo traducido, compilado y enlazado: 92,65 MiB de código, 0 símbolos sin resolver; **la Vita .42 carga el módulo** y `dispatch()` responde, 03-12) |
| H2 | **Rivals traducido corriendo en el PC** | El juego arranca desde el C traducido y da las mismas huellas de estado que el original | 🔶 (04-12: **el C traducido dibuja la pantalla de título y el combate de demostración de 4 jugadores** en PC, ~36 fps con depuración; con teclas programadas (`H2_KEYS`) recorre menús, elige a Zetterburn, entra en la Sala de Práctica y el personaje corre, salta y ataca sin caerse. Falta: combate contra otro personaje y las huellas frente al original) |
| H3 | Pantalla de título en la Vita | Captura por el agente; RAM y VRAM en el log | ✅ (06-12, en la .42: **pantalla de título dibujada**, capturas a 140 y 160 s; 60 fps en los logos, **36 en el título**, con los relojes sin leer. Segunda prueba: 320 s sin cerrarse y **combate de demostración de 4 personajes en pantalla**, a 12–14 fps, con personajes en blanco o sin dibujar: la memoria se agota (GameMaker cuenta 242 MB; varias páginas de textura no caben) y faltan los shaders de color) |
| H4 | Menús y selección de personaje en la Vita | Capturas; texturas correctas; música | 🔶 (06-12, en la .42 y con los botones de la Vita: menú local y selección de personaje, Hodan elegido. **8 fps** con ~127 dibujos por fotograma; después: retratos y fondo a color, 14–24 fps; sin música) |
| H5 | **Combate 1 contra 1 a 60 fps** (Zetterburn contra Orcane) | ms de lógica y de dibujo por paso, carga por núcleo, GIF | ⬜ |
| H6 | Combates de 4 jugadores, todos los escenarios | Medición por escenario; sin bajar de 60 | ⬜ |
| H7 | Juego offline completo (versus, historia, Abyss, tutoriales, entrenamiento) | Lista de comprobación de la sección 7 | ⬜ |
| H8 | Entrega | Modelo de publicación decidido (ver 8.2) | ⬜ |

**Decisión del 30-11:** el usuario eligió la ruta del **runtime nativo** (sección 9): las funciones del runtime de GameMaker más llamadas se reescriben en C optimizado para la Vita en vez de traducirse. Primer objetivo: 1 contra 1 a 60 fps.

**Puerta de decisión tras H2 y H5:** si la lógica de un combate 1 contra 1 no baja de ~12 ms por paso en la Vita a 500 MHz, se replantea antes de seguir (ver «Riesgos»).

## Qué falta (resumen, 04-12)

### A. En curso (Claude), en este orden

| Punto | Qué falta |
|---|---|
| 1.6 Coma flotante | 🔶 Limpiar FZ por hilo en el port (`xmm0` de `__dtol3`/`__ltod3` ya hecho en H2; NaN ya probado: solo cambia el signo del NaN generado) |
| 1.7 Excepciones | ⬜ Comprobar que no se lanzan en partida normal |
| 9.3 Runtime nativo | 🔶 Fases 3 (arrays) y 4 (operadores, `YYCreateString`) hechas 🖥️. Siguen: variables integradas (necesitan 9.2: `CInstance`), concatenación de strings, `CallLegacyFunction` |
| 9.2 ABI | 🔶 `CInstance`, `with`, tabla de funciones integradas |
| 2.1–2.2 Arnés en PC (H2) | 🔶 04-12: el juego traducido **inicializa Steam, crea su ventana y el dispositivo Direct3D 11, carga `data.win` y ejecuta GML** (evento Create del primer objeto). Después, ya resuelto: `xmm0` a `__dtol3`, `fnstenv`/`fldenv` y los `double` que devuelven las funciones nativas en el st(0) real (extensión de Steam). **Llega a desempaquetar todas las texturas** y a la primera sala. Paraba en un error de GML del objeto `NetworkManager`: `string(300)` daba basura porque `__aulldvrm` (división de 64 bits de la CRT) devuelve el resto en `ebx:ecx` y el traductor lo perdía. Arreglado (las 199 funciones cuyo `ecx` lee quien llama devuelven también `ebx/ecx/esi/edi`); **comprobación en marcha**. Después: pantalla de título y huellas iguales al original |

### B. Lo puede comprobar Claude en la Vita (.42; agente: capturas, entradas, archivos)

| Punto | Qué ver |
|---|---|
| 0.4 Relojes | Leerlos (objetivo 500/222 MHz) |
| 0.6 `libshacccg.suprx` | Comprobar `ur0:data/` |
| 1.2 Saltos entre trozos | Medir su coste en funciones gigantes |
| 2.4 Proporción Vita/PC | Con código del runtime de GameMaker (persigue punteros) |
| H3 en adelante | Capturas, GIF y mediciones de cada alcanzable |

### C. Necesita al usuario (a mano)

| Punto | Qué hacer |
|---|---|
| 0.5 Overclock | **Subir los relojes a 500 MHz CPU / 222 MHz GPU con PSVshell.** Lo tienes que hacer tú; da más calor y puede acortar la vida del hardware |
| 5.x Controles | Más adelante: comodidad del mapeo en la Vita (botones, L/R, panel trasero) |

### D. Decisiones abiertas

| Punto | Estado |
|---|---|
| 6.4 Filtro «Togsvik» | Sin identificar: no aparece en ninguna búsqueda. No se implementa hasta saber qué es |
| 8.2 Publicación | El C traducido deriva del juego: no puede ir en un VPK público. Propuesta: publicar solo las herramientas y que cada usuario genere su build con su propio `.exe` |
| 7.6 Alcance | Steam, Workshop online y el matchmaking online de Steam quedan fuera. **Decisión del usuario (04-12): sí debe poder jugarse en red entre Vitas (ad hoc, LAN e Internet)**: sección 10, después de terminar el resto. Los personajes del Workshop ya descargados podrían ir más adelante (8.3) |

### E. Ideas para después

| Punto | Estado |
|---|---|
| 8.3 Personajes y escenarios del Workshop (archivos locales) | ⬜ |
| 8.4 Menú de trucos a partir de las herramientas de prueba | ⬜ |

---

## 0. Verificado en la consola

| Qué | Dato |
|---|---|
| 0.1b Conexión del agente con la .41 (PCH-1010, firmware 3.65; PC de casa, compartida) | ✅ `~/wsl-agent-rivals.sh`, banco `RIVRTN001` instalado y ejecutado (01-12) |
| 0.1 Conexión del agente con la .42 (PCH-1101, firmware 3.65) | ✅ emparejada (`~/wsl-agent-momodora.sh`), nadie usando la consola |
| 0.2 Plugins | ✅ cargados: DMR, CapUnlocker, PSVshell, kubridge, vita-agent |
| 0.3 Espacio libre en `ux0:` | ✅ 8,4 GB |
| 0.4 Relojes | ⬜ sin leer |
| 0.5 Overclock a 500/222 | ⬜ lo hace el usuario |
| 0.6 `libshacccg.suprx` (necesaria para vitaGL) | ⬜ comprobar en `ur0:data/` |
| 0.7 Conexión del agente con la .42 en la PC de casa | ✅ emparejada el 03-12 (`~/wsl-agent-rivals42.sh`, config `~/vita-agent-config-rivals42`). PCH-1101, firmware real 3.65, 46 GB libres; plugins DMR, PSVshell, kubridge, CapUnlocker, NoNpDrm, reVita |
| 0.8 Repositorio | 🖥️ público en https://github.com/Botarguirix/RoAVita desde el 04-12 (solo herramientas y documentos) |

---

## 1. Traductor x86 → C (H1)

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 1.1 | Traducir las instrucciones del código YYC | 🖥️ | 483 124 instrucciones (Zetterburn completo, `state_update`, `hurtbox_collision`): **0 sin traducir** |
| 1.2 | Trocear funciones gigantes | 🖥️ | Causa: las tablas de `switch` contiguas se leían juntas (2700 casos en vez de 14). Arreglado con el `cmp reg, N` previo, más cortes por coste cada ~4000 instrucciones. `state_update`: 598 KiB → 725 KB de ARM (×1,21), ~1 min con 8 procesos. Lote de prueba (1,86 MiB): ×1,20, 398 s. Ver TRADUCTOR.md |
| 1.3 | Desensamblar el `.exe` entero (81 MiB de código) | 🖥️ | 22,3 M instrucciones en 16 s (WSL). Traducidos GML y runtime: 28 136 funciones (04-12, con las alcanzables solo por salto), 16,56 M instrucciones, **0,006 % sin traducir** (todo en la CRT/bibliotecas), 0 errores, 1,2 GB de C. Ver TRADUCTOR.md |
| 1.4 | Delimitar también las funciones del runtime (no tienen nombre `gml_`) | 🖥️ | `tools/funcs.py`: 6779 GML (60,6 MiB), 21 106 runtime y bibliotecas (2,7 MiB), 474 914 funclets de excepción (20,4 MiB). Las tablas de `switch` están en `.rdata`. Quedan 287 saltos a mitad de otra función (CRT) |
| 1.5 | Tabla de `dispatch()` para llamadas indirectas y vtables | ✅ | `tools/dispatch.py` (03-12): 27 885 funciones con índice por página, 247 importaciones con stubs débiles, externas. El juego entero enlaza (92,65 MiB, 4444 veneers) y **la Vita .42 lo carga** (94 594 KiB de código); con él cargado quedan ~127 MiB de heap y 31 MiB de bloques (≈250 MiB en total: DMR no está activo). Ver TRADUCTOR.md |
| 1.6 | Coma flotante igual que en x86 | 🔶 | En la .41 y la .42 ✅: el FPSCR arranca en `0x03000000` (FZ=1, DN=1). Limpiando FZ, traducido y nativo coinciden con el x86 en 2832 de 2834 casos. **Hacer en el port: limpiar FZ al arrancar cada hilo de lógica.** ⚠️ Diferencia conocida: el NaN que genera una operación inválida (`inf × 0`) es negativo en x86 y positivo en ARM (RUNTIME_NATIVO §9). `__dtol3`/`__ltod3` con `xmm0`: hecho 🖥️ (04-12, en H2) |
| 1.7 | Excepciones C++ y SEH (`fs:0`) | ⬜ | 474 914 funclets de desenrollado (20,4 MiB, la cuarta parte del código): no se traducen mientras el juego no lance excepciones en partida normal. Hay que comprobarlo |
| 1.8 | Compilar todo para ARM: tamaño y tiempo | 🖥️ | **Completa (03-12): 4479 archivos, 0 fallos, 92,25 MiB de ARM** (×1,46), 2 h 5 min de pared con 4 procesos (8,3 h de CPU). `tools/build_all.sh`. Ver TRADUCTOR.md |
| 1.9 | Optimizaciones del traductor | 🔶 | 🖥️ **Flags solo donde se leen** (03-12): C −20 %, compilación −11 %, ARM −0,9 %; banco del runtime igual al x86 (1640/1640). Faltan: eliminar las escrituras del número de línea (`[esi+0x280]`), registros en locales entre trozos. **`-O1`** (03-12, medido en la .42): compila en la mitad, da un 6 % menos de código y no es más lento (traducida −1,7 %, nativa −12 % frente a `-O2`): pasa a ser la opción por defecto |

## 2. Arnés en PC (H2) — «arnés de PC primero, consola después»

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 2.1 | Compilar el C traducido como programa Windows de 32 bits enlazado con las DLL reales | 🔶 | 03-12: `tools/h2/` (MSYS2 i686, `gen.sh` + `build.sh` incrementales; 22 min en limpio, 2–4 min por arreglo). Imagen reubicada con su `.reloc` (`tools/imgload.c`, también para la Vita), puentes a las 247 importaciones reales, saltos de entrada para las retrollamadas, estado por hilo, rastro de depuración. **Arranca y pasa la inicialización de la CRT** (cookie, CPU, heap, FLS, línea de comandos, página de códigos: ~130 llamadas a Windows). 04-12: pasa Steam, ventana, Direct3D 11, `data.win`, GML y texturas (ver A). Diagnóstico en `h2_log.txt`: rastro, últimas importaciones, consola de GameMaker (`WriteFile`), errores `YYError` y últimas funciones integradas llamadas con sus argumentos. Arreglos del traductor por el camino: punto de entrada, funciones solo alcanzables por salto (+228, externas 290 → ~100), `ebp` de las auxiliares de prólogo y de los bloques `__finally`, continuaciones con todos los registros, `cpuid`, `xchg`, `lock`, `bt` con memoria; cookie /GS (funciones que devuelven el `eax` de quien llama), tablas de `switch` dentro de `.text` y desincronías del desensamblado, colas compartidas y caídas a la función siguiente, pila x87 completa de 8 registros, `xmm0` de entrada y salida (`__dtol3`/`__ltod3`), `st(0)` real devuelto por las DLL, sondas de pila, resto de `__aulldvrm` en `ebx:ecx` |
| 2.2 | Huellas de estado (posiciones, daño, estado de cada jugador por paso) original frente a traducido | ⬜ | Como en Valdis: idénticas tras cada cambio |
| 2.3 | Coste del original en PC por paso de combate | 🖥️ | Demo de 4 jugadores: hilo principal 2,0–3,4 ms/frame (media ~2,5) en un i7-4770 |
| 2.4 | Proporción Vita/PC con el mismo código traducido | 🔶 | Funciones matemáticas: ~14–20× a 500 MHz ⚠️. Falta medirlo con código del runtime de GameMaker (que persigue punteros) |

## 3. Capa nativa Vita: las 247 importaciones (H3)

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 3.0 | **Lanzador en la Vita** (`tools/vita_run`): carga la imagen del `.exe` desde `ux0:data/rivals/` leyendo cada sección a su sitio, rellena la IAT, limpia FZ y salta al punto de entrada traducido. Registro en `ux0:data/rivals/run.txt`: la primera importación de Windows que falta para el juego y dice cuál escribir | 🔶 | **05-12, en la .42: el juego traducido ENTRA EN SU BUCLE PRINCIPAL en la Vita** ("Entering main loop" a los 166 s, sin imagen ni sonido) y llega a la lógica del título (600 `Present`). Para llegar: heap ampliable sobre el hueco de `.text` + RAM + phycont + CDRAM con caché (`pool.c`), tabla regional es-ES completa (la CRT repetía `setlocale`), y **sacrificio temporal del audio**: `audiogroup2-4.dat` no se cargan (128 MB). La pila de GML de GameMaker (`SYYStackTrace`, cabeza `0x604a560`) se vuelca en el registro. Siguiente: etapa 2 (D3D11 → vitaGL) recuperando la CDRAM para texturas. Antes: **05-12, en la .42: el juego traducido corre 89 s en la Vita** sin imagen: carga `data.win` (96 MB en un bloque del sistema), lee `options.ini`, pasa Steam (desactivado: `0x56ac1a0` nativa), crea la ventana y el Direct3D 11 nulo (`gen_com.py` + `com.c`), desempaqueta las 92 páginas de texturas, ejecuta el GML de `GAME_START` y crea los perfiles de jugador, igual que H2. **Para por memoria**: GameMaker cuenta 197 MB usados (103 antes de desempaquetar texturas) y se agotan el heap del hueco de `.text` (84 MiB, `pool.c`), newlib y los bloques del sistema. Siguiente: memoria (DMR, texturas a VRAM en la etapa 2, carga de texturas bajo demanda). Antes: **04-12, en la .42: el juego traducido arranca en la Vita** (RIVRUN001: código 101 MiB, imagen sin `.text`, 1 074 517 reubicaciones) y la CRT pasa **38 funciones de Windows** ya escritas (`imports_kernel32*.c`, `imports_locale.c`: tiempo, TLS, heap, consola, línea de órdenes, páginas de códigos, región). Ahora pide `ole32!CoCreateFreeThreadedMarshaler`. Antes: escrito y compila; `tools/build_all.sh` ya traduce con los análisis de H2 y recompila solo lo que cambia; `tools/vita_run/build.sh` enlaza y hace la VPK `RIVRUN001`. Memoria: el `.text` de la imagen (84 MiB) **ya no se carga**: en H2, con `.text` solo ejecutable, una sesión completa (título, menús, Práctica con combate, 5400 fotogramas) no hizo ninguna lectura (`H2_TEXT_NOREAD=1`). Su hueco queda reservado y será el heap del juego (`vr_pool_lo/hi`). La imagen fija ocupa así ~14 MiB |
| 3.1 | KERNEL32 (123): archivos, memoria, hilos, tiempo, cadenas | ⬜ | `sceIo` en bloques grandes (newlib `fread` iba a 3 MB/s) |
| 3.2 | USER32 / GDI / COMCTL / SHELL / ADVAPI (~75): ventana y sistema | ⬜ | Casi todo stubs |
| 3.3 | D3D11 + DXGI (COM por vtable) → vitaGL | 🔶 | **06-12 (tarde), en la .42: se ven la carga y el título** con el shader básico (`gfx.c`); las 98 páginas de textura van convertidas a 8 bits (`texconv.py`, se leen al usarse: 1,4 s cada una, muy lento), fuente japonesa recortada de 16,2 a 2 MiB (`fontcut.py`, 2137 caracteres idénticos), volcados con `dump.py`. Faltan los 14 shaders del juego. Antes: **06-12, en la .42: vitaGL arranca dentro del juego y la pantalla responde** (azul de prueba, captura por el agente) y el juego sigue llegando a su bucle principal. Aún no dibuja nada del juego: faltan texturas, shaders, `Draw` y reconocer la vista del backbuffer (sale sin recurso). Lo que use el runtime: buffers, texturas, shaders, estados, `Present` |
| 3.4 | Shaders: los 14 en GLSL ES → vitaGL con caché | 🔶 | **06-12, en la .42: luchadores, retratos y marcador a color.** Los shaders del juego usan las matrices traspuestas (por eso no se veía nada suyo). `shdrconv.py` saca el GLSL de `data.win` a `ux0:data/rivals/shdr/` y `gfx.c` lo compila al usarlo; el cambio de color tiene versión propia ligera (`special == 0`). Los otros 13, sin usarse aún en la consola. Precisión `lowp`/`mediump`/`highp` elegida y justificada por shader |
| 3.5 | Entrada: XInput (cargada con `LoadLibrary`) → `sceCtrl` | 🔶 | 06-12, en la .42: Start, ✕ y abajo responden en título y menús (pulsados por el agente). Faltan sticks, L/R y el resto por probar. L = LB, R = RT |
| 3.6 | Audio: reproductor propio (`tools/vita_run/audio.c`) en lugar de las `audio_*` de GameMaker | 🔶 | **08-12, en la .42: mezcla y emite sin cortes; falta que alguien lo oiga.** Mediciones en TRASPASO. < 1 ms por frame; mezcla en un hilo propio |
| 3.7 | Vídeo de introducción `rivals_intro_h264.mp4` | ⬜ | H.264 + AAC por hardware (`sceAvPlayer`) |
| 3.8 | Steam, red (WS2_32, WININET), `GMSched`, `execute_shell`, etc. | ⬜ | Stubs que responden «sin conexión» |
| 3.9 | Memoria: DMR 381 MiB, sonda al arrancar, informe en cada build | ⬜ |
| 3.10 | Recortes posibles si no llega (04-12, por orden de coste) | ⬜ | **1c) hecho (06-12): `data.win` recortado de 94,5 a 50,6 MiB** (`datacut.py`: páginas lisas numeradas y sonidos mínimos; en la .42, sin fallos de memoria hasta la selección de personaje). Páginas de 4 MB: de 1,4 a 0,4 s con `sceIo`. 1) hecho: no cargar `.text` de la imagen (−84 MiB efectivos). **1b) hecho (06-12): sin la copia de ataques del modo desarrollador** (18 scripts `read_*_values`, −94 MB; en H2 12 fotogramas de Práctica con Zetterburn idénticos bit a bit con y sin ella; falta probar más personajes). 1c) posibles: texturas y sonidos al final de `data.win` (TXTR 34 + AUDO 10 MiB) fuera de la RAM al precomprimirlos; fuente japonesa (17 MB). 2) DMR (+~85–130 MiB si se activa como en Valdis). 3) compilar con `-Os` las funciones frías (medir: −10–20 % de 92 MiB). 4) texturas: DXT1/DXT5 y cargar solo personajes + escenario + HUD del combate (4.1/4.2); bajar a la mitad los fondos grandes si hace falta. 5) audio: música en streaming y efectos en OGG/ADPCM con tope. 6) quitar código de online/Workshop/Steam que nunca se llama en la Vita (pequeño). 7) a 1 contra 1 si 4 jugadores no cabe | 03-12: con los 92 MiB de código cargados quedan 127 MiB de heap de newlib + 31 MiB de bloques (≈250 MiB en total). **DMR no se activa** en nuestra VPK: averiguar cómo (Valdis llegó a ~335 MB) |

## 4. Datos (H4)

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 4.1 | Texturas comprimidas (1099 MiB en RGBA) | 🔶 | Inventario hecho ([RECURSOS.md](RECURSOS.md)): 98 páginas compartidas entre personajes (solo 32 de un único prefijo); un personaje arrastra 150–200 MiB en RGBA. Reempaquetar por grupo de carga + DXT5/DXT1. Falta medir el área recortada |
| 4.2 | Carga por combate: personajes + escenario + HUD | ⬜ | VRAM < 112 MiB; subidas a GPU repartidas entre frames (7–18 ms por 4 MB) |
| 4.3 | `audiogroup*.dat` (~128 MB) y 149 OGG | 🔶 | `tools/sndpack.py` → `sonido.pak`, 80,4 MB (efectos en ADPCM, música OGG). Música en streaming; efectos en memoria con tope |
| 4.4 | Lectura de los datos desde `ux0:` sin bloquear | ⬜ | Hilo cargador en el núcleo 2 |

## 5. Rendimiento (H5, H6)

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 5.1 | 60 fps bloqueados con vcount | ⬜ | El juego avanza 60 pasos fijos por segundo; no se admiten 30 en un juego de lucha |
| 5.2 | Medición por paso: lógica, dibujo, audio | 🔶 | **08-12, en la .42 a 444 MHz: sin ganancia medible con los `with` nativos [CPU-bound].** Combate de 4, mediana por paso de partida 12,8 ms antes (22 tramos) y 12,9 después (27); medias 12,8 y 13,5. Combates distintos: la diferencia queda dentro de la variación (9–23 ms). 11 min sin cierres. Manda la lógica de los 4 luchadores, 8–9 ms por paso. Relojes cada 10 s ✅: la GPU arrancó a 111 MHz en las dos pruebas y pasó a 222. Detalle: `with` en nativo (de una instancia, varias, `self` y `other`), sin pedir memoria, y `__with_sync` sin el `with` ni el ordenado del motor. 0 diferencias con la original en 4 millones de `with` y 620 000 `__with_sync` (7 min de combate de 4, sin cierres). En el PC esos bucles eran ~23 % del paso de partida. La demo medida no tenía hierba. Antes: **07-12 (20:40), en la .42 a 444 MHz: en combate el juego recupera el tiempo solo (hasta 4 pasos de partida por paso del motor). Combate de 4 a 50–60 pasos de partida por segundo (los «pasos» de las medidas anteriores eran del motor) y 13–31 imágenes dibujando siempre [CPU-bound]: 9–16 ms por paso de partida; lo que sube es la hierba de Sylvanos (hasta 4,0) y las burbujas de vapor (4,5). Ver [TRASPASO.md](TRASPASO.md).** Antes: **07-12 (14:40), en la .42, traductor más ligero (`abi.py`, `yyref`, sin escrituras muertas; `.text` 62,9 MiB): Práctica a 60 pasos por segundo sostenidos con 1 dibujo de cada 2 (lógica −14 %); combate de 4 a 45–48 pasos en buena parte y 34 en el peor tramo [CPU-bound].** En el PC, Práctica idéntica y un combate de 4 sin avisos. Traspaso a otra PC: [TRASPASO.md](TRASPASO.md). Antes: **07-12 (09:45), en la .42 a 444 MHz: demostración de 4 con todos los efectos, 27,5–37,6 ms dibujando siempre (27–36 fps) y 34–44 pasos por segundo con 1 dibujo de cada 2 (combates distintos). Práctica sin rival, 46–54 fps. En combate ya solo manda la lógica [CPU-bound]: 16–24 ms por paso; el hilo de dibujo baja a unos 5.** (1) [VMEM-bound] Las páginas de textura se soltaban y releían sin parar (153 veces en un combate, ~95 ms cada una) porque la CDRAM se fragmentaba: zona fija de 48 MB y paquete LZ4 (`texpack.py`, `paginas.rvz`; una de 4 MB, 360 → 45–130 ms). (2) [CPU-bound] `place_meeting`/`instance_place`/`collision_line` sin el árbol R del motor: con la hierba de Sylvanos una búsqueda costaba 1,4 ms; ahora todas las de `place_meeting`/`instance_place`, 0,3 ms por fotograma (0 diferencias en 60 000 búsquedas, 4000 líneas y 168 000 cajas en el PC). (3) [GPU-bound] El cambio de color de los luchadores se hace con una paleta calculada en la CPU y no por píxel (la espera a la GPU llegaba a 70 ms en un combate por equipos). (4) Cierre al empezar partida: vitaGL liberaba superficies donde la GPU aún dibujaba (`vitagl.sh`). Queda: la GPU en el menú principal (18 fps), `banco.txt` aún no repite el combate, y la lógica, muy repartida: mejorar el traductor (pila en variables de C). Antes: **07-12 (04:40), en la .42: demostración de 4 personajes con todos los efectos, 36–46 ms por fotograma (20–28 fps) en un escenario donde también espera a la GPU; lógica 16–19 ms, sin los picos de 45 del combate anterior.** Nativos: `__with_sync`, `instance_loop`, arrays, listas y choque entre sprites (comparados con la original en el PC: 0 diferencias en 60 000 listas y 94 000 choques). **Fallo corregido (e735d57): desde 5aee88e los choques ignoraban las siluetas y usaban el rectángulo.** Shaders compilados en `ux0:data/rivals/shaders`. El TLB no limita (medido); los contadores de la CPU no están en una consola normal. `banco.txt` (semilla fija) no repite el combate: falta otra forma de comparar. Antes: **07-12 (00:18), en la .42 a 444 MHz: demostración de 4 personajes a 30 ms (32 fps) con efectos reducidos y dibujando siempre (lógica 21 + dibujo 4,5 + motor 2,8); con 1 dibujo de cada 2, unos 38 pasos y 19 dibujos por segundo; con 1 de cada 3, unos 41 y 14. Son escenarios distintos. Práctica sin rival, 18 ms (55 fps). Tres combates seguidos sin cierres. El límite es la lógica: ni sin dibujar llega a 60.** Opciones del port con SELECT + START (`port_opts.c`). Antes: **06-12 (21:35), en la .42: Práctica sin rival 24 ms (42 fps; 29 ms con la hierba de Sylvanos), menú local 71 → 52 ms, selección 68 → 61, escenarios 51 → 39.** `rt_text.c` reutiliza los vertices de cada texto (los bordes lo repiten 9–26 veces) y salta los de alfa 0; se engancha en la tabla de `dispatch()` sin recompilar el juego. [CPU-bound]: 21 ms de lógica en Práctica. `tools/h2/prof.py` da ya el reparto por función integrada. Siguiente: `__with_sync`/`instance_loop`, `instance_place`, fondos en mosaico. Antes: **06-12 (20:45), en la .42: Práctica sin rival 33 ms (30 fps); demostración de 4 a 35–46 ms (22–28 fps), sin recargar texturas ni fallos de memoria. Ya solo manda la lógica [CPU-bound]: 30–36 ms.** La GPU no la frenaba el fondo, sino un texto con borde ya invisible (1066 letras con alfa 0, 8,9 Mpx): `drop_invisible` en `gfx.c`. Ese texto aún cuesta 6,5 ms de CPU. Experimentos de GPU: `EXP=1 build.sh`. Antes: **06-12 (20:10), primera partida empezada por menú en la .42: Práctica con Sylvanos, sin rival, 52 ms (19–20 fps).** Lógica 29–38 ms [CPU-bound para 60] y, aparte, la GPU tarda ~50 ms por fotograma [GPU-bound para pasar de 20]: con 1 escena por superficie la espera salía en `Clear`; con 4, sale en el cambio de pantalla. Sospechoso: el fondo a pantalla completa con shader (`shd_tut_bg_new`/`shd_css_bg_new`). Memoria: vitaGL propia sin profundidad, 14 MB de RAM para la GPU, sin páginas recargadas en Práctica. Antes: **06-12 (noche):** `pool.c` ya no recorre listas enteras (había llegado a 1,5 s por fotograma). Demo de 4 en el puerto: 63–109 ms [CPU-bound + VMEM-bound]: lógica ~54 y hasta 41 de dibujo, por recargar páginas de textura que no caben en la VRAM. Selección 80 ms. El recuerdo del tipo de mando sigue sin acertar nunca (7 ms). Antes: **06-12, en la .42 (`prof.c`, 333 → 444 MHz con arreglos), ms por fotograma: título 27,8 → 16,8 (60 fps); demostración de 4 ~100 → ~48 (21 fps); selección de personaje 117 → 83 (12 fps).** [CPU-bound]: en la selección, 75 de 83 ms son lógica de GML y runtime; dibujo 5. Hecho: candados y `__security_check_cookie` fuera, caché de `dispatch`, `Map` sin reservar. Siguiente: texto con borde (11 ms), tipo de mando (7; arreglado, sin medir), `__with_sync` e `instance_loop` (10). Cada línea con [CPU-bound]/[GPU-bound]/… y su causa |
| 5.3 | Cuatro núcleos | 🔶 | **07-12: el dibujo va en el núcleo 1 (`gfxq.c`); enviar los dibujos pasa de ~5 a ~0,5 ms en el hilo del juego.** Plan: 0: lógica · 1: dibujo/envío a GPU · 2: carga · 3: audio y vídeo (CapUnlocker). Informe de carga por núcleo |
| 5.4 | NEON | ⬜ | Conversión de texturas, mezcla de audio y vértices; medir antes y después |
| 5.5 | Combate 1 contra 1 a 60 fps | ⬜ | Puerta de decisión |
| 5.6 | Combate de 4 a 60 fps | ⬜ | |
| 5.7 | Tiempo para nuestros propios sistemas | ⬜ | Audio, cargas y vídeo usan el tiempo real transcurrido (delta time); la lógica del juego conserva su paso fijo original |

## 6. Gráficos

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 6.1 | 960×540 → 960×544 | ⬜ | Escala 1:1 y 2 líneas de borde |
| 6.2 | Cambio de paleta (`shColorReplaceBlendExt`, colores de personaje) | ⬜ | Es el shader más largo (15,7 KB) |
| 6.3 | Efectos (ondas de choque, puerta, fondos del CSS) | ⬜ | Evitar pases que vacíen las teselas |
| 6.4 | Filtro «Togsvik» | ⬜ | Ver D |

## 7. Juego completo y pruebas (H7)

| # | Tarea | Estado |
|---|---|---|
| 7.1 | Versus local con todos los personajes | ⬜ |
| 7.2 | Historia | ⬜ |
| 7.3 | Abyss y modos de un jugador | ⬜ |
| 7.4 | Tutoriales y entrenamiento | ⬜ |
| 7.5 | Guardado de opciones, perfiles y progreso | ⬜ |
| 7.6 | Física y estado iguales que en el original (huellas, ralentizaciones, interactivos) | ⬜ |
| 7.7 | Suspender y reanudar la Vita | ⬜ |
| 7.8 | Capturas PNG de frames fijos y GIF del movimiento en cada prueba | ⬜ |

## 8. Entrega

| # | Tarea | Estado |
|---|---|---|
| 8.1 | VPK privado para tu consola | ⬜ |
| 8.2 | Modelo público (herramientas + tu `.exe` → tu build) | ⬜ |
| 8.3 | Workshop local | ⬜ |
| 8.4 | Menú de trucos | ⬜ |

---

## 10. Partidas en red entre Vitas (decisión del 04-12; se hace al final)

Rivals ya trae su propio código de red (rollback) y manda los paquetes a través de Steam. Idea: dejar ese código tal cual y que nuestra `steam_api` de la Vita (3.8) lleve los paquetes por ad hoc (`sceNetAdhoc`) o UDP en vez de por Steam.

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 10.1 | **Proyecto de prueba pequeño, aparte del juego**: dos personajes simples (propios, no de Rivals), cada uno movido desde una Vita | ⬜ | Demostrar que el movimiento es fluido a 60 fps entre dos consolas: latencia, tirones, desincronías. Probar retardo fijo frente a rollback |
| 10.2 | Modo ad hoc (Vita con Vita, sin router) | ⬜ | `sceNetAdhoc`/`sceNetAdhocMatching`. Medir latencia y pérdida |
| 10.3 | LAN (misma red wifi) | ⬜ | UDP; descubrimiento por broadcast |
| 10.4 | Internet | ⬜ | UDP directo o con un servidor de encuentro; NAT. Lo más difícil |
| 10.5 | Conectar el código de red de Rivals a ese transporte | ⬜ | Funciones de red de `steam_api` (paquetes P2P, lobbies) hechas sobre 10.2–10.4. Requiere saber cuáles usa el juego |
| 10.6 | Partida en red completa entre dos Vitas, fluida | ⬜ | Huellas iguales en ambas consolas; GIF de las dos |

## 9. Runtime nativo (decisión del 30-11)

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 9.1 | Identificar las funciones del runtime más llamadas | 🖥️ | Las ~25 primeras identificadas por desensamblado: `0x401680` = `FREE_RValue` (802 000 llamadas en todo el exe), `0x5555f00` = escritura en array, `0x5557a60`/`0x55575c0` = `REAL_RValue`/`INT32_RValue`, `0x453880` = `operator+(YYRValue,int)`… Ver [RUNTIME_NATIVO.md](RUNTIME_NATIVO.md) |
| 9.2 | Documentar el ABI de YYC (RValue, instancias, variables, `with`) | 🔶 | RValue (16 B, kind en +0xC), RefString, arrays 2D (`i*32000+j`), variables integradas: hechos. Faltan `CInstance`, `with` y la tabla de funciones integradas |
| 9.3 | Reescribirlas en C y conectarlas por dirección (sustituyen a la traducción) | 🔶 | Fases 1–4 🖥️ (`tools/rt_native.c`, 19 funciones): `FREE_RValue`, copia, `REAL`/`INT32`/`BOOL_RValue`, `+=`/`operator+` con int, `YYCompareVal`, arrays, `+=`/`-=`/`*=` y `+ − *` con RValue, `YYCreateString` (03-12). Prueba diferencial: 5279 casos, 0 distintos. ARM: −1,7 % con los arrays, igual con los operadores. Siguen: variables integradas, concatenación, `CallLegacyFunction` |
| 9.4 | Medir la ganancia por función en la Vita | ✅ | .41 (01-12, 8 funciones) y **.42 (03-12, 19 funciones)** a 333 MHz: con `-O1`, nativas **×1,41 de media** (arrays ×2,0–3,5, conversiones ×1,6–2,2, `YYCreateString` ×2,0; operadores con RValue solo ×1,05–1,4). Ver RUNTIME_NATIVO.md §9 |

## Riesgos (con números)

| Recurso | Riesgo | Qué se hace |
|---|---|---|
| **CPU** [CPU-bound] | **Proyección: 1 contra 1 ~20–45 ms, 4 jugadores ~35–80 ms por frame frente a 16,7 ms** (ver VIABILIDAD, «CPU»). Una de cada diez instrucciones llama al runtime | Medir en 2.3/2.4 antes de la capa nativa; 1.9; si no llega: reducir a 1 contra 1, o reescribir a mano en C las funciones del runtime más llamadas |
| **RAM** [RAM-bound] | 92,25 MiB de código medidos (1.8) + heap del juego + audio | 1.9 y `-O1` pueden bajarlo; la sonda de 3.9 en cada build |
| **VRAM** [VMEM-bound] | 1099 MiB de texturas | 4.1 y 4.2 |
| Compilación | Funciones gigantes | 1.2 |
