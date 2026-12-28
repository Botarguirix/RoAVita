# Rivals of Aether PSVITA — Roadmap

Actualizado: 2026-12-22. **Siguiente: partidas en red entre dos consolas (10.3–10.6) y repetir el recorrido de modos en la Vita (sección 7).** Meta de 50–60 img/s cumplida en casi todas las pantallas (la selección del Abismo queda en 49–50). **Menús a 60 y controles revisados (20-12, ver TRASPASO).** El juego entero corre en la Vita (PCH-1101, ahora en la .61): título, menús, selección, Práctica y combates de 1 contra 1 y de 4, con sonido propio. Con los recortes de MODS (banco, 444 MHz): 1 contra 1 a mediana 60 / media 54 img/s; 4 luchadores a media 49,2 / mediana 53,5 img/s, lógica 9,8 ms por imagen y la partida a ~55 pasos/s (92 %). El banco de la Vita ya repite el combate exacto, así que cada A/B compara la misma partida. En combate todo es CPU: la GPU espera 0–1 ms. Detalle de cada medida: [TRASPASO.md](TRASPASO.md).

Leyenda: ✅ verificado EN LA VITA · 🖥️ solo probado en PC · ⬜ pendiente · 🔶 en curso o a medias · ⚠️ estimación sin confirmar

Documentos: [TRASPASO.md](TRASPASO.md) (estado al día, cifras y cómo seguir en otra PC) · [VIABILIDAD.md](VIABILIDAD.md) (cifras del juego y riesgos) · [TRADUCTOR.md](TRADUCTOR.md) (diseño y medidas del traductor) · [RUNTIME_NATIVO.md](RUNTIME_NATIVO.md) (ABI de YYC y funciones del runtime) · [RECURSOS.md](RECURSOS.md) (inventario de data.win). Lo común a todos los ports: `_VitaComun\conocimiento\00_INDICE.md`.

## Alcanzables (lo que vas a poder ver, en orden)

| # | Alcanzable | Cómo se demuestra | Estado |
|---|---|---|---|
| H1 | Todo el `.exe` traducido y compilado para ARM | Tamaño del código y tiempo de compilación medidos | ✅ 62,9 MiB de código ARM tras aligerar el traductor (07-12); la .42 lo carga y lo ejecuta |
| H2 | Rivals traducido corriendo en el PC | El juego arranca desde el C traducido y da las mismas huellas de estado que el original | 🖥️ Título, menús, Práctica y combates de 4 de la demostración. El banco (`H2_BANCO`, semilla fija) repite los mismos combates y sirve de comprobación tras cada cambio. Falta: huellas frente al juego original (2.2) |
| H3 | Pantalla de título en la Vita | Captura por el agente; RAM y VRAM en el log | ✅ 60 fps (07-12) |
| H4 | Menús y selección de personaje en la Vita | Capturas; texturas correctas; música | ✅ 20-12: menús y mapa de historia a 60 img/s. ✅ 21-12: selección de personaje 51–54 (con 2 jugadores, 51), escenario 59, Mandos y perfiles 56, Historia 58–60 (meta 50–60, TRASPASO § 21-12 noche). 22-12: Práctica 56–60, oleada del Abismo 60; 🔶 selección del Abismo 48–49 y tutorial 44. Música: reproductor propio en marcha (3.6), falta que el usuario la escuche. 21-12: selección de personaje a 43 (23,5 ms, CPU a 500) [CPU-bound] y menú MODS con L + R + SELECT visto; detalle en TRASPASO § 21-12 |
| H5 | Combate 1 contra 1 a 60 fps | ms de lógica y de dibujo por paso, carga por núcleo | 🔶 17-12, en la .61 a 444 MHz con recortes: **mediana 60, media 54 img/s**. Los tramos lentos son de lógica (combate del vapor) [CPU-bound]; la GPU ya no limita |
| H6 | Combates de 4 jugadores, todos los escenarios | Medición por escenario | 🔶 18-12, en la .61 a 444 MHz (banco de 4 con recortes, 9 combates, misma partida): **media 49,2 y mediana 53,5 img/s; partida a 55,2 pasos/s (92 %)**, lógica 9,8 ms por imagen [CPU-bound]. Meta del usuario: 30 estables a velocidad normal ✅ superada en imágenes; falta la velocidad normal (60 pasos/s) y después 60 img/s |
| H7 | Juego offline completo (versus, historia, Abyss, tutoriales, entrenamiento) | Lista de comprobación de la sección 7 | 🖥️ 22-12: jugados en el PC con el mismo código traducido (detalle en la sección 7); en la Vita se entra en todos. Falta repetirlo en consola y suspender/reanudar |
| H8 | Entrega | Modelo de publicación decidido (ver 8.2) | 🔶 22-12: conversor de PC (`CONVERTIR.bat`). En una carpeta limpia llega hasta el final en 2 h 58 min con 6 procesos; su ejecutable difiere en 64 bytes del nuestro (74,7 MB). ✅ Su VPK arranca y pelea por Wi-Fi en la .73 y la .76. ⚠️ Las v0.4.0 y v0.4.1 fallan al crear el VPK en un PC sin vitaGL instalado (no encontraban `vitaGL.h`; la primera prueba usó el VitaSDK de este PC). Arreglado el 22-12: con las herramientas que descarga él mismo llega hasta el final. Falta probarlo en otro PC, y en consola el VPK hecho así |
| H9 | Partida en red entre dos Vitas: ad hoc, LAN e internet | Huellas de estado iguales en las dos consolas (sección 10) | 🔶 22-12: **una Vita real (.73) contra Vita3K por Wi-Fi: combate con golpes y una vida perdida, 14 399 pasos con huellas iguales.** **✅ Y dos Vitas (.73 y .76) por Wi-Fi: combate entero, mismo resultado y huellas iguales.** Faltan ad hoc e internet |

**Decisión del 30-11:** ruta del **runtime nativo** (sección 9): las funciones del runtime de GameMaker más llamadas se reescriben en C para la Vita. **Regla del 08-12 (común a los ports):** para llegar a 60 se puede recortar efectos y atajar lógica, sin tocar controles, daño, choques ni ritmo; cada recorte, opcional en el menú MODS con «Original» disponible.

## Qué falta (resumen, 09-12)

### A. En curso (Claude), en este orden

| Punto | Qué falta |
|---|---|
| 5.8 Recortes de efectos | 🔶 HUD a medio ritmo ✅ (+1 img/s por tramo) y sin fondo lejano ✅ (se nota en el escenario sfront, −2,1 ms, y en el del vapor en 1 contra 1, de 42 a 51 img/s). IA a medio ritmo ✅ (16-12: lógica de 13,3 a 11,2 ms por imagen con 4). Efectos automáticos ✅ (se quitan solo con carga: media de 44,7 a 49,0 img/s). Luchadores y `depth_of_*` ⚠️ sin ganancia medible (17-12, deshecho). Escala de resolución ⚠️ sin ganancia (17-12, deshecho): en combate la GPU ya espera 0–1 ms, todo es CPU. Siguiente: lógica (ver 5.9) y sonido ligero |
| 5.9 Lógica más rápida, exacta | 🔶 17-12: Ghidra para leer scripts (`tools/ghidra`), `ds_map_find_next` nativo y textos constantes compartidos y reserva de arrays de 4 (🖥️ 0 diferencias en el PC; ✅ 18-12 en la .61, misma partida: lógica 11,0 → 10,3 ms, media 46,2 → 48,6 img/s; el banco de la Vita ya repite el combate). Después, `is_gameplay_room` guardado por sala y `gtxt` por argumentos (✅ 18-12: lógica 10,3 → 9,8 ms, media 47,1 → 49,2 img/s). `var_get` nativo para x, y y la 112 (⚠️ 18-12 en la .61: lógica 10,1 → 10,0 ms, dentro del ruido). Fase 2, rutas rápidas en línea (⚠️ 19-12: sin ganancia, 9,7 → 9,8 ms). Plan: F1 pila en variables de C, F2 atajos del modelo de GameMaker, F3 scripts calientes en C a mano, F4 500 MHz |
| 5.6 Combate de 4 a velocidad normal | 🔶 Faltan ~7 % de pasos de partida (55,6 de 60). El reparto ya es plano: ningún script pasa del 6 % ni ninguna función integrada del 5 % (TRASPASO, 09-12). Quedan pasos pequeños (2–5 % cada uno) y recortes |
| 5.5 1 contra 1 a 60 | 🔶 Mediana 60, media 54; lo que queda es lógica en algunos escenarios (vapor) |
| 2.2 Huellas frente al original | ⬜ Comparar posiciones y daño paso a paso con el juego de Steam |

### B. Lo puede comprobar Claude en la Vita (.42, compartida con 12 is Better Than 6: reservar y avisar)

| Punto | Qué ver |
|---|---|
| H6 por escenario | Una medida por escenario (ahora el banco cubre 9 combates, no todos los escenarios) |
| 7.x Modos | (en curso, 22-12) Recorrer versus, historia, Abyss, tutoriales y entrenamiento con el agente y capturas |
| 3.9 Memoria | RAM y VRAM libres en cada build: ahora ~10 MiB de RAM y 6,3 MiB de CDRAM libres como mínimo en combates de 4 (09-12) |
| 1.7 Excepciones | Comprobar que no se lanzan en partida normal |

### C. Necesita al usuario (a mano)

| Punto | Qué hacer |
|---|---|
| 3.6 Sonido | **Escuchar un combate y decir cómo suena** (música y efectos): Claude no lo puede oír |
| 3.5 / 5.x Controles | Jugar con el mando: sticks, L/R, comodidad del mapeo, y abrir el menú MODS con L + R + SELECT |
| 0.5 Relojes | El juego pide 444/222 solo. 500 MHz: con PSVshell, lo haces tú (más calor y desgaste) |
| Emparejamiento | Si la .42 rechaza el certificado de esta PC (`unknown ca`), revisarlo; Claude no toca la configuración |

### D. Decisiones abiertas

| Punto | Estado |
|---|---|
| 5.8 Qué recortes se aceptan | Cada uno se propone con su ganancia medida y su cambio visible; el usuario decide |
| 6.4 Filtro «Togsvik» | Sin identificar. No se implementa hasta saber qué es |
| 8.2 Publicación | El C traducido deriva del juego: no puede ir en un VPK público. Propuesta: publicar solo las herramientas y que cada usuario genere su build con su `.exe` (como el convertidor de Momodora, `_VitaComun` 16) |
| 7.6 Alcance | Steam, Workshop online y matchmaking de Steam quedan fuera. Juego en red entre Vitas (ad hoc, LAN, internet): en curso (sección 10) |

### E. Ideas para después

| Punto | Estado |
|---|---|
| 8.3 Personajes y escenarios del Workshop (archivos locales) | ⬜ |
| 8.4 Menú de trucos a partir de las herramientas de prueba | ⬜ |
| Fuentes en el menú MODS (obligatorio en ports nuevos, `_VitaComun` 14) | ✅ 22-12, en la .76: Original + las 15 del paquete + `.ttf` de `ux0:data/rivals/fuentes`; se cambian las letras de las 6 fuentes de data.win (los títulos grandes son dibujos y no cambian) |

---

## 0. Verificado en la consola

| Qué | Dato |
|---|---|
| 0.1b Conexión del agente con la .41 (PCH-1010, firmware 3.65; PC de casa, compartida) | ✅ `~/wsl-agent-rivals.sh`, banco `RIVRTN001` instalado y ejecutado (01-12) |
| 0.1 Conexión del agente con la .42 (PCH-1101, firmware 3.65) | ✅ emparejada (`~/wsl-agent-momodora.sh`), nadie usando la consola |
| 0.2 Plugins | ✅ cargados: DMR, CapUnlocker, PSVshell, kubridge, vita-agent |
| 0.3 Espacio libre en `ux0:` | ✅ 8,4 GB |
| 0.4 Relojes | ✅ se leen cada 10 s; el juego pide 444/222 (decisión del usuario, 06-12) |
| 0.5 Overclock a 500/222 | ⬜ lo hace el usuario |
| 0.6 `libshacccg.suprx` (necesaria para vitaGL) | ✅ `ur0:data/`, copiada de la .76 el 22-12 |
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
| 3.1 | KERNEL32 (123): archivos, memoria, hilos, tiempo, cadenas | ✅ lo que el juego usa | `sceIo` en bloques grandes (newlib `fread` iba a 3 MB/s) |
| 3.2 | USER32 / GDI / COMCTL / SHELL / ADVAPI (~75): ventana y sistema | ✅ lo que el juego usa | Casi todo stubs |
| 3.3 | D3D11 + DXGI (COM por vtable) → vitaGL | 🔶 | **06-12 (tarde), en la .42: se ven la carga y el título** con el shader básico (`gfx.c`); las 98 páginas de textura van convertidas a 8 bits (`texconv.py`, se leen al usarse: 1,4 s cada una, muy lento), fuente japonesa recortada de 16,2 a 2 MiB (`fontcut.py`, 2137 caracteres idénticos), volcados con `dump.py`. Faltan los 14 shaders del juego. Antes: **06-12, en la .42: vitaGL arranca dentro del juego y la pantalla responde** (azul de prueba, captura por el agente) y el juego sigue llegando a su bucle principal. Aún no dibuja nada del juego: faltan texturas, shaders, `Draw` y reconocer la vista del backbuffer (sale sin recurso). Lo que use el runtime: buffers, texturas, shaders, estados, `Present` |
| 3.4 | Shaders: los 14 en GLSL ES → vitaGL con caché | 🔶 | **06-12, en la .42: luchadores, retratos y marcador a color.** Los shaders del juego usan las matrices traspuestas (por eso no se veía nada suyo). `shdrconv.py` saca el GLSL de `data.win` a `ux0:data/rivals/shdr/` y `gfx.c` lo compila al usarlo; el cambio de color tiene versión propia ligera (`special == 0`). Los otros 13, sin usarse aún en la consola. Precisión `lowp`/`mediump`/`highp` elegida y justificada por shader |
| 3.5 | Entrada: XInput (cargada con `LoadLibrary`) → `sceCtrl` | 🔶 | 06-12, en la .42: Start, ✕ y abajo responden en título y menús (pulsados por el agente). 20-12: ✕ ○ △, cruceta y los dos sticks ✅; holgura circular y toques cortos que ya no se pierden. 21-12: L y R ✅ (probados por el usuario), ahora L = LB y R = RB; iconos ✕ ○ □ △ L R y textos START/SELECT (`vitabot.py`) |
| 3.6 | Audio: reproductor propio (`tools/vita_run/audio.c`) en lugar de las `audio_*` de GameMaker | 🔶 | **08-12, en la .42: mezcla en el núcleo 2 y música en streaming, sin perder imágenes por segundo; falta que el usuario lo oiga.** Mediciones en TRASPASO. < 1 ms por frame; mezcla en un hilo propio |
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
| 5.5 | Combate 1 contra 1 a 60 fps | 🔶 | ✅ 08-12: 57,5 imágenes/s de mediana (de 45,8, sin los borrados de superficies vacías). Queda GPU en los fondos [GPU-bound] |
| 5.6 | Combate de 4 a 30 estables y velocidad normal (después 60) | 🔶 | ✅ 09-12: mediana 31,3 img/s, partida a 52,2 pasos/s. Hecho: TOPE de 2 pasos por imagen (peor tramo de 6 a 16 img/s), funciones nativas también en llamadas del mismo archivo (lógica de 22,2 a 20,0 ms), HUD a medio ritmo. Reparto plano medido con muestreo (TRASPASO) |
| 5.8 | Recortes opcionales (menú MODS, «Original» disponible) | 🔶 | ✅ EFECTOS REDUCIDOS (humo, polvo, nubes, viento) y ✅ HUD A MEDIO RITMO (09-12: media 32,4 → 33,0 img/s, partida 51,5 → 52,2 pasos/s; en el PC, partida idéntica y 2 de 44 imágenes con un destello una imagen tarde). ✅ SIN FONDO LEJANO (09-12: sfront de 24,9 a 22,8 ms por fotograma con 4 y de 53,4 a 56,3 img/s en 1 contra 1; y escenario del vapor en 1 contra 1 de 42,0 a 50,6 img/s; el resto igual; partida idéntica en el PC). Las salas no tienen capas de fondo del motor. ✅ IA A MEDIO RITMO (16-12: lógica de 13,3 a 11,2 ms por imagen, partida 53,0 → 54,5 pasos/s). ✅ EFECTOS AUTOMÁTICO (16-12: quitados en el 16 % de los pasos; media de 44,7 a 49,0 img/s, partida 54,5 → 55,6 pasos/s) |
| 5.7 | Tiempo para nuestros propios sistemas | ⬜ | Audio, cargas y vídeo usan el tiempo real transcurrido (delta time); la lógica del juego conserva su paso fijo original |

## 6. Gráficos

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 6.1 | 960×540 → 960×544 | ⬜ | Escala 1:1 y 2 líneas de borde |
| 6.2 | Cambio de paleta (`shColorReplaceBlendExt`, colores de personaje) | ⬜ | Es el shader más largo (15,7 KB) |
| 6.3 | Efectos (ondas de choque, puerta, fondos del CSS) | ⬜ | Evitar pases que vacíen las teselas |
| 6.4 | Filtro «Togsvik» | ⬜ | Ver D |

## 7. Juego completo y pruebas (H7)

| # | Tarea | Estado | Visto / falta |
|---|---|---|---|
| 7.1 | Versus local con todos los personajes | 🖥️ | Los 18 personajes: combate contra CPU, resultado y vuelta a la selección. 13 de los 15 escenarios principales vistos en combate; faltan Minas Badger Co. y uno más. ✅ en Vita: selección, escenario y 1 contra 1 |
| 7.2 | Historia | 🖥️ | Capítulo de Forsburn entero (5 fases, cinemáticas, medalla y tabla final), también derrota y «Continuar»; los rivales se sacaron de la pantalla con el arnés (`kN`). Faltan los otros capítulos. ✅ en Vita: mapa y fase 1 (58–60) |
| 7.3 | Abyss y modos de un jugador | 🔶 | 🖥️ Abismo infinito: oleada, derrota, resultados y vuelta. ✅ en Vita: selección (49–50) y oleada (60). Falta Versus abisal y las mejoras |
| 7.4 | Tutoriales y entrenamiento | 🔶 | 🖥️ Práctica con sus opciones (velocidad, botones, hitboxes) y salida; tutorial de movimiento hasta andar. Faltan los demás tutoriales |
| 7.5 | Guardado de opciones, perfiles y progreso | 🔶 | 🖥️ Cambiar, cerrar y volver a abrir: volumen (Vita3K). Tiempos de la Historia escritos en `progression.ini` (PC; la medalla no se vio al reabrir porque el KO forzado dejó la fase 1 en 0). Falta crear un perfil y verlo en consola |
| 7.6 | Física y estado iguales que en el original (huellas, ralentizaciones, interactivos) | ⬜ | |
| 7.7 | Suspender y reanudar la Vita | ⬜ | Solo en consola |
| 7.8 | Capturas PNG de frames fijos y GIF del movimiento en cada prueba | 🔶 | Capturas con el agente y `tools/v3k.py`; sin GIF |

## 8. Entrega

| # | Tarea | Estado |
|---|---|---|
| 8.1 | VPK privado para tu consola | ⬜ |
| 8.2 | Modelo público (herramientas + tu `.exe` → tu build) | 🔶 Conversor de PC, publicado como alfa en la v0.4.0. `frio.bin` (marcas de velocidad) se publica desde el 22-12, después de esa versión, por decisión del usuario |
| 8.2b | VPK público que convierte el juego en la propia Vita (pedido el 26-12) | 🔶 **27-12, en la .76 (PCH-1101): la v0.6.0 publicada NO funciona en una Vita real** (con `app0:` montado no deja escribir en su carpeta). Corregido en la v0.6.1 (publicada el 27-12 con `RivalsConversor.exe`): ✅ convierte todo en la consola en 7 min 32 s; el juego abría y se cerraba al empezar (pila del juego fuera de la del hilo, parada 0x10006); arreglado. ✅ **28-12, v0.6.2 (publicada el 28-12): el juego convertido arranca en la .76 y juega el combate de 4 con las mismas huellas que en el PC (las trece marcas de referencia, hasta el paso 780; hasta el 1 860, dos pasadas iguales entre sí en la consola).** Faltaban dos arreglos: accesos decimales en direcciones impares (la Vita los rechaza, Vita3K no) y textos centrados corridos (🖥️ arreglado, visto en Vita3K). «Salir» cerraba con un fallo en todas las versiones; 🖥️ arreglado, visto en Vita3K, falta en la consola. 🖥️ ✅ 28-12, v0.6.3 en la .73: la VPK autoconvertible convierte en 9 min 49 s, abre y da en el combate de 4 las mismas huellas y tiempos que la del PC. 28-12, v0.6.3: corregida la causa principal (cientos de millones de instrucciones por el intérprete). ✅ En la .73: carga inicial de unos 250 a 140 s; combate de 4, apenas un 5 % mejor (`docs/TRADUCTOR.md`). ⚠️ **Más lento que la versión de gcc [CPU-bound]:** mismo combate, lógica 25–49 ms por fotograma frente a 12–22, y carga inicial más larga (la lógica del arranque, 178 s frente a 50). 🖥️ **`RivalsConversor.exe`** (27-12, pedido por el usuario): lo mismo en Windows en 32 s, sin compilador. **Fase 5: publicada en la v0.6.0 (27-12), por decisión del usuario, sin probar en consola.** Lleva el arte del icono y la LiveArea (permitido por el usuario, 27-12); ni código ni datos del juego. Fases 3 y 4 hechas 🖥️ en Vita3K (`docs/TRADUCTOR.md`): la VPK convierte sola la carpeta de Steam, código y datos, en unos 3 minutos; se puede cortar y sigue, y el resultado es igual al del PC. Antes, fase 2: 🖥️ en Vita3K arranca y juega la demostración de 4 con el código del traductor directo (54 MiB, se hace en un minuto); la partida ya es igual con los dos traductores (hasta el paso 780), y al compararlas salió un fallo del de gcc: `point_direction` hacia la izquierda, mal en todas las versiones publicadas, corregido en el código y sin publicar. Falta medir la velocidad en la consola, que lo decide, y probar ahí el conversor |
| 8.2c | Herramienta del VPK personal en el repo (regla común, guía 35 de VitaComun) | ✅ `RivalsConversor.exe` (`tools/directo/conversor_pc.sh`) y `CONVERTIR.bat`: comprueban la versión por SHA-256 y dejan la VPK personal en `work/`, ignorada. 🖥️ El conversor de 0.6.3 se ejecutó entero en PC; su VPK personal no se ha instalado tal cual en consola (sí la misma traducción). `CONVERTIR.bat` no se repitió esta vez. ⬜ Imágenes propias de LiveArea. |
| 8.3 | Workshop local | ⬜ |
| 8.4 | Menú de trucos | ⬜ |

---

## 10. Partidas en red entre Vitas (en curso desde el 22-12)

**Diseño (22-12): solo viajan los botones.** Cada consola ejecuta el Versus local entero y cada mando es una consola, como en `SamuraiGunnVita` (`motor/src/red.cpp`, probado en PC y en dos Vita3K, sin consolas). Motivo [CPU-bound]: el rollback de Rivals guarda el estado en cada paso y repite pasos al corregir, y la Vita apenas tiene margen en 1 contra 1. No se ha medido.

Lo que trae el juego (nombres del `.exe`): biblioteca `dp_*` con rollback, adaptador de Steam (`SteamNetworking005`) y **otro por sockets** (`dp_net_adapters_adp_gml`: host/join/send), más `rollback_local_test`. Es el plan B si el retardo fijo no basta en internet.

| # | Tarea | Estado | Notas |
|---|---|---|---|
| 10.1 | Partida repetible: misma semilla y mismos botones → mismo estado | 🖥️ | Reloj, fecha y azar comunes; partidas en red aparte (`home_red`), nunca las del jugador |
| 10.2 | Intercambio de botones por UDP, con retardo, reenvío y huellas | 🖥️ | `tools/red.c`. Dos copias en PC, 5 y 10 % de pérdida: hasta 17 900 pasos idénticos con KO, resultados y vuelta. La espera depende del equipo |
| 10.3 | LAN (misma red wifi) | ✅ | ✅ v47: se empareja desde el menú «En línea» del juego (visto en la .73 y la .76). ✅ Vista en una Vita real (.73) contra Vita3K, por dirección directa: 14 399 pasos iguales; al cortar al otro, lo da por perdido y sigue; combate pesado a 57–59 pasos/s (32–40 imágenes); la consola conserva el Wi-Fi. **Entre dos Vitas (.73 y .76), encontrándose solas: ✅** |
| 10.4 | Ad hoc (sin router) | 🖥️ | 23-12: corregido (sockets P2P) y jugado en Vita3K contra otra copia a través de `tools/adhoc_pc.py`: huellas iguales hasta el paso 7 199. En consola, sin probar. Desde el 22-12 se apaga en todas las salidas para que la consola vuelva al Wi-Fi (`vr_red_down`). Solo se prueba con alguien junto a las consolas |
| 10.5 | Internet | ⬜ | Escrito (editor de IP:puerto en pantalla), sin probar. Hace falta un puerto abierto en el router del anfitrión (27990 UDP) |
| 10.6 | Partida completa entre dos Vitas, fluida | 🔶 | Por Wi-Fi: combate entero hasta los resultados, huellas iguales hasta el paso 10 799, 56–59 pasos/s, espera media 0–1,3 ms. Falta jugarla a mano y por ad hoc |
| 10.7 | Partida de 3 y 4 consolas | 🔶 | v44: ✅ 3 jugadores por Wi-Fi (dos Vitas y Vita3K), ~59 pasos/s, sincronizados también al irse uno. 🖥️ 4 copias en PC. Falta con 4 en consola. La v43 no sirve para 3 ni 4 |
| 10.8 | Menús en línea originales por Wi-Fi, como en Fighties (idea del usuario, 27-12) | ⬜ | Guía 32 de `_VitaComun`. Visto en el `.exe` (solo nombres, sin probar): las salas son `steam_lobby_*` y los mensajes `steam_net_packet_*` de la extensión de Steam, que se pueden sustituir; hay además una capa `dp_switch_init_*` (host, join, send, make_lobby) pensada para otra consola. El combate usa rollback con botones y huellas (`dp_output_state`, `dp_flow_rollback_*`), no el estado entero. Propuesta: salas originales por encima y combate con `red.c`, que ya va. Primero, registrar los mensajes para confirmar qué viaja y medir cuánto cuesta guardar el estado |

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
| **CPU** [CPU-bound] | Medido (09-12, 444 MHz): 1 contra 1 a ~57 img/s; 4 luchadores a ~31 img/s con la partida al 87 %. El juego usa un solo núcleo para la lógica | Runtime nativo (9), traductor más ligero (1.9), recortes opcionales (5.8). 500 MHz con PSVshell daría ~12 % más, a decisión del usuario |
| **RAM** [RAM-bound] | 92,25 MiB de código medidos (1.8) + heap del juego + audio | 1.9 y `-O1` pueden bajarlo; la sonda de 3.9 en cada build |
| **VRAM** [VMEM-bound] | 1099 MiB de texturas | 4.1 y 4.2 |
| Compilación | Funciones gigantes | 1.2 |
