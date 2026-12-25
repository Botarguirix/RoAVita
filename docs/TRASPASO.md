# Traspaso a otra PC (07-12-2026)

Para seguir el port en otra PC sin repetir la compilación (casi 2 h en el portátil). En la sesión nueva de Claude, abrir la carpeta del repo y decir: **«lee docs/TRASPASO.md y sigue»**.

## 21-12 (noche): meta 50–60 img/s en todas las pantallas (✅ visto en la .76, CPU a 500, GPU a 222)

Meta del usuario: **mínimo 50 y hasta 60 img/s** en cada pantalla antes de seguir con el resto del roadmap.

| Pantalla | Antes | Ahora | Límite |
|---|---|---|---|
| Menús principal, local y opciones | 60 | 60 | — |
| Modo Historia: mapa, aviso, cinemática y combate de la fase 1 | — | 58–60 | — |
| Selección de personaje, 1 jugador | 43 | 52–54 (18,6 ms) | [CPU-bound] |
| Selección de personaje, 2 jugadores (HMN + CPU) | 47 | **51** (19,5 ms) | [CPU-bound] |
| Selección de escenario | 44 | 59–60 | — |
| Mandos y perfiles | 43–44 | 56–58 | [CPU-bound] |
| 1 contra 1 (CPU nivel 5, dos escenarios) | 53–57 | 58–59 | — |

GPU (`tools/vita_run/gfx.c`): de 20,1 a 9,5 ms por imagen en la selección.
- **Recorte cacheado** (`sci()`): en vitaGL cada `glScissor`/`glEnable`/`glDisable(GL_SCISSOR_TEST)` repinta una máscara de pantalla completa (~60 µs por dibujo). Solo se llama si cambia; el recorte que abarca toda la superficie cuenta como «sin recorte». 17,1 → 9,5 ms.
- **Copias de superficie entera evitadas** (`al_*`): tras 30 veces seguidas sin que nadie lea el destino antes de machacarlo, no se copia; si alguna vez hacía falta, se avisa en el registro («copia que si hacia falta») y se vuelve a copiar 600 veces.
- **Dibujos aplazados** (`df_*`): lo pintado en una superficie que se borra antes de usarse no se envía.
- Shaders sin niebla cuando no hay niebla (sin ganancia medible; equivalente).

CPU (`tools/rt_engine.c`):
- Botones por turnos (`turn_skip`): los que no tocan ese turno ni se leen (se usa su sitio de la última vez, como mucho de hace 8 imágenes).
- `bottombar` Draw_72 (`FN(42e9230)`) y `css_bg_step` (`FN(f3ed90)`): pintan en su propia superficie; si nada se mueve, una imagen sí y otra no. El fondo va por reloj (`get_timer`): no cambia de velocidad.
- `draw_sprite_2x` nativo (`FN(3118220)`): en el PC, 25 000 llamadas con los mismos argumentos que la original; en la Vita apenas se nota.
- Comprobado en el PC: banco de 41 resúmenes idéntico al del motor original; capturas de la selección correctas.

Abismo, tutoriales y Práctica (22-12, .76, misma configuración):

| Pantalla | Antes | Ahora | Límite |
|---|---|---|---|
| Abismo infinito, selección de personaje | 41 | 48–49 (20,5 ms) | [CPU-bound] |
| Abismo, pantalla de oleada | — | 60 | — |
| Tutorial (movimiento básico) | 36 | 44 (22,4 ms) | [CPU-bound] |
| Práctica: selección | — | 56–58 | — |
| Práctica: entrenamiento | — | 60 | — |

- Los turnos de los botones ya no dependen de la sala 3: valen en cualquier sala con una instancia del cursor de selección (`css_room()`; el Abismo es la sala 78).
- Textos del tutorial: `draw_text_outline_color_ext` (`FN(da4f30)`) va por `text_outline` y `draw_text_ext` (0x5581e50) por la grabación de `rt_text.c`; cadenas de hasta 255 letras. En el PC, píxeles iguales; 9 → 2,9 ms en la Vita.
- Tutorial (22-12, g11): `draw_tutorial_text` (`FN(2f07e80)`) graba sus llamadas de dibujo (dos draw_sprite_stretched, dos draw_set_blend_mode, el texto con la fuente de ese momento y la flecha) y las repite mientras argumentos, x, y, fuente y fase del parpadeo sean iguales; cerca del cambio de la flecha, la original. `string_length`/`string_char_at`/`string_width` rápidos en `str_fast`. PC: 1400 repeticiones comparadas, 0 distintas (`-DCMP_EV`); píxeles iguales. Vita: 6,5 → 1,7 ms; tutorial 44 → 51 img/s.
- ⚠️ Navegar con el agente: tras instalar, la primera pulsación se pierde a veces; relanzar (`otra.sh`) y `start:120:20 cross:150:12`. Una pasada desviada cambió «Mi región» (En línea) de N/A a WC en la partida guardada.
- La compilación con marcas necesita `MARCAS=1 DEFS=-DMARCAS` (sin `MARCAS=1`, `engine_over.sh` no recompila los `PASA` y el enlace falla).

Pendiente de esta meta:
- Medir con la consola Abyss, tutoriales y entrenamiento.
- Lo que más pesa aún con 2 jugadores: motor 5,2 ms, `bottombar` 1,4, reloj del menú 0,9, `cs_playercursor` 0,7, `cs_rules_but`/`cs_cpu_lvl_up_but` Draw 0,6 cada uno.
- ⚠️ Un VPK se cerró antes de `main` (en `__libc_init_array`) sin causa clara: dependía de cómo quedaba el ejecutable, porque con 1500 instrucciones de relleno (`-DRELLENO`) arrancaba. **Ver arrancar cada VPK antes de publicarlo.**
- RAM y VRAM sin cambios (no hay reservas nuevas): CDRAM de vitaGL 78 MiB al arrancar.

## 21-12 (tarde): selección de personaje y menú MODS (✅ visto en la .76, CPU a 500, GPU a 222)

**Selección de personaje: de 28,9 a 23,5 ms por imagen, de ~34 a 43 img/s [CPU-bound].** No llega a 60: faltan ~7 ms, y lo que queda es plano (decenas de piezas de 0,2–0,5 ms).

| Cambio | ms/imagen al medirlo |
|---|---|
| v0.3.1 | 28,9 |
| Reparto de eventos, alarmas, movimiento y avance de imagen nativos (`FN(565f930…5629220)`): ~640 instancias por imagen, 900 consultas sin evento | 27,0 |
| Textos con borde de una pieza (`text_outline`, rt_text.c): el script pintaba cada texto de 9 a 26 veces | 25,4 |
| `AdvanceGameFrame`: `__with_sync` solo con las instancias que tienen el `event_user` (550 repasos menos por imagen; 2,37 → 0,48 ms) | 24,1 |
| `string_width` y `string_height` guardados | 23,5 |

- Comprobado en el PC: 41 resúmenes del banco de 4 iguales a los del motor original; píxeles de la selección iguales salvo el fondo animado y el reloj; 0 medidas de texto distintas; 0 vueltas mal contadas.
- **⚠️ En la Vita los scripts no apuntan su número de línea** (el perfil dice `:0`): nada debe depender de `LD32(traza + 8)`. La primera versión del filtro lo hacía: iba en el PC y en la consola no hacía nada.
- 1 contra 1 del banco (máquina contra máquina, todos los efectos, `banco.txt` = 2): 17,5–18,7 ms, igual que antes (53–57 img/s); por imagen, lógica ~6 y dibujo ~3,5 (9,7 y 4,9 el 08-12, a 444). El menú MODS se vio en la selección y en el título; en pleno combate, no.
- Lo siguiente, por tamaño: motor 5,2; `header` 1,9; `bottombar` 1,9 (`f_55ad9d0`, dibujo de trozos del fondo, 0,7); `cs_playercursor` 1,7; fondo 1,0; `controls_update` 1,0; botones de submenús ~4 entre todos.
- **Menú MODS** (`port_opts.c`, `mods_ui.c`): L + R + SELECT, juego en pausa, aspecto de Valdis (Jersey 15), español e inglés; se guarda en `mods.ini`. El agente no puede pulsar L ni R: con `ux0:data/rivals/mods_prueba.txt` también abre con SELECT + △. **Fuente del juego** (22-12, `fontmod.c`): las 6 fuentes de data.win son letras blancas sin suavizar en la página 35; al cargarla (`page_load` en gfx.c) cada letra se redibuja con la TTF elegida dentro de su mismo hueco (alto de la «H», ancho de la «n» como tope), así que medidas y avances no cambian; las que la TTF no tiene se quedan. Cambiar suelta la página y se vuelve a leer. Visto en la .76 con Press Start 2P y Audiowide, y vuelta a Original. Las finas (Audiowide, Orbitron…) se leen mal a ese tamaño.

## 20-12: menús a 60 y controles revisados (✅ visto en la .76, PCH-1101, juego a 444/222)

**Prioridad nueva del usuario:** el 1 contra 1 ya le va a 60 con todo original; el combate de 4 se deja. Lo importante: menús y controles fieles.

| Pantalla | Antes | Ahora | Qué lo frenaba |
|---|---|---|---|
| Menú principal | 26–32 img/s | 59–62 | [CPU-bound] `string_upper` y `gtxt` |
| Menú local | 19 (ya con lo anterior arreglado) | 59–61 | [GPU-bound] contornos de los textos |
| Mapa de historia | 33 | 60 | [CPU-bound] `string_upper` |
| Selección de personaje | 17–19 (07-12) | 33–37 | [CPU-bound] ordenación de `__with_sync`; lo que queda es plano |
| Selección de escenario | sin medir | 44 | [CPU-bound] |
| Práctica | 43–59 | 57–62 | — |

- **`string_upper` (`FN(558b120)`)**: pasaba cada letra por la CRT; el resultado se guarda por texto (512 entradas). 9000 llamadas comparadas, 0 distintas.
- **`gtxt`**: `gtxt_on_off` ya no vacía la tabla (solo lee); se vacía en `gtxt_init` y si cambia `global.language`. 63 837 llamadas, 0 distintas.
- **`__with_sync`**: la ordenación propia estaba limitada a 64 instancias; la selección tiene 149 y caía en `ds_list_sort` (18 ms por imagen). Ahora hasta 512. 5000 listas, 0 distintas.
- **`FN(562c4b0)`**: tabla de eventos, 2 millones de búsquedas, 0 distintas.
- **Textos con contorno (`text_cache` en `gfx.c`)**: cada letra se pintaba hasta 80 veces; en el menú local eran 17,6 pantallas de 26,4. Si el mismo dibujo se repite 3 imágenes, se guarda en una superficie de 1024×512 (2 MiB de CDRAM) y se copia. Uno nuevo por imagen como mucho. Lleva 2 puntos vacíos alrededor: sin ellos se colaba una columna del trozo vecino.
- **Controles (`pad_read`)**: la holgura del stick era por eje y torcía el ángulo; ahora es circular (20 de 128) y fuera de ella pasa el valor tal cual, como un mando de XInput. Los toques que empiezan y acaban entre dos imágenes ya no se pierden. El juego lee cada botón 1:1 y aplica la asignación del perfil. ✅ En la Vita: ✕ ○ △ START, cruceta, stick izquierdo (camina) y derecho (ataca hacia su lado). ⬜ L y R en combate: sin comprobar. Sin vibración; LT y RB no existen en la Vita.
- **21-12, v0.3.0 en la .76 (✅ visto):** 1 contra 1 contra la máquina (nv. 5, Sylvanos–Wrastor, hielo, un minuto de pelea): 60 img/s en todos los avisos del registro. Opciones 60 (antes 52), «Mandos y perfiles» 43–44 (antes 25) [CPU-bound], resultados 60, selección 32–35 y escenario 45.
- **Botones de la Vita (21-12, pedido por el usuario):** L y R funcionan (probados a mano por el usuario: esquiva con dirección, bloqueo sin ella). R pasa de RT a **RB** (`pad_read`): por defecto LB, RB, LT y RT hacen los cuatro lo mismo, esquivar, así que solo con L y R no falta nada. Avisos: `tools/vita_run/vitabot.py` cambia la lista de cuadros de los iconos en `data.win` (✕ ○ □ △ L R, dibujos del propio juego) y los textos de `LOC_*.txt` (SELECT, L, R); `main.c` cambia los textos fijos del `.exe` («PULSA START», LB/RB de la pausa). Se pasa **después** de `datacut.py`, y hay que subir `data.win` y los cuatro `LOC_*.txt` de `work/vita_data`.
- **UndertaleModCli:** su salida a un archivo, no a una tubería (así a veces no ejecutaba el script), y el archivo se debe llamar `data.win`.
- **⚠️ L y R no se pueden probar con el agente:** en una misma secuencia, △ SELECT □ llegan al juego (`botones` en `run.txt`) y L (0x100) y R (0x200) no, ni con `input submit` ni con macro. Las pruebas del 20-12 no valían. Causa sin confirmar; hay que pulsarlos a mano y buscar `botones 00000100` y `00000200`. El registro solo anota los 60 primeros cambios.
- Consolas: la .75 es la de Carrion y la .76 la de Rivals (responden las dos a la vez).
- Comparaciones: `DEFS=-DCMP_EV`. Área pintada por dibujo en el PC: `H2_D3D=<imagen>` escribe `AREA` en `d3d/log.txt`.
- **Al medir:** no parar una compilación de la Vita a medias: sus procesos siguen y la siguiente falla con «Multiple redefinition».

## Dónde estamos (07-12, 19:30; visto en la .42, PCH-1101, 444 MHz)

| Prueba | Resultado |
|---|---|
| Título | 60 fps |
| Práctica sin rival | 60 pasos por segundo, 43–59 imágenes; en «30 fijos», 60 y 30 |
| Combate de 4, versión estable (`all_o3`) | 38–46 pasos por segundo con 1 dibujo de cada 2 |
| Combate de 4, con 66 archivos tratados por `cold.py` | 43–59 pasos (una sola prueba, otro combate) |
| Menús y selección | 34–38 pasos, 17–19 imágenes |

**Meta actual del usuario: combates de 4 a 30 fps estables y velocidad normal** (2 pasos y 1 dibujo en 33 ms; la versión estable gasta 44–49). Después, 60. Menú **MODS** con L + R + SELECT (SELECT + START hasta la v0.3.1): FPS 60, 30 fijos o automático; efectos; contador.

## ⚠️ Cómo mide el tiempo el juego (07-12, 20:40, PC de trabajo; visto en la .42)
**En combate, Rivals recupera el tiempo solo.** `NetworkManager_Step_0` suma `delta_time` y llama a `NetworkAdvanceFrame` una vez por cada 16 666 µs, con un tope de 4 por paso de GameMaker. Consecuencias:
- Los «pasos por segundo» del contador y de las tablas de este documento son pasos del motor, **no de la partida**. Contando llamadas a `controls_update`, la partida va a 56–60 pasos por segundo en casi todos los combates de 4 y baja a 50 en los peores.
- Si un paso de partida cuesta `c` ms y lo fijo de cada imagen `O`, la imagen tarda `O / (1 − c/16,67)`: cada ms de `c` pesa mucho y, cerca de 16, se dispara hasta el tope.
- Saltar dibujos paga dos veces lo fijo del motor. Con `c` de 9–10 ms: 27–31 imágenes por segundo dibujando siempre, 21–23 con 1 de cada 2. Con `c` de 12–16: 13–23 dibujando siempre (con 1 de cada 2 no se ha medido un combate tan pesado).

**`all_o4` no es lenta.** Repetida sin tocar la consola: 1,4–1,8 ms por luchador y paso, igual o algo mejor que la otra (1,5–2,0; combates distintos). Los 46–151 ms de antes encajan con esa acumulación de pasos, más la GPU a 111 MHz.

**GPU a 111 MHz:** `prof.c` solo pedía 222 si al arrancar leía menos, y a veces lee 222 un instante. Ahora se repite cada 10 s (✅ visto en la .42 el 08-12: 111 → 222).

**Lo que hunde los combates pesados** (ms por paso de partida; los 4 luchadores juntos cuestan siempre 6,6–7,4):

| Objeto | Coste | Funciones |
|---|---|---|
| Hierba de Sylvanos, `wolf_grass_obj` | 2,5–4,0 en `Other_10` | `39862e0` |
| Burbujas de vapor, `steam_bubble_obj` | 3,0 en `Other_10` + 1,5 en `Other_11` | `39b0b30`, `39ae190` |

**Siguiente:** versión nativa de esos eventos, comparada en el PC llamada a llamada. Después, que el modo de 30 fijos use el acumulador del juego y no el salto de dibujos.

Para medir: `work/medir.sh <vpk de la tarjeta | ->` y `work/tmp/pasos.py <registro>` (necesita los cronómetros de `ex.py`). El VPK de `all_o4` es `rivals_run_1207_192139.vpk` y el anterior `rivals_run_1207_192953.vpk`, los dos en `ux0:data/rivals/`.

**08-12:** `with` y `__with_sync` más rápidos en `rt_engine.c` (comparados en el PC; en la Vita, sin ganancia medible: 12,8 → 12,9 ms por paso de mediana). Ojo: un `return` dentro de un `with` suelta su tabla con `YYFree` (`5558eb0`), no con el fin del `with`; `with_own` lo cubre.

**08-12, `-O2` adoptada (✅ medida dos veces en la .42, 444 MHz) [CPU-bound].** Con `banco.txt` en `ux0:data/rivals/` la demostración repite los mismos combates de 4 entre pruebas, y así se compara de verdad (`AdvanceGameFrame` por paso, combates 1–5, con cronómetros):

| Objetos | ms por paso | imágenes/s |
|---|---|---|
| `all_o3` (GML con `-Os`) | 12,22 | 19,5 |
| `-Os -freorder-blocks-algorithm=stc` sobre `cold.py` | 12,17 | 20,8 |
| `all_o3` con los 1836 archivos usados enlazados juntos (`HOT=`) | 12,21 | 19,4 |
| **`all_o4`: esos 1836 con `cold.py` y `-O2`** | **11,34 y 11,35** | **23,8** |

Cuesta 7 MiB más de código. Se rehace con `tools/build_hot.py`. `-freorder-blocks-and-partition` no existe en arm-vita-eabi: el código frío no se aparta, solo se reordena. Juntar o encoger el código no da nada, así que la sospecha de la caché de instrucciones pierde fuerza. Los peores tramos con `all_o4` siguen en 15–17 ms por paso.

**08-12, sonido (🔶 medido en la .42 a 444 MHz; nadie lo ha oído todavía).** `python tools/sndpack.py <carpeta del juego> work/sonido.pak` y copiar a `ux0:data/rivals/sonido.pak` (sin él, mudo). `audio.c` sustituye las 22 `audio_*` que usa el juego (FN en `rt_engine.c`, solo Vita; `audio_group_load` sigue siendo la original): mezclador y cargador en el núcleo 2, caché de efectos de 4 MiB, música en streaming. Banco 1 contra 1, 14 min: hilo del juego ≤ 0,105 ms por fotograma; mezcla 0,43 ms de media como mucho y 1,03 ms de pico por bloque de 11,6 ms; 11 voces; 0 cortes de música; img/s 56,8 de mediana (55,9 sin sonido, mismos combates). Con 4 luchadores: ≤ 0,46 ms por fotograma y 16 voces. Un efecto suele esperar < 10 ms a la tarjeta; al empezar combate, 100–270 ms. RAM: 4 MiB de caché + 128 KiB por música + el descompresor (total del juego sin medir). Por comprobar de oído: volumen, izquierda/derecha y el paso de la entrada al bucle de la música. Las prioridades de hilo de la Vita van de -32 a +31 alrededor de 0x10000100: -40 falla con 80028023.
**Los hundimientos a 5–10 img/s en combates de 4 [CPU-bound] venían de recuperar tiempo:** cuando un paso de partida cuesta cerca de 16,7 ms, el juego acumula hasta 4 pasos por paso del motor (8 por imagen si además se salta un dibujo) y cada imagen tarda aún más. La hierba de Sylvanos (`wolf_grass_obj_Other_10`, unos 4,6 ms por paso) solo lo empujaba. Desde el 08-12, `TOPE` (`port_opts.c`) deja 2 pasos por imagen (3 con 30 FIJOS) y no se saltan dibujos en combate. Medido en la .42 con el banco de 4 luchadores, una pasada por versión: sin tope, mediana 26,1 img/s, peor tramo 6; tope 3, 27,1 y 9; **tope 2, 29,4 y 16**. A cambio la partida va más lenta cuando no llega: mediana 49,8 pasos por segundo contra 55,2 sin tope (normal: 60).

**08-12: las funciones nativas no se usaban en llamadas del mismo archivo.** `engine_over.sh` renombraba con objcopy también esas llamadas, que seguían yendo a `orig_`; así, `place_meeting` nunca usó la búsqueda de choques nativa. Ahora los 9 archivos afectados se recompilan con solo la definición renombrada. 🖥️ 1,1 millones de choques comparados con la original: 0 distintos en si hay choque (en 1088, otra de las instancias que chocan). ✅ En la .42, 4 luchadores, una pasada: lógica por imagen 22,2 → 20,0 ms, mediana 29,4 → 30,5 img/s, peor tramo 16 → 17,6, partida 49,8 → 51,7 pasos por segundo [CPU-bound]. 1 contra 1: 56,5 img/s (56,8 antes: igual).

**Reparto medido en la .42 con cronómetros (4 luchadores, antes de ese arreglo):** los luchadores (`oPlayer_Other_10`) gastan unos 2,1 ms por luchador y paso, y de eso 0,33 son `place_meeting` (18 llamadas de 18 µs). La hierba y el vapor, como mucho un 12 y un 21 % del tiempo de un tramo, y solo en algunos combates.

**09-12, muestreo de scripts en combates de 4 (✅ en la .42, 444 MHz, 463 000 muestras de combate) [CPU-bound]: el reparto es plano.** Ningún script pasa del 6 % de tiempo propio: `state_update` 5,8 %, `AdvanceGameFrame` 5,2, `scr_movement` 3,8, `oPlayer_Other_10` 3,8, `ai_update` 3,0, `ai_get_target` 2,7, `get_sword_spr` 2,7 (real: no llama a otros scripts; es una cadena de unas 150 comparaciones `YYCompareVal`, solo para dibujar la espada de plasma), `oPlayer_Draw_0` 2,2. En total, los luchadores (`oPlayer_Other_10`) son el 38 % y la IA el 9,5 %. Las funciones integradas no salen en la pila: su tiempo cuenta como propio del script que las llama. Con este muestreo, la misma partida da 30,2 img/s de mediana y 19,8 ms de lógica por imagen. Para resumirlo: `work/tmp/smpsum.py <registro>`.

**09-12, funciones integradas (🖥️ perfil del PC, `H2_PROF=2500:9000`, banco de 4, ejecutable posterior a f80963e): también plano.** Del tiempo del juego: `yyref` (variables de instancia) 5 %, `dispatch` 3,9 %, `YYCompareVal` 3,4 % (ya nativa; lo que queda son `strcmp` de los `switch` de texto), copia de RValue 3,3 %, `place_meeting` 1,6 %, `string` 1,5 %, el resto por debajo del 1 %. `place_meeting` ya va por la versión nativa: el 94 % de las llamadas son con objeto y solo el 6 % con instancia. Cuidado: un perfil hecho con el ejecutable anterior al arreglo de las llamadas dentro del mismo archivo daba un 77 % de caídas a la original, y era falso. Conclusión: no queda ninguna pieza que, acelerada sola, dé más de un 2–5 %.

**09-12, recorte: HUD a medio ritmo (✅ medido en la .42, 444 MHz, banco de 4, una pasada por versión) [CPU-bound].** Opción `HUD` del menú MODS (ORIGINAL por defecto; se guarda como 4.º número de `opciones.txt`). Código en `tools/rt_text.c`. El Draw GUI del HUD (0x41200f0) se dibuja en una superficie una imagen sí y otra no; en las demás solo se pinta esa superficie. El evento solo cambia `draw_time` (variable 1475: +1 por imagen, vuelve a 0 en 40), que se lleva a mano. El HUD dibuja en píxeles de la ventana, no del GUI: con una superficie del tamaño del GUI no salía nada. En el PC: la partida es idéntica y 32 de 44 imágenes coinciden al píxel; 10 difieren en 1 nivel de color y 2 muestran un destello del marco con una imagen de retraso. Vita: media 32,4 → 33,0 img/s, lógica 19,6 → 19,1 ms, partida 51,5 → 52,2 pasos/s. Tramo a tramo, +1 img/s casi siempre; dos pasadas del mismo código difieren en ±1. El registro muestra `HUD: N rehechos, N reusados`. En el banco: `DEFS=-DHUD_BANCO`. ⚠️ `work/venv.sh` perdía `DEFS` al pasar a MSYS2; ya lo pasa con `env` (las medidas de TOPE no se vieron afectadas: lo definían dentro del script).

**09-12, recorte: sin fondo lejano (✅ medido en la .42, 444 MHz, banco de 4 y de 1 contra 1, una pasada por versión).** Opción `FONDO` del menú MODS (ORIGINAL por defecto; 5.º número de `opciones.txt`; en el PC `H2_FONDO=1`). Código en `tools/rt_text.c`. No se ejecuta el Draw Begin (evento 72) de los objetos que pintan el fondo de cada escenario (`draw_*_bgs` y parecidos): el cielo y las capas lejanas quedan en negro; escenario, plataformas y luchadores igual. Quitar también su Draw normal borraba plataformas (la torre): descartado. En el PC la partida es idéntica (28 de 28 posiciones del banco iguales).
- **Ganancia pequeña y solo en el escenario sfront** (combate 3 del banco): 4 luchadores, 24,9 → 22,8 ms por fotograma; 1 contra 1, 53,4 → 56,3 img/s. En los demás escenarios esos objetos ya eran baratos: el resto de combates, igual dentro del ruido.
- Los combates de 1 contra 1 más lentos (5 y 9, 42 y 47 img/s) no cambian: su fondo lo pinta el motor (capas de la sala), no estos objetos [GPU-bound]. (Ver «Ampliado»: no eran capas sino otros objetos.)
- **Ampliado (09-12, tarde): capas y fondos animados.** Las salas de combate no tienen capas de fondo del motor (`layer_get_all` + `layer_background_get_id`: ninguna de sus 8–11 capas tiene fondo), así que ese camino no existe. Lo que pinta el fondo de los combates lentos son objetos: se añaden al recorte los Draw Begin de `plasma_bg_anim`, `steam_bg_anim`, `poison_bg_anim`, `grass_bg_anim`, `firebg_anim_spr` y los barcos del cielo (`draw_ships_obj`). En total, 29 eventos. En el PC, banco de 4 con las mismas posiciones.
- En la .42 (una pasada), 1 contra 1: **combate 5 (escenario con vapor) de 42,0 a 50,6 img/s** y el 9 (plasma) de 47,8 a 49,2; media 53,7 → 54,1. Con 4: media 44,4 → 44,6 img/s por tramo, partida 52,4 → 52,8 pasos/s. Los demás combates se mueven ±3–5 img/s entre pasadas: ruido.
- Registros: `work/vita_run_1209_bg{0,1,2}_{4,2}.txt` (bg2 = con los fondos animados) (4 = banco de 4, 2 = 1 contra 1); resumen con `work/tmp/absum.py`.

**08-12, 1 contra 1 (✅ medido en la .42, 444 MHz; máquina contra máquina, sin sonido).** `banco.txt` que empiece por `2` (en el PC, `H2_BANCO=2`) deja la demostración en los jugadores 1 y 3:

| | 1 contra 1 | 4 luchadores |
|---|---|---|
| imágenes/s (mediana) | 45,9 | 24,6 |
| paso de partida (mediana) | 4,9 ms | 10,8 ms |
| pasos de partida por segundo | 58,5 | 53,4 |

- Por imagen, en 1 contra 1: lógica 9,7 ms, dibujo de GML 4,9, motor 2,2, órdenes 0,9 y **4,4 de espera**.
- Dos imágenes en la cola en vez de una: sin ganancia (45,7). Descartado.
- En muchos tramos el hilo de dibujo no para nunca (5,5 ms trabajando y 16 presentando, 45 imágenes/s). Con los tres búferes de vitaGL, eso apunta a **[GPU-bound]**, sin medir aún el tiempo de GPU. Los combates de 4 siguen [CPU-bound] (el hilo de dibujo está parado casi todo el tiempo).
- A otro núcleo solo se pueden pasar 1,5–2,5 ms por imagen (órdenes y parte del motor).
- Candidatas a nativo: `get_sword_spr` (2,3–2,8 ms por imagen con Clairen) y `get_ingame_sprite` (al cargar, hasta 4,4): cadenas larguísimas de comparaciones.
- Nombres de las variables de GML: 7697 pares {nombre, id} en el `.exe`, desplazamiento 0x5b9b1d8.

⚠️ Agente: no repite una subida idéntica aunque el archivo se haya borrado, y rechaza pisar uno cambiado sin `--overwrite`. Comprobar el contenido bajándolo.

**08-12, GPU en 1 contra 1 (✅ en la .42): de 45,8 a 57,5 imágenes/s de mediana, mismos combates.** Confirmado que era [GPU-bound]: 19–22 ms por imagen (cronómetro nuevo, `EXP=1 build.sh`: cada escena avisa al acabar y `vr_gpu_dump` lo reparte por superficie). Los 4 borrados por imagen de las superficies del humo (1024×768), casi siempre vacías ya, se saltan; además ahorran volver a entrar en la escena principal.
- Lo que queda en la GPU: ~13 ms en 960×540, sobre todo los fondos (varias capas con mezcla mayores que la pantalla). Idea: marcar qué trozos de cada página son opacos o transparentes, y pintar los opacos sin mezcla.
- Intercambiar la escena con su copia en vez de copiarla: no vale tal cual, el juego vuelve a pintar esa superficie sin borrarla.
- Los tramos que siguen por debajo de 50 son [CPU-bound].
- Los tiempos de GPU del título (16,7) incluyen la espera a la pantalla: no son trabajo.
- Combate de 4: sin medir con este cambio.

**13-12, hierba y burbujas (Vita: registro del banco de 4 del 09-12; PC: banco entero perfilado).** Son la hierba de Sylvanos (`wolf_grass_obj`) y las nubes de vapor de Hodan (`steam_bubble_obj`): las dos golpean, así que no se pueden recortar, solo acelerar con el mismo resultado. Están en los **tres peores tramos del banco**: combate 8, 57,1 ms por imagen (hierba 9,4 de 41,3 de partida); combate 1, 46,2 (burbujas 7,6 de 29,1); combate 5, 43,9 (burbujas 8,1 de 29,6). En el resto de combates no aparecen. En el PC su coste se reparte por casi todas las líneas (ninguna pasa del 7 %): es el gasto general del GML traducido (`yyref`, `dispatch`, RValue), no un bucle caro. Acelerarlas es reescribir en C el evento entero: unas 300 líneas de GML las burbujas y 120 la hierba, con `with` sobre los jugadores, cajas de golpe y `random_func`. Perfilador del PC: `H2_PROF=desde:hasta` guarda ahora la línea de GML de cada muestra (`prof.py ... L:<prefijo>`), aguanta el banco entero y escribe `prof.bin` cada 6000 imágenes; `work/tmp/porcomb.py` (por combate) y `work/tmp/dentro.py <dirección>` (qué hay debajo de una función). Si `rivals_h2.map` sale vacío: `nm` del ejecutable (ver `work/tmp`).

**PC de trabajo (`D:\Proyectos\RivalsVita`):** ya compila el VPK y el arnés de PC, con VitaSDK en `C:\vitasdk` y MSYS2 MINGW32. `SOLO_ENLACE=1 bash tools/h2/build.sh` enlaza sin mirar los 4471 objetos. El 08-12 la .42 rechazaba el certificado de esta PC (`unknown ca`): es intermitente: tras emparejarla volvió a pasar un rato y luego se arregló solo. Reintentar antes de volver a emparejar.

**16-12: la Vita PCH-1101 pasó de la .42 a la .61** (la misma consola y el mismo emparejamiento: solo se cambió `vita_ip` en `~/vita-agent-config-rivals/config.json`; copia en `config.json.bak42`). Reserva: `vita_reserva.sh tomar 61 ...`. Los guiones de `work/` ya usan la .61.

**16-12, núcleo 1 para preparar vértices: sin medir en la Vita.** La cadena es `draw_sprite_ext` → `f_563a210` → `f_55ad2a0` (6 vértices con seno y coseno; `f_55ad9d0` para trozos). En el PC es ~3 % del tiempo del juego. Dos intentos de medida fallaron: saltar la función deja las texturas sin cargar (GameMaker las carga ahí dentro), y envolverla con `FN` también rompió el dibujo (millones de «Error attempting to draw sprite» en `run.txt`, 90 MB) sin llegar a contar llamadas: probablemente por la recompilación de `engine_over.sh` con `work/h2/ccold`. Sin resolver; deshecho.

**20-12, consola nueva .76, 500 MHz otra vez y 4.º núcleo (CapUnlocker) (⚠️ sin ganancia; banco de 4 con recortes, misma partida; `work/vita_run_1220_{j500,n3}.txt`) [CPU-bound].** El agente apunta ahora a la **.76** (`~/vita-agent-config-rivals/config.json`, copia en `config.json.bak61`). `vita_reserva.sh` no conoce la .76: no se pudo reservar. **500 MHz:** el registro volvió a leer CPU 444 en las 79 lecturas; el perfil de PSVshell no se aplica en esta consola a RIVRUN001. Lógica 10,0 ms, media 48,7 img/s, igual que a 444 en la .61. **Núcleo 3:** CapUnlocker ya estaba cargado en la .76 (`ur0:tai/config.txt`, *KERNEL), como en la de Carrion. Reparto de hilos: lógica sola en el núcleo 0 y dibujo solo en el 1; sonido, carga de sonido, medidor y tiempo de GPU en el 2. Con `-DNUCLEO3` (`VR_CPU_AUX` en `vr.h`) estos últimos van al 3. Resultado: lógica 10,0 → 9,7 ms y media 48,7 → 48,5, ruido. El sonido funciona, pero peor: mezcla de 680 a ~800 µs de media y un bloque de 198 ms (cada bloque dura 11,6 ms: corte audible). Por defecto se queda en el núcleo 2. La lógica es un solo hilo y ya tiene su núcleo: el 4.º no la acelera sin repartirla en hilos.

**19-12, recorte ETIQUETAS (⚠️ sin ganancia, deshecho; .61, 444 MHz, banco de 4 con recortes, misma partida: 290 de 290 resúmenes iguales; `work/vita_run_1219_i{ok,et}.txt`) [CPU-bound].** No pintar el porcentaje de daño sobre cada luchador. Es el texto que dibuja `oPlayer_Draw_0` directamente con `draw_text`, sabido por el script en marcha de la pila (`SYYStackTrace`, cabeza en 0x604a560). En el PC desaparecía solo eso (las imágenes solo cambian en esa franja) y la partida era la misma (112 de 112). En la Vita: dibujo 2,9 → 3,0 ms, lógica 10,1 → 9,9 y media 48,2 → 48,6 img/s; todo ruido. Ojo: `draw_white_text_outline` (0,34 ms en `vprof.py`) solo lo usa la pantalla de título (`title_screen_draw`), no el combate. Su peso venía de los ratos de título entre combates del banco, que `vprof.py` también cuenta. En combate, los controles (`controls_update`, 1,9 % del juego en el PC) también son planos: la línea más cara es el 3 % del script.

**19-12, `state_update` por dentro (🖥️ perfil del banco del PC, `prof.py 100000 5 L:gml_Script_state_update`): no merece reescribirlo.** Ocupa 474 KB de x86 (0xb7ff60–0xbf3b60), unas 3 100 líneas de GML y decenas de archivos traducidos (k00485…); Ghidra se queda sin tiempo al descompilarlo. Es el 3,1 % del juego en tiempo propio, y dentro el reparto es plano: la línea más cara, la 898, es el 7,6 % del script (0,24 % del juego). Las 897–898 y 913–914 juntas, un 16 %: son bucles `for` sobre un array del luchador (`yyref` de la variable 0xf9c, índice con `rtn_408290` y comparación con `YYCompareVal`). En el C traducido la línea en marcha se guarda con `ST32(esi+0x3c, N)` (no `X86_LN`), así que `lnc2.py` no la ve en estos archivos: buscar `0x<línea en hex>u`. Reescribir a mano las 10 líneas más caras daría <1 % del juego. Descartado.

**19-12, perfil de combate en la Vita (.61, 444 MHz, banco de 4, 41 tramos de combate de `work/vita_run_1219_hok.txt`) [CPU-bound].** Herramienta: `python tools/vita_run/vprof.py <run.txt>`, que junta los perfiles de cada 10 s del registro (ms por fotograma, de media). La lógica de la partida (`AdvanceGameFrame`, 11,5 ms con todo) es sobre todo el paso de los luchadores, `oPlayer_Other_10`, con 7,2 ms. Dentro de él: `state_update` 3,3, `controls_update` 1,4, `scr_movement` 1,2, `ai_update` 1,0 y `attack_update` 0,6. Coste propio (con las integradas que llama): ningún script pasa de 1,2 ms. Los más caros son `AdvanceGameFrame` 1,17 (los bucles del motor sobre las instancias), `scr_movement` 0,82, `oPlayer_Other_10` 0,81 y `controls_update` 0,51; los siguientes 20 están entre 0,2 y 0,4. Confirma en la consola lo que decía el PC: el perfil es plano. Reescribir un script a mano daría como mucho ~1 ms, y hace falta bajar unos 2 ms. Lo que más pesa de una vez es `state_update` con todo lo que llama (3,3 ms). La línea de GML sale casi siempre como 0 en la Vita, porque el código traducido no actualiza la pila de líneas: para eso, el perfilador del PC.

**19-12, fase 2: rutas rápidas en línea (`-DRTN_INLINE_REAL`) (⚠️ sin ganancia; .61, 444 MHz, banco de 4 con recortes, misma partida; `work/vita_run_1219_h{ok,inl}.txt`) [CPU-bound].** El caso REAL de `REAL_RValue`/`INT32_RValue`/`BOOL_RValue` y, nuevo, de `YYCompareVal` con dos REAL (copia exacta de la ruta lenta; NaN, a la lenta) va escrito en cada llamada en lugar de llamar a `rt_native.c`. En los 1836 archivos calientes son unas 125 000 llamadas. El código casi no crece (+9 KB de `.text`; el 30-11 era un +8 %, con el traductor de entonces). En el PC, 112 de 112 posiciones iguales. En la Vita, lógica 9,7 → 9,8 ms y media 48,5 → 47,8 img/s: nada. El salto a `rt_native.c` no es lo que cuesta. Lo caro debe de ser cargar y guardar los RValue en la memoria emulada, y eso no lo quita una ruta en línea. No se usa: la opción se queda en `rt_native.h`. Herramientas: `build_hot.py` y `tools/h2/build.sh` aceptan `DEFS`. Para la Vita, objetos aparte con `O_DIR=.../all_o5`. Ojo: en el PC hay que forzar la recompilación (`touch tools/x86rt.h`), porque los .o no dependen de `rt_native.h`. También salió una vez CDRAM libre 10 KiB en la versión de siempre (combate 6), sin consecuencias visibles.

**18-12, prueba a 500 MHz (⚠️ no se aplicó; .61, banco de 4, `work/vita_run_1218_g500.txt`).** El usuario puso PSVshell a 500, pero el registro del juego leyó CPU 444 MHz las 79 veces (cada 10 s). La lógica tampoco cambió (10,2 ms) y la partida fue la misma. El juego solo sube a 444 si está por debajo (`prof.c`), no baja de 500. Lo más probable es que el perfil de PSVshell sea por aplicación y no esté guardado para la del banco (RIVRUN001). Para repetirla: con RIVRUN001 abierto, poner 500 en PSVshell y guardar su perfil.

**18-12, A/B de `var_get` nativo (⚠️ sin ganancia clara; medido en la .61, 444 MHz, banco de 4 con recortes, misma partida; `work/vita_run_1218_f{ok,new}.txt`) [CPU-bound].** Lógica de 10,1 a 10,0 ms por imagen, igual que el ruido entre pasadas (0,1 ms). Media de 47,1 a 48,1 img/s y mediana de 49,5 a 52,0. Ojo: la misma versión que el A/B anterior dio 9,8 ms entonces y 10,1 ahora, así que entre tandas de distinto momento hay ~0,3 ms de diferencia. Solo valen las comparaciones de la misma tanda. Se queda (exacto y sin coste), pero no cuenta como ganancia.

**18-12, atajo: `var_get` nativo para x, y y la variable 112 (🖥️ banco del PC: 72 de 72 posiciones iguales; ⬜ Vita sin medir).** `var_get` (3 % del perfil) salta por una tabla a una lectora por variable integrada. Contadas en el PC: la 0 (x) 27 %, la 1 (y) 25 % y la 112 18 %. Ghidra: x e y copian el `float` de la instancia (+0xA0, +0xA4) a `double`, y la 112 copia el entero global 0x6066780. Se hacen en nativo si la tabla apunta a esas lectoras: 25,6 millones nativas por 11,4 millones originales. Ojo: `var_get` se llama desde muchísimos objetos, así que la primera compilación tras tocarlo tarda ~40 min en el PC.

**18-12, A/B de `is_gameplay_room` + `gtxt` (✅ medido en la .61, 444 MHz, banco de 4 con recortes, misma partida; `work/vita_run_1218_e{ok,new}.txt`) [CPU-bound].** Frente a la versión con los tres atajos anteriores. Lógica de 10,3 a 9,8 ms por imagen (−5 %) y dibujo de 3,0 a 2,8. Media de 47,1 a 49,2 img/s y mediana de 49,0 a 53,5; partida igual (55,3 / 55,2 pasos/s). Suben los combates cargados: el 4 (40,5 → 47,6), el 8 (40,7 → 45,5) y el 9 (47,0 → 55,4). Casi todo será `is_gameplay_room`: `gtxt` apenas se llama en combate. Acumulado desde el 17-12 (cinco atajos): lógica de 11,0 a 9,8 ms.

**18-12, atajo: `gtxt` guardado por argumentos (🖥️ banco del PC: 112 de 112 posiciones iguales; 0 diferencias en 55 000 aciertos comparados con la original, `H2_GTXTCMP=1`; ⬜ Vita sin medir).** `string_replace_all` (1,4 % del perfil) sale casi todo de `gtxt` (texto traducido + 4 sustituciones de %1..%4 con `really_real`) y de `gtxt_init` (carga). El resultado solo depende de los argumentos y de los textos cargados: se guarda por argumentos (textos y números, hasta 5) y la tabla se vacía con `gtxt_init`/`gtxt_on_off`. En combate se llama menos de una vez por imagen (~450 cada 600), así que la ganancia en combate es pequeña; sirve más en menús y pantallas de resultados.

**18-12, sprites y DXT (respuesta, sin medir).** Las texturas van en RGBA (LZ4 solo en la tarjeta). DXT5/DXT1 no subiría las imágenes por segundo, porque en combate la GPU espera 0–1 ms. Sí daría memoria: la CDRAM baja a 8,4 MiB libres en el banco de 4, y DXT5 ocupa 1/4 (DXT1 1/8). Los luchadores cambian de color con una paleta calculada en la CPU sobre RGBA: comprimir primero fondos, efectos y menús, o pasar la paleta a un shader. Tarea de memoria (4.1), no de fps.

**18-12, atajo: `is_gameplay_room` guardado por sala (🖥️ banco del PC: 96 de 96 posiciones iguales; ⬜ Vita sin medir).** Perfil nuevo del banco en el PC, ya con los tres atajos: lo más caro del juego es `YYCompareVal` (5,2 %), y `is_gameplay_room` es su segundo cliente (~1,2 % del total). Ghidra muestra que la función solo lee una variable del motor (la sala, `var_get` de la id en 0x5faaff4) y la compara con 57 números. Se guarda el resultado de la original por valor de esa variable (0–1023): 686 841 respuestas guardadas por 8 llamadas a la original. Otros candidatos vistos: `ds_list_sort` por inserción con `YYCompareVal` (~0,5 %; los reales se comparan con tolerancia, así que hay que copiarla exacta), `string`/`string_replace_all` (1,6 y 1,5 %) y `var_get` (3 %).

**18-12, A/B de los tres atajos con el banco determinista (✅ medido en la .61, 444 MHz, banco de 4 con recortes; `work/vita_run_1218_d{ok,new}.txt`) [CPU-bound].** Misma partida en las dos versiones (289 de 289 líneas de posiciones y resúmenes iguales). Los atajos son `ds_map_find_next` nativo, textos constantes compartidos y reserva de arrays de 4. Lógica de 11,0 a 10,3 ms por imagen (−6 %) y dibujo de 3,2 a 3,0. Media de 46,2 a 48,6 img/s, mediana de 48,0 a 53,0, y partida de 54,9 a 55,3 pasos/s. El ruido entre dos pasadas iguales es de 0,1 ms de lógica y 0,6 img/s, así que la ganancia es real. Los combates que más suben son los cargados: el 4 (38,6 → 46,4) y el 9 (38,3 → 51,7).

**18-12, banco de la Vita determinista (✅ medido en la .61: dos pasadas del mismo VPK, 9 de 9 combates iguales y los resúmenes cada 60 pasos iguales; `work/vita_run_1218_par{1,2}.txt`).** La causa era la IA a medio ritmo. Alterna qué jugador piensa con la paridad de `rt_game_steps`, que contaba desde el arranque, así que la carga dejaba un número par o impar al empezar el combate. Ahora el contador vuelve a 0 al empezar cada demostración (`start_attract_mode`). La partida normal también cambia: la alternancia empieza igual en cada combate. Descartado antes con pruebas: el tiempo de cada imagen. En el PC, con hasta 40 ms de más al azar por imagen (`H2_LENTO=40`), 56 de 56 posiciones iguales. En la Vita, con 1 paso de partida por imagen y efectos fijos (`-DBANCO_FIJO`), seguía igual de mal. Nuevo en el registro del banco: `banco: combate N paso P resumen XXXXXXXX` cada 60 pasos (posiciones de los luchadores), para ver en qué paso se separan dos pasadas. Ruido entre dos pasadas iguales ya deterministas: lógica 10,0 y 10,1 ms, media 48,9 y 48,3 img/s. A partir de aquí los A/B comparan la misma partida. La idea de grabar y reproducir las entradas (como las repeticiones de Touhou) queda para cuando haga falta jugar partidas de personas.

**18-12, el banco de la Vita no repite el combate (✅ medido en la .61: dos pasadas del mismo VPK, `work/vita_run_1218_rep{1,2}.txt`).** 5 de 9 combates acaban en las mismas posiciones y 4 no (2, 4, 5 y 9). Cada combate tiene unas pocas variantes, que salen también en el A/B. La causa más probable son los recortes que dependen del tiempo de cada imagen (EFECTOS automático, TOPE de pasos por imagen). Ruido entre dos pasadas iguales: lógica 10,3 y 9,8 ms, media 48,2 img/s las dos. **El −5 % del A/B anterior (10,5 → 10,0) está dentro de ese ruido**: los tres atajos no tienen ganancia demostrada en la Vita. Para comparar con la misma partida hace falta un banco determinista (sin recortes automáticos, o con las pulsaciones grabadas y repetidas).

**18-12, A/B de los tres atajos exactos (✅ medido en la .61, 444 MHz, banco de 4 con recortes, una pasada por versión) [CPU-bound].** `ds_map_find_next` nativo, textos constantes compartidos y reserva de arrays de 4, frente a la versión de antes (`work/vita_run_1218_ab{ok,new}.txt`). Lógica de 10,5 a 10,0 ms por imagen (−5 %); dibujo de 3,2 a 3,0. Imágenes por segundo iguales dentro del ruido (media 47,7 → 47,8, mediana 50,5 → 50,0) y partida 55,3 → 55,5 pasos/s: lo ahorrado se va en esperar a la pantalla (5,4 → 5,7 ms). Posiciones del banco: 6 de 9 combates iguales entre las dos versiones; los combates 4, 6 y 7 se separan. En el PC la partida es idéntica, así que lo más probable es que el banco de la Vita no sea determinista con EFECTOS automático (depende del tiempo de cada imagen): pendiente de comprobar con dos pasadas de la misma versión. ⚠️ Las medidas anteriores de `vrun.sh` con nombres de VPK ya usados pudieron instalar VPK viejos: subía sin `--overwrite` y no se paraba si la subida fallaba (arreglado; también se borró un estado de transferencia a medias del agente).

**17-12, atajo: reserva de arrays de 4 (🖥️ banco del PC: 27 de 27 posiciones iguales a la referencia; ⬜ Vita sin medir).** `__with_sync` y `@@NewGMLArray@@` creaban un array de una fila de 4 con 3 pedidas de memoria, y al soltarlo hacían 3 liberaciones. `rt_array_release` guarda hasta 64 arrays así soltados y `array_new` los reutiliza: 99 % de aciertos (296 000 reusados por 3700 pedidos). Contador en el registro del PC («arrays de 4»).

**17-12, arnés del PC en ventana.** `window_set_fullscreen` siempre recibe 0 en el PC (la Vita no tiene pantalla completa); con `H2_COMPLETA=1` se respeta la opción. No se toca `profiles.ini` de Steam. La imagen del juego ya era de 960×540.

**17-12, fase 1 (pila en variables de C) medida antes de hacerla: rinde poco (🖥️ análisis del C traducido, `tools/h2/slots.py <dirección>`, con `W=16`).** YYC usa `esi` como base del marco. Si la dirección de un `RValue` se pasa a otra función, escapan sus 16 bytes. Con eso, los accesos a huecos del marco que se podrían pasar a variables de C son: `state_update` 15 %, `oPlayer_Other_10` 27 %, `scr_movement` 44 %. Es un 8–20 % de todos los accesos a memoria de esas funciones, y casi todos aciertan en L1. Estimación: 2–5 % de la lógica, con riesgo (manejadores de excepciones y la pila de GML leen el marco). Sin hacer; mejor la fase 3 (scripts calientes en C) o atajos concretos como los de hoy.

**17-12, dos arreglos globales (🖥️ en el PC; ⬜ sin medir en la Vita, que no respondía).** Commit 7f3bbcd.
- `ds_map_find_next` (`FN(5570620)` en `rt_engine.c`): la original busca la clave desde el principio en cada llamada (recorrer un mapa costaba n²). Recuerda la posición del último resultado si la clave es de texto (únicas en un mapa) y la comprueba. 400 000 llamadas comparadas con la original (`H2_NEXTCMP=1`): 0 distintas, 99 % de aciertos.
- Textos constantes compartidos (`rtn_554a750_slow`, `rt_native.c`): los `switch` de texto creaban, comparaban y soltaban un texto nuevo por caso (`get_ingame_sprite` decenas por llamada). Si el origen está en la imagen del `.exe`, se reutiliza un RefString con una referencia propia de la tabla, comprobando en cada acierto que el texto no haya cambiado (los literales están en `.data`). Banco del PC: 112 de 112 posiciones iguales, 3,4 millones de textos reutilizados por 3290 creados. El medidor de la Vita muestra «textos constantes N compartidos».
- VPK listos para el A/B: `work/tmp/ab_ok.vpk` (antes) y `ab_new.vpk` (con los dos), banco de 4 con `-DFONDO_BANCO -DIA_BANCO -DFX_BANCO=2` (`work/tmp/ab2.sh`). Medir con `work/tmp/all4.sh 1 ok new` tras subirlos.
- Mirado y descartado: el gestor de memoria de GameMaker (`559c640`/`559c800`) ya usa bolsas por tamaño y busca el dueño con búsqueda binaria. `ai_get_target` línea 15 (40 % del script) es el `with` sincronizado; un cuarto de esa línea es reservar y soltar el array de `__with_sync` (~0,5 % del total; sin hacer).

**17-12, Ghidra para leer los scripts (🖥️).** Ghidra 12.2 (`C:\Users\Andrey\Desktop\ghidra_12.2_PUBLIC`) con `tools/ghidra/DecompSome.java`: importa `work/roa.exe` sin el análisis completo y descompila solo una lista (`work/ghidra/lista.txt`, nombres de scripts, integradas y runtime en `nombres.txt`; proyecto en `work/ghidra/proj`, salida en `work/ghidra/out`). Límites subidos a 2 millones de instrucciones y 1 h por función: salen 11 de 13 scripts calientes; `state_update` y `oPlayer_Draw_0` siguen agotando la hora. `tools/ghidra/anota.py work/roa.exe <archivo.c>` pone el nombre de las variables (`self.`, `global.`, lecturas por id; la tabla de nombres está en el desplazamiento 0x5b9b1d8 del archivo) y los reales de 64 bits. Ojo: Ghidra suma sobre `int *`, así que `param_1[1] + 0x302c` es la variable 0xc0b (`has_helmet`).
- `get_sword_spr` (espada de Clairen): el 92 % de su tiempo está en las líneas 142–143, y solo con pieles personalizadas. Cada llamada crea textos («idle_sword», «dspecial_abyss_sword»…) y los busca con `ds_map_find_value` en el mapa de la piel; la búsqueda por texto del motor es cara (`f_5570620` 26 %, comparación lenta de `YYCompareVal` 27 %). Sin piel, el resultado depende solo de `argument0` (130 comparaciones). Idea global: `ds_map_find_value` con clave de texto, en nativo y con caché (1,2 % del juego en el PC, y es la base de esta función).

**17-12, hierba y burbujas, perfil del PC (🖥️ banco de 4, `H2_BANCO=1 H2_PROF=2500:999999`, 40 min, 14 combates, 600 000 muestras).** En el banco del PC casi no salen: hierba 512 muestras y burbujas 794 (0,2 % del total). Dentro de la hierba, las líneas más caras son la 312, 325 y 302 (30 %), y son lecturas y escrituras de variables y arrays con `__with_sync`: no hay un bucle ni una función que acelerar sola. Las burbujas se reparten igual (ninguna línea pasa del 6 %; `getOutOfGround` ~7 %). Pasarlas a nativo es reconstruir unas 420 líneas de GML desde el x86, sin nombres de variables (1 MB y 1,8 MB de C traducido), para 3 de 9 combates del banco de la Vita. Sin empezar: pendiente de decisión.

**17-12, recorte: ESCALA de resolución (⚠️ sin ganancia, deshecho) [CPU-bound].** Opción probada en el menú MODS (ORIGINAL, 3/4, 1/2): las superficies de 960×540 donde el juego pinta la escena, y en otra versión también la pantalla, se creaban más pequeñas y se ampliaban al presentar. Medido en la .61, 444 MHz, banco de 1 contra 1, una pasada por versión (`work/vita_run_1217_sc{0,1,2}.txt`): media 54,1 / 54,7 / 53,8 img/s, igual dentro del ruido. La razón está en el medidor: en los tramos cargados, con 1 o con 4 luchadores, la espera a la GPU (`pantalla`) es de 0–1 ms y la lógica de 13–25 ms; los tramos con 11,9 ms de `pantalla` son cargas y resultados, que esperan al refresco. Ya no hay nada de GPU que recortar en combate: transparencias y fondos en DXT1 tampoco darían. La versión con la pantalla escalada se cortó a medias (la Vita dejó de responder). Parche guardado en `work/parches/escala_1217.diff` (fuera del repo).

**17-12, luchadores y profundidad de campo (⚠️ sin ganancia, deshecho).** Dibujo del luchador (`oPlayer_Draw_0`, 1,4 ms por imagen con 4 en la Vita): en el PC, por línea de GML, la más cara (24 %) es la 940, el `draw_text` de la etiqueta de jugador sobre la cabeza (con 945–954, que la colocan); 328 y 446 son llamadas directas del motor. Recortarlo daría como mucho ~0,4 ms: no se hizo. `depth_of_five`/`depth_of_ten` Draw_0: quitarlos no cambia la partida (banco del PC: 18 posiciones iguales con y sin, `H2_DOF`), pero en la .61 (dentro de EFECTOS automático) no se notó: media 49,0 → 46,7 img/s, lógica 10,1 → 10,4 ms, ruido de una pasada (`work/vita_run_1217_dof2.txt`). Deshecho. Herramientas: `work/tmp/lnc2.py <C del evento> <líneas>` nombra integradas, scripts y textos por línea de GML.

**16-12, recorte: EFECTOS AUTOMÁTICO (✅ medido en la .61, 444 MHz, banco de 4, una pasada, con sin fondo lejano e IA a medio ritmo en las dos) [CPU-bound].** Tercer valor de la opción `EFECTOS` (idea del port de Touhou 10): los efectos de «reducidos» (humo, polvo, nubes, viento) se quitan solo mientras el combate va cargado (media móvil del tiempo entre imágenes por encima de 28 ms, unas 35 por segundo) y vuelven por debajo de 22 ms. Código en `tools/vita_run/port_opts.c`. Además, FONDO quita también el público animado del escenario de CEO (`CEO_crowd_anim_spr_Draw_72`, 0,86 ms en su escenario).
- Efectos quitados en 5750 de 36 711 pasos (16 %). **Media de 44,7 a 49,0 img/s por tramo** (mediana 48 → 53), partida 54,5 → 55,6 pasos/s, juego 16,4 → 15,4 ms por imagen; el peor combate (4) de 38,2 a 47,4 img/s. Con la IA a medio ritmo los combates no son idénticos: hay ruido entre combates.
- Registro: `work/vita_run_1216_fx2.txt`.

**16-12, recorte: IA a medio ritmo (✅ medido en la .61, 444 MHz, banco de 4, una pasada por versión, con «sin fondo lejano» en las dos) [CPU-bound].** Opción `IA` del menú MODS (ORIGINAL por defecto; 6.º número de `opciones.txt`; en el PC `H2_IA=1`). Código en `tools/rt_engine.c` (`FN(24042c0)`, `ai_update`). Cada máquina piensa un paso de partida sí y otro no, alternando por número de jugador. En los pasos sin pensar mantiene lo sostenido (direcciones, palanca, escudo) y suelta las 20 pulsaciones de un toque (`*_pressed`, `tap_jump_pressed`, sacadas de `ai_controls_reset` con `work/tmp/varids.py`). Las reglas no cambian; la máquina reacciona algo más despacio y sus contadores avanzan a la mitad (en el PC siguen peleando con normalidad; el primer combate dura algo más).
- **Lógica de 13,3 a 11,2 ms por imagen** (juego 18,6 → 16,4); partida de 53,0 a 54,5 pasos/s; media 43,5 → 44,7 img/s por tramo; el combate 8, el peor, de 45 a 53 pasos/s. Ojo: con la opción los combates no son iguales (la máquina juega distinto), así que parte de la diferencia por combate es ruido; la bajada de la lógica sí es clara.
- En partida real hay 1 jugador humano y 3 máquinas: ahí ganará unas tres cuartas partes de esto.
- Registros: `work/vita_run_1216_ia{0,1}.txt`.

## Lo hecho, en orden
1. **Traductor** x86 → C (`x86c.py`), arnés de PC (`tools/h2`) y capa de la Vita (`tools/vita_run`): arranca, menús, Práctica y combates de 4.
2. **06-12:** shaders del juego, texturas de 8 bits, `data.win` recortado, textos reutilizados (`rt_text.c`).
3. **07-12, madrugada:** dibujo en el núcleo 1 (`gfxq.c`), opciones del port (`port_opts.c`), funciones del motor en C (`rt_engine.c` + `engine_over.sh`, que las sustituye sin retraducir).
4. **07-12, mañana:**
   - Texturas en un paquete LZ4 (`texpack.py`) y zona fija de VRAM: antes se releían sin parar de la tarjeta.
   - Choques sin el árbol R del motor.
   - Colores de los luchadores por paleta en la CPU, no por píxel en la GPU.
   - vitaGL liberaba superficies en las que la GPU aún dibujaba: era la causa de los cierres al empezar partida (`vitagl.sh`).
5. **07-12, tarde: traductor más ligero.** `abi.py` averigua el convenio real de cada función. Las variables de GML van directas (`yyref`), sin estado de excepciones ni números de línea. GML con `-Os`, motor con `-O2`. `.text` de ARM: 62,9 MiB. La lógica de Práctica baja un 14 %.

6. **07-12, noche:** menú MODS con 30 fps fijos; fuera el rastreador de depuración, los `trace()` y la búsqueda de mandos; `cold.py`.

## Siguiente
0. **Comprobado el 07-12 (15:30):** `with (objeto)` y la comparación de textos en nativo (0 diferencias en 1,36 millones y 10 millones de llamadas) **no se notan en la Vita**: Práctica sigue con 8,1 ms de lógica. En un combate hay solo unas 20 000 llamadas a funciones por fotograma (`work/cuenta.sh`), así que quitar llamadas sueltas ya no rinde. Sospecha, sin demostrar: fallos de caché al recorrer mucho código distinto. Toca quitar trabajo entero (scripts que no hacen falta) o probar esa sospecha.
0b. **Hecho el 07-12 (16:00), scripts recortados en `rt_engine.c`:** rastreador de depuración de listas, mensajes `trace()` y búsqueda de mandos sin dueño (el juego añade un jugador al tocar cualquier mando libre; la Vita solo tiene el 0, así que no se busca si ya está en uso. Con varios mandos, en una PS TV, habría que quitarlo). Práctica: lógica de 8,1 a 7,7 ms, y de 14,7 a 13,5 en el tramo más cargado.
1. Mirar qué funciones del motor siguen arriba en un combate. Candidatas sin versión nativa: `f_554b070`, `f_554bc00` y `f_554be80` (leer y escribir `x`, `y`, `image_index`...), `f_554bc80`, `f_55442e0` y `f_55522e0`.
2. Menús: `draw` gasta 22–30 ms por dibujo.
3. 1 contra 1 con rival y modos de más de 10 personajes, sin medir. La RAM va justa: en un combate de 4 se usa toda, también la contigua.
4. ✔ `banco.txt` (Vita) y `H2_BANCO=1` (PC) repiten siempre los mismos combates (🖥️ 08-12; en la Vita, sin probar): el juego ponía la hora como semilla al empezar cada demo.
5. Sonido: oírlo (ver arriba). Sticks, L, R y △ sin probar. Red entre Vitas: al final del proyecto.

## Montar la otra PC
Hace falta: Windows con WSL, VitaSDK en `~/vitasdk` (gcc 15.2), vitaGL en `~/vitadeps/vitaGL` (commit `e1473ff`), Python 3 con NumPy y Pillow y, para el arnés de PC, MSYS2 MINGW32. Además, el juego de Steam (App 383980, build 18481652).

1. Clonar el repo: `git clone https://github.com/Botarguirix/RoAVita RivalsVita`
2. Copiar la carpeta `work/traspaso` de esta PC (USB o red local). **Lleva partes del juego: no subirla a ningún sitio ni compartirla.**
3. En WSL, desde la raíz del repo:
   `bash work/traspaso/montar.sh` (descomprime `work/` y `~/rv`, y evita que se recompile todo).
4. `bash tools/vita_run/vitagl.sh` y `bash tools/vita_run/build.sh`: en un par de minutos sale `~/rv/vita_run/rivals_run.vpk`.
5. Copiar los `.md` de `work/traspaso/memoria` a la carpeta de memoria de Claude de esa PC.
6. **Emparejar de nuevo el agente de la Vita** (lo hace el usuario): las claves no viajan en el paquete. `~/wsl-agent-rivals42.sh` debe apuntar a la configuración nueva. Solo la .42; la .41 es de otro proyecto.
7. Los scripts de `work/` llevan escrita la ruta `/mnt/c/Users/ikari/Documents/RoAVita/RivalsVita`: cambiarla si el repo está en otro sitio.

El arnés de PC no viaja (3,7 GB): `bash tools/h2/gen.sh` en WSL y `tools/h2/build.sh` en MSYS2 lo rehacen (25 min en el portátil).

## Costumbres que ahorran disgustos
- Cada función nativa nueva, comparada llamada a llamada con `orig_XXXX` en el PC: los fotogramas de Práctica no detectan fallos de choques.
- Cambio en el traductor: primero el arnés. No deben salir líneas `PILA:` ni `VARIABLES:` en `h2_log.txt`, y `hb.sh` tiene que decir IGUAL.
- `work/play.sh` instala, pulsa botones y captura; `work/ver.sh` resume el registro; `work/ln2.py <script> <línea>` dice qué llama una línea de GML; `work/bi.py` da la dirección de una función integrada.
- Para ver líneas de GML en el medidor, compilar ese archivo con `-DX86_LINES`.

**Vita3K (22-12).** Copia propia en `E:\Vita3k-rivals` (la de `E:\Vita3k` es de Touhou Luna Nights: no tocarla), firmware 3.74, datos en `fs\ux0\data\rivals` (carpeta de Steam + `work/vita_data`, `work/vita_tex` con `paginas.bin`/`paginas.rvz` de la consola, `work/vita_shdr`, `sonido.pak`). Hacen falta de la consola del usuario `ur0:data/libshacccg.suprx` (en `fs\ur0\data`) y la caché de shaders `ux0:data/rivals/shaders/v3` (sin ella Vita3K se cae al compilar uno de fragmento). Arrancar: `Vita3K.exe -r RIVRUN001`; instalar un VPK: `Vita3K.exe <vpk>`. El juego corre y dibuja (≈52 img/s en el PC); el registro sale en `fs\ux0\data\rivals\run.txt`. Solo para depurar: el rendimiento se mide en la Vita.
- Manejo sin tocar el escritorio: `python tools/v3k.py arranca | captura <png> | teclas start cross:150:3 ... | cierra` (teclas por PostMessage a la ventana del juego, capturas con PrintWindow; `V3K_CAPTURAS=<prefijo>` captura tras cada tecla). Visto el 22-12: título, PULSA START y menú principal; carga ≈ 80 s. Allí el menú principal sale en lista y no en cuadrícula como en la consola: falta ver por qué (¿opciones del juego distintas?).

### Vita3K rematado (22-12)
- Cada `v3k.py arranca` restaura `E:\Vita3k-rivals\estado_base` (home/, options.ini, opciones.txt, pomme.txt, mods.ini de la consola): estados separados, una prueba no ensucia la siguiente.
- La captura espera si la ventana no tiene área (minimizada) y la omite en vez de fallar.
- Recorrido probado (un arranque por modo, 80 s de carga): `cross cross cross` = demo → título → menú → Local; en la rejilla de Local se mueve con flechas (Versus, Historia | Abismo, Tutorial | Tether, Práctica). Historia (mapa), Abismo (Abismo infinito → selección), Tutorial (Básico → lista) y Práctica (selección) se ven bien. En la selección, círculo no sale: por eso se usa un arranque por modo. Abajo en el menú principal es «En línea» (modal «Mi región»): evitarlo.
- Vista de lista o rejilla del menú principal: es SELECT («activar noticias»), no es un fallo. «página … no cabe» solo sale en la demo de 4 jugadores (14 páginas) y la página entra al fotograma siguiente.

### Partidas en red y recorrido de modos (22-12)
- **Red (`tools/red.c`, `red_vita.c`):** cada copia ejecuta el Versus local entero y solo viajan los mandos por UDP (retardo de 3 pasos o más, reenvío y huella cada 60 pasos). Menú principal → «En línea»: Wi-Fi, Internet, Ad hoc (hasta la v45, en el menú MODS); el juego se relanza y espera en una sala. Solo emparejan VPK de la misma compilación. Partidas aparte en `home_red`. **Probado en PC y en dos Vita3K; en consolas, nada todavía.**
- Lo que separaba las dos copias: los turnos de botones de la selección usaban direcciones de memoria (`TI` y `but_hash` en `rt_engine.c`). En red van por identificador. Regla: nada que dependa de una dirección puede decidir qué se ejecuta.
- **Prueba en PC:** `bash tools/h2/red_pc.sh <nombre> <s> <pads1> <pads2> [%pérdida] [retardo]`; `EXTRA="H2_REDLOG=1 H2_TURBO=1"` escribe el estado por paso (`red_pasos.txt`) y quita el límite de velocidad. En dos Vita3K: `V3K=2` para la segunda copia (`E:\Vita3k-rivals2`) y `V3K_RED="wifi 2 27991 127.0.0.1:27992"`.
- **Jugar en directo en el PC:** `python tools/h2/jugar.py <nombre> abre`, luego botones (`a w:60 R:20 k2`), deja `captura.png`; varias copias a la vez. En combate se mueve con la palanca (`R L U D`); la cruceta es la burla.
- **El arnés usaba las partidas reales** de `%LOCALAPPDATA%\RivalsofAether`; ahora siempre una carpeta propia (`H2_HOME` o `<arranque>\home`).
- **Dos cierres arreglados:** (1) `atan2` con NaN: `57a2a20` pisaba el `ebp` de quien llama y el juego se cerraba (salió en Puertas Etéreas); (2) «Al azar» en la página de mapas personalizados vacía (`ss_custom_press`): error de GML; ahora entra en el mapa plantilla.
- **Pendiente:** en Vita3K los combates se ven mal (sin escenario ni luchadores, imagen sin borrar), también con la versión anterior y sin red; en la consola se ven bien. En Opciones → Sonido se lee «LB/RB» en vez de «L/R».


### Ad hoc: la consola tiene que volver al Wi-Fi (22-12)
- Si un programa entra en ad hoc y no lo apaga, la Vita se queda sin Wi-Fi y sin agente hasta reiniciarla a mano (pasó con SamuraiGunnVita). `vr_red_down()` (`red_vita.c`) lo apaga al cerrar el juego, al cancelar la sala, a los 90 s sin encontrar a nadie, al perder al otro jugador y antes de cualquier aviso. **Sin probar en consola.**
- No cubre un cierre forzado (botón PS, agente, fallo del programa): ahí no se ejecuta nuestro código. Por eso el ad hoc **solo se prueba con alguien junto a las consolas**.
- Subir el juego por el agente: 675 MB, a unos 250 KB/s con otras sesiones usando la red.

### Primera Vita real en red: .73 contra Vita3K (22-12, `work/r73_fin.txt`)
- VPK `ab_v39.vpk`, sin Rivals antes en esa consola. Título a 60 fps. Sylvanos (Vita3K) contra Ori (.73), cada uno con sus botones: menús, selección, combate, daño y una vida. Huellas iguales en las dos hasta el paso 14 399 (cada 60 pasos).
- Reproducir: `red.txt` en la Vita `wifi 2 27991 <IP del PC>:27992`; en el PC `V3K=2 V3K_RED="wifi 2 27992 <IP de la Vita>:27991"`.
- **Combate en red a 35–48 pasos/s con la CPU a 444 MHz [CPU-bound]:** lógica ~10,7 + dibujo ~6,3 + motor 2,4–10 ms. La espera de red media fue de 0–6 ms. No es comparable con los 60 de 1 contra 1 sin red (500 MHz, otros personajes): falta medir el mismo combate con y sin red.
- Al cerrar Vita3K, la .73 lo da por perdido a los 10 s y sigue sola. El aviso «CONEXION PERDIDA» sale arriba a la izquierda y **el recuadro de PSVshell lo tapa**: hay que moverlo.
- Agente: `call input.submit` no pide el turno de mando y se rechaza; usar `input submit <archivo>`.

### Velocidad en red: saltar dibujos en combate (22-12, `ab_v42.vpk`)
- **[CPU-bound]** El combate de la noria (Sylvanos-Ori) pide ~19,5 ms por paso a 444 MHz, y en red se dibujaban todos los pasos. Sin red, un combate más ligero (Fortaleza Gélida, ~16,5 ms) va a 60; no es el mismo combate, así que no mide el coste de la red.
- Ahora, en red y en sala de combate (`rt_gameplay()`), si la consola va atrasada se salta como mucho un dibujo de cada dos. La espera al otro no cuenta como atraso (`red_wait_ms`).
- **Fuera del combate NO se puede saltar:** los menús gastan azar al dibujar y las copias se separan (paso 360). En combate, 4 parejas en PC con copias que saltan a ritmos distintos (`H2_SALTA=n`, `EXTRA1`/`EXTRA2` en `red_pc.sh`): 0 diferencias en unos 60 000 pasos, menús incluidos.
- Dos Vita3K con v42: 57 pasos/s, huellas iguales hasta el paso 5999.
- **✅ Medido en la .73 contra Vita3K, 444 MHz (`work/r73_v42n.txt`):** la noria, mismos luchadores y golpes parecidos: de 35–48 a **57–59 pasos/s, con 32–40 imágenes/s**; huellas iguales hasta el paso 8399. Estuario Pantanoso: 57–59 pasos/s con 55–57 imágenes, iguales hasta el 14 399. Bajar el coste de la lógica (~10,7 ms por paso con Sylvanos y Ori) es lo que falta para 60 imágenes.
- ✅ El aviso de conexión perdida sale centrado bajo el reloj y se lee con PSVshell puesto.
- Agente: `fs upload` del mismo archivo al mismo sitio contesta «complete» sin volver a enviarlo; para `red.txt`, que el juego borra al leer, usar cada vez un nombre local nuevo.
- **✅ Dos Vitas reales por Wi-Fi (.73 y .76, 22-12 14:04, v42, `work/r7*_dosvitas.*`):** se encuentran solas (`wifi 2`, sin IP) y juegan un combate entero, Sylvanos contra Ori en Puerto Mercante, hasta la pantalla de resultados, igual en las dos. Huellas iguales hasta el paso 10 799; 56–59 pasos/s en combate; espera media al otro 0–1,3 ms (peor 663 ms, una vez). Mandos enviados por el agente: falta que alguien lo juegue a mano.
- **Si el agente deja de contestar pero la consola responde al ping, leer el error ENTERO** (tarda 90 s; con `timeout` corto o recortado no se ve). El 22-12 era «TLSV1_ALERT_UNKNOWN_CA»: la .73 y la .76 habían dejado de reconocer la identidad de este PC. Se arregla con `session pair` y OK en la consola, con la misma identidad. Quién o qué quitó el permiso no se sabe; los cortes de las 12:11 y 12:47 quizá fueran lo mismo.
- Ad hoc: sin usar todavía, por orden del usuario; esperar a que lo diga.

### Partidas en red de 3 y 4 consolas (22-12, `ab_v43.vpk`)
- El menú MODS pedía siempre 2. Ahora: Wi-Fi o ad hoc con 2, 3 o 4, e internet con 2. El número entra en la firma de los mensajes: una sala de 4 no se junta con una de 2, ni la v43 con la v42.
- 🖥️ PC (`tools/h2/red_varios.py`, cada copia salta dibujos distintos): 4 copias, 0 diferencias en 16 881 pasos registrados, con los cuatro en combate; 3 copias con 5 % de pérdida, 0 en 31 336; al cerrar una de 3, las otras dos siguen iguales hasta el final (35 734).
- Riesgo conocido: si una consola se va y a las demás no les ha llegado lo mismo de ella, pueden separarse. En la prueba no pasó; no hay reenvío que lo evite.
- Vita3K: la v43 arranca, el menú reinicia en modo red y la sala de 4 se queda esperando. Las capturas de Vita3K salían en blanco (ventana no visible); el texto del menú se comprobó dibujándolo en el PC.
- ✅ v43 en la .73 y la .76 (22-12 15:10, «wifi 2», `work/r7*_v43.txt`): se encuentran solas y pelean con huellas iguales hasta el paso 10 799. **[CPU-bound]** Con la hierba y las setas de Sylvanos crecidas en Puerto Mercante, la partida se queda en ~52 pasos/s con 26–27 imágenes/s: la lógica cuesta ~12,3 ms por paso a 444 MHz (antes ~10,7) y ya se salta un dibujo de cada dos, que es el tope. La .76, a 500 MHz, espera a la .73. No es por la v43: no toca la lógica del combate.
- **La v43 (y la v0.3.10) NO sirve para 3 ni 4:** en la .73, la .76 y Vita3K («wifi 3») el tercero no podía unirse en la selección. `d75710` (buscar mandos sin dueño) se saltaba en la Vita en cuanto el mando 0 tenía dueño; en el PC no se compilaba y por eso no se vio. Arreglado en la **v44**: en red tienen que tener dueño todos los de la partida. Se repite en el PC con `H2_UNMANDO=1 TURNO=1`, y sin `H2_UNMANDO` entran los cuatro (26 064 pasos registrados, 0 diferencias).
- ✅ **v44, 3 jugadores por Wi-Fi: .73 + .76 + Vita3K** (22-12 15:42, `work/r7*_v44_3j.*`): se encuentran solas; Sylvanos, Kragg y Orcane en combate a ~59 pasos/s (36–54 imágenes/s), huellas iguales. Al cerrar Vita3K, las dos Vitas se paran 10 s (`LOST_MS`) y siguen iguales entre ellas hasta el paso 13 199.
- **El emparejamiento está en el menú «En línea» del juego (22-12, v47), no en MODS.** Las casillas de Steam (Competitivo, Casual, Partida Amistosa) son ahora **Wi-Fi, Internet y Ad hoc**: piden cuántas consolas y reinician en la sala; hay una línea «Cómo se juega». En `rt_engine.c`: `online_text` cambia los textos 320–325 al leerlos (español o inglés según el texto original), `FN(df98e0)` recoge el botón (pantalla 3, botones 1–3; perfil, estadísticas y atrás no se tocan) y `FN(df0e00)` evita que el juego mande antes a elegir región. El panel es `vr_red_menu` (`red_vita.c`). Dentro de una partida en red los tres botones no hacen nada. 🖥️ Visto en el PC (español e inglés) y en Vita3K hasta la sala. ✅ **En la .73 y la .76 (22-12 18:05, por Wi-Fi):** emparejadas desde ese menú, «2 / 2», y los menús compartidos con huellas iguales hasta el paso 5 999; en esta prueba no se peleó. ✅ **22-12 20:15, con el VPK hecho por el conversor (con `frio.bin`):** emparejadas desde «En línea», combate Sylvanos–Kragg a 56–59 pasos/s (29–56 dibujos/s) y huellas iguales hasta el paso 7 199. Guion: `work/tmp/onl.sh`.
- ⬜ En consola: 4 jugadores, y 3 Vitas sin emulador. Con 4 luchadores el combate ya iba a ~49 img/s en una sola Vita, y en red manda la más lenta.

### Ad hoc en Vita3K y entrada directa a la selección (23-12, sin publicar; `work/tmp/ab_v51.vpk`)
- `RED_VERSION` pasa a RIVALS-RED-2: **no se empareja con la v0.4.x**; todas las consolas deben llevar la misma.
- Ad hoc: usaba sockets normales; ahora P2P (puerto 3658 + puerto virtual) y la lista de consolas se lee como tabla de 80 octetos. Sacado de cómo lo emula Vita3K: en la Vita real está sin confirmar.
- 🖥️ Dos Vita3K no pueden estar en ad hoc en el mismo PC: una va en ad hoc y la otra en Wi-Fi, unidas por `tools/adhoc_pc.py`. Combate de 2 con huellas iguales hasta el paso 7 199 (combate desde el 1 429); no se llegó a los resultados.
- 🖥️ Entrada directa (`red_auto` en `red.c`): todas llegan solas a la selección en el paso 505 con todos unidos. PC con 3 y 4 copias, Vita3K con 2.
- El aviso «ERES EL JUGADOR n» se movió bajo los personajes en la v51: compilado, sin mirar en pantalla.
- **Desincronización en el PC, combate de 3** (`work/auto_1223i`): en la copia 2 se quedaron mudos TODOS los mandos del paso ~5 536 hasta poco después del 9 055. Causa muy probable, leída en el ejecutable: el juego solo lee los mandos si `GetActiveWindow()` es su ventana (0x568e01a), y en el PC eso depende del foco. En la Vita es fijo (`imports_user32.c`), así que no le afecta. Arreglo escrito en `tools/h2/h2.c` (25-12), **sin compilar ni probar**: falta regenerar las importaciones (`gen_h2.py`), compilar el arnés y repetir `H2_AUTO=pelea` con 3 copias cuando el PC esté libre.
- Una prueba en Vita3K se cortó en el paso 842 porque una copia se paró más de 10 s; no se repitió en las dos siguientes. Probable: PC saturado. No lanzar dos emuladores mientras otros proyectos compilan.
- Falta: repetir Wi-Fi contra Wi-Fi con la v51.
