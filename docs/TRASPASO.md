# Traspaso a otra PC (07-12-2026)

Para seguir el port en otra PC sin repetir la compilación (casi 2 h en el portátil). En la sesión nueva de Claude, abrir la carpeta del repo y decir: **«lee docs/TRASPASO.md y sigue»**.

## Dónde estamos (07-12, 19:30; visto en la .42, PCH-1101, 444 MHz)

| Prueba | Resultado |
|---|---|
| Título | 60 fps |
| Práctica sin rival | 60 pasos por segundo, 43–59 imágenes; en «30 fijos», 60 y 30 |
| Combate de 4, versión estable (`all_o3`) | 38–46 pasos por segundo con 1 dibujo de cada 2 |
| Combate de 4, con 66 archivos tratados por `cold.py` | 43–59 pasos (una sola prueba, otro combate) |
| Menús y selección | 34–38 pasos, 17–19 imágenes |

**Meta actual del usuario: combates de 4 a 30 fps estables y velocidad normal** (2 pasos y 1 dibujo en 33 ms; la versión estable gasta 44–49). Después, 60. Menú **MODS** con SELECT + START: FPS 60, 30 fijos o automático; efectos; contador.

## ⚠️ Lo primero al retomar: la versión `all_o4`
`cold.py` aparta los bloques que nunca se ejecutan (83 % del juego), según la cobertura de 919 golpes y Práctica en el PC. En los 66 archivos de prueba, cada luchador bajó un 10–15 %. **Aplicado a 1836 archivos (`all_o4`), el combate fue mucho peor en la Vita (46–151 ms por imagen) y no sé por qué.** Lo que se sabe:
- Todos los scripts salen unas 3 veces más lentos por igual, y empeora durante el combate. El título va bien.
- No es falta de memoria. El código crece 7 MB (motor y GML con `-O2` en vez de `-Os`).
- En dos de las tres pruebas algo puso la GPU a 111 MHz durante la partida (¿perfil `main` de PSVshell, o alguien con la consola?), y en la última el juego entró solo en los menús. Las medidas no son de fiar: **mirar las líneas `relojes:` del registro y repetir sin tocar la consola.**
- Falta saber si cada luchador tarda más o si se calcula varias veces por paso (`NetworkAdvanceFrame`): `work/tmp/ex.py` añade cronómetros con número de llamadas.

Para probarla: `O_DIR=~/rv/all_o4 bash tools/vita_run/build.sh`. Alternativas: compilar lo frío con `-Os`, o tratar solo los scripts de combate. Por defecto se usa `all_o3`.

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
4. Que `banco.txt` repita siempre el mismo combate (aún no lo consigue).
5. Sonido, sticks, L, R y △ sin probar. Red entre Vitas: al final del proyecto.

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
