# Rivals of Aether PSVITA

**ULTRA IA VIBECODED!** · 100 % hecho con IA / 100 % AI-made

[Español](#español) · [English](#english)

---

## Español

Port experimental de **Rivals of Aether** para PlayStation Vita. El código del juego (x86 de 32 bits, compilado con GameMaker YYC) se traduce en el PC a C y se compila para la Vita, junto a una capa propia que sustituye a Windows y a Direct3D 11. No es un emulador ni usa YoYo Loader. Todo se genera a partir de **tu propia copia de Steam**.

**Estado: en desarrollo.** Los combates ya corren enteros en la consola, pero aún no se ha probado el juego completo con el mando. Hacen falta tus propios archivos de Steam: con el [conversor de PC](#crear-tu-vpk-conversor) (doble clic en `CONVERTIR.bat`) o, de forma experimental, con el [VPK que se convierte solo](#vpk-que-se-convierte-solo-experimental-desde-la-v060). Title ID `RIVRUN001`. Ver [estado y roadmap](docs/ROADMAP.md).

### Versión publicada: v0.6.3 (28-12-2026)

En [Releases](https://github.com/Botarguirix/RoAVita/releases/tag/v0.6.3) hay dos cosas:

| Archivo | Qué es | Lleva |
|---|---|---|
| `RivalsVita-v0.6.3.vpk` (público) | [Se convierte solo](#vpk-que-se-convierte-solo-experimental-desde-la-v060) en la consola | Nuestra capa, fuentes y arte del icono y la LiveArea; nada del código ni de los datos del juego |
| `RivalsConversor.exe` | [Crea tu VPK personal](#rivalsconversorexe-conversor-rápido-de-windows-experimental) en el PC | El programa; la VPK que crea lleva código y archivos de tu juego: **no la compartas** |

Versión admitida: Steam 2.1.9.1 (build 18481652).
`RivalsofAether.exe` SHA-256 `920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8`
`data.win` SHA-256 `2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751`

Visto en una PCH-1001 con esta versión (juego creado en el PC): la carga inicial baja de unos 250 a 140 s y los combates de 4 mejoran apenas un 5 %; siguen lejos de 60 fps. ✅ El VPK público de la v0.6.3 convierte en la consola en 9 min 49 s y el juego resultante rinde igual que el creado en el PC. Las imágenes propias para la LiveArea aún no se pueden poner.

### Estado (20-12-2026, visto en una PS Vita PCH-1101 a 444 MHz)

| Parte | Estado |
|---|---|
| Arranque | ✅ Unos 2 minutos hasta el título |
| Pantalla de título | ✅ 60 fps |
| Menús y mapa de historia | ✅ 60 fps |
| Selección de personaje y de escenario | 🔶 33–37 y 44 fps |
| Partida de Práctica | 🔶 Se juega con los botones: la partida va a 60 pasos por segundo, 57–62 fps |
| Combate de 1 contra 1 (máquina contra máquina) | 🔶 Unos 54 fps de media; la mitad del tiempo, 60 |
| Combate de 4 luchadores (máquina contra máquina) | 🔶 42–55 fps según el escenario, con la partida al 93 % de su velocidad (con los recortes del menú MODS) |
| Sonido y música | 🔶 Reproductor propio: suena en la consola sin cortes y gasta menos de 1 ms por imagen; falta que lo escuche una persona |
| Modos de juego (versus, historia, Abyss, tutoriales) | ⬜ Sin probar |
| Juego en línea y Workshop de Steam | Fuera del proyecto |
| Partida entre Vitas | 🔶 Wi-Fi, en la misma red: combates enteros entre dos consolas, y 3 jugadores (el tercero en un emulador). Desde el menú **En línea** del juego: Wi-Fi y el mismo número de consolas en todas; el juego se reinicia, las encuentra y (desde la v0.5.0, visto solo en emulador) entráis directos a elegir personaje. Ad hoc: jugado solo en el emulador Vita3K. Internet: escrito, sin probar |

El cuello de botella es la CPU: la lógica del juego es GameMaker traducido y va en un solo núcleo. Metas: 30 fps estables con 4 luchadores y 60 en 1 contra 1.

### 🤖 Proyecto 100 % "vibecoded"

**Todo el código, las herramientas, las pruebas y la documentación de este repositorio los escribió una IA.** El usuario dirige el proyecto y prueba en una PS Vita real.

| Modelo de IA | Uso |
|---|---|
| **Claude Opus 5.5** (Anthropic) | Traductor, capa nativa, depuración en la Vita, optimización y documentación |

Herramienta: **Claude Code** (app de escritorio). El código generado por IA puede tener errores que nadie ha revisado línea a línea.

### ⚠️ Aviso legal

- **Este proyecto NO apoya, promueve ni facilita la piratería.** Necesitas tu **propia copia legal de Rivals of Aether comprada en Steam**. Aquí no hay enlaces a copias no autorizadas; no pidas ni compartas archivos del juego en este repositorio.
- El repositorio **no incluye el juego**: ni código original o traducido, ni gráficos, ni música, ni textos, ni el `.exe`. Solo hay herramientas y documentos.
- El icono y la LiveArea del VPK publicado llevan arte del juego, que es de sus titulares.
- El VPK que genera el conversor de PC lleva código traducido de tu copia: **es solo para uso personal y no se puede compartir**.
- Rivals of Aether es propiedad de **Dan Fornace** y sus respectivos titulares. Este es un proyecto de fans sin ánimo de lucro, sin relación con ellos, con Valve ni con Sony.

### Versión de Steam necesaria

| | |
|---|---|
| Juego | **Rivals of Aether** (Steam, App ID **383980**), versión 2.1.9.1 |
| Build probada | **18481652** |
| `RivalsofAether.exe` | 100 625 408 bytes · SHA-256 `920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8` |
| `data.win` | 99 038 514 bytes · SHA-256 `2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751` |

Las direcciones del código están fijadas para ese `.exe`: con otra build no funcionará.

### Cómo funciona

1. **Traductor** (`tools/x86c.py`, `funcs.py`, `x86all.py`): convierte el `.exe` entero en C; unos 101 MiB de código ARM.
2. **Runtime nativo** (`tools/rt_native.c`): las funciones de GameMaker más usadas, reescritas a mano en C.
3. **Arnés de PC** (`tools/h2/`): ejecuta el juego traducido en Windows para comprobar cada cambio antes de llevarlo a la consola.
4. **Capa de la Vita** (`tools/vita_run/`): archivos, memoria, hilos, ventana y mando de Windows, y Direct3D 11 sobre vitaGL.
5. **Datos**: `texconv.py` pasa las texturas a 8 bits con paleta y `texpack.py` las junta comprimidas, `shdrconv.py` extrae los shaders, `datacut.py` recorta `data.win`, `vitabot.py` pone los botones de la Vita en los avisos y `fontcut.py` la fuente japonesa, para que todo quepa en la memoria de la Vita.

### Requisitos

- PS Vita con **HENkaku / h-encore / Enso** y **VitaShell**. Solo se ha probado en una PCH-1101 con firmware 3.65.
- **`ur0:data/libshacccg.suprx`** (compilador de shaders de vitaGL), extraído con **ShaRKBR33D** en la propia consola.
- Plugins **DMR** y **CapUnlocker**, y unos 600 MB libres en `ux0:`.
- En el PC: Windows 10 u 11 de 64 bits, 8 GB de RAM y 6 GB libres en el disco. Lo demás lo prepara el conversor.
- El juego pide los relojes 444/222 MHz al arrancar. Subirlos más con un plugin es decisión y riesgo tuyos: más calor y más desgaste de la batería.

### RivalsConversor.exe: conversor rápido de Windows (experimental)

Un solo archivo de 5 MB, sin Python ni compiladores, en [Releases](https://github.com/Botarguirix/RoAVita/releases). Doble clic: busca tu copia de Steam (o arrastra la carpeta del juego encima del programa) y en alrededor de un minuto deja `Rivals para la Vita` con `RivalsVita.vpk`, la carpeta `data` para `ux0:` y un `LEEME.txt`. No descarga ni envía nada. ⚠️ **El ejecutable que crea solo se ha visto en el emulador Vita3K, sin confirmar en una PS Vita.** El que sí se ha visto en consola es el de `CONVERTIR.bat`. Se compila con `tools/directo/conversor_pc.sh`.

### VPK que se convierte solo (experimental, desde la v0.6.0)

Sin PC para convertir: la propia consola traduce el juego. ⚠️ **Hace falta la v0.6.2 o posterior: con la v0.6.0 y la v0.6.1 el juego no llega a abrir en una PS Vita real.** Visto en una PCH-1101: la conversión termina en 7 min 32 s (v0.6.1), y el juego arranca, llega al menú y juega un combate de 4 (v0.6.2). El primer arranque tarda más de 2 minutos y los combates de 4 van más lentos que con el conversor completo de PC.

1. Descarga `RivalsVita-v0.6.3.vpk` de [Releases](https://github.com/Botarguirix/RoAVita/releases) e instálalo con VitaShell. Lleva el mismo Title ID que el VPK del conversor: lo sustituye.
2. Copia **todo el contenido** de tu carpeta `Rivals of Aether` de Steam a `ux0:data/rivals/`. Deja alrededor de 1 GB libre en total.
3. Enchufa la consola y abre el juego. Comprueba los archivos, traduce el código y convierte texturas y sonidos. Se puede parar con ○ y sigue por donde iba.

El VPK lleva nuestra capa, las fuentes y el arte del icono y la LiveArea; no lleva código ni datos del juego. Lo que se crea en tu consola sí sale de tu copia: no lo compartas.

### Crear tu VPK (conversor)

1. Descarga este repositorio (**Code → Download ZIP**) y descomprímelo en una carpeta de ruta corta, por ejemplo `C:\RivalsVita`.
2. Doble clic en **`CONVERTIR.bat`**. Si faltan herramientas (Python, VitaSDK, objdump; unos 100 MB), dice de dónde salen y pregunta antes de bajarlas. Van en `work\herramientas`: no se instala nada en Windows.
3. Busca tu copia en Steam y comprueba que es la versión admitida; si no la encuentra, te pide la carpeta.
4. Espera. Lo más largo es compilar el código del juego: **unas 3 horas en total con 6 procesos a la vez**, y más en un PC modesto. Se puede cerrar y volver a abrir: sigue por donde iba.
5. Todo queda en `work\para_la_vita`: `rivals_run.vpk`, la carpeta `data` para `ux0:` y un `LEEME.txt` con los pasos en la consola.

El conversor no descarga el juego ni envía nada. Si algo falla, el registro completo está en `work\conv\convertir.log`. Para jugar en red, todas las consolas necesitan un VPK hecho con la misma versión del conversor.

Cómo funciona cada paso y cómo se compila para desarrollar: [docs/TRADUCTOR.md](docs/TRADUCTOR.md).

### Controles

La Vita se presenta al juego como un mando de Xbox; se pueden reasignar en el menú del propio juego.

| Vita | Mando de Xbox |
|---|---|
| ✕ ○ □ △ | A B X Y |
| L / R | LB / RB (esquivar y bloquear) |
| START / SELECT | Start / Back |
| Cruceta y sticks | Igual |

Comprobados en la consola: START, ✕, ○, △, la cruceta, los dos sticks, y L y R (esquiva con dirección, bloqueo sin ella). LT y RT hacían lo mismo por defecto, así que no se pierde ninguna acción. Los avisos del juego muestran ✕ ○ □ △, L, R, START y SELECT.

**Menú MODS: L + R + SELECT** durante el juego (en pausa mientras está abierto; START + SELECT queda libre). Cruceta para elegir y cambiar, ○ o L + R + SELECT para cerrar. Los cambios se aplican al momento y se guardan en la tarjeta. Cada recorte se puede volver a «original»; ninguno cambia las reglas, el daño ni los controles.

| Opción | Valores |
|---|---|
| Imágenes | 60 · 30 fijos (imagen más estable) · automático (60, y baja a 30 o 20 solo si va lento). La partida siempre se calcula a 60 pasos por segundo |
| Efectos | todos · reducidos (sin humo, polvo ni nubes) · automático (los quita solo mientras el combate va cargado) |
| Marcador | original · a medio ritmo (el marcador se redibuja una imagen sí y otra no) |
| Fondo | original · sin fondo lejano (cielo y fondos animados del escenario en negro) |
| IA | original · a medio ritmo (cada máquina piensa una imagen sí y otra no) |
| Rendimiento | sí · no |

### Documentación

- [Roadmap, estado y medidas](docs/ROADMAP.md)
- [Traductor x86 → C](docs/TRADUCTOR.md) · [Runtime nativo](docs/RUNTIME_NATIVO.md)
- [Viabilidad inicial](docs/VIABILIDAD.md) · [Recursos](docs/RECURSOS.md)

### Créditos

- Juego original: **Dan Fornace** y su equipo.
- [VitaSDK](https://vitasdk.org) y [vitaGL](https://github.com/Rinnegatamante/vitaGL) (Rinnegatamante). Aquí va una copia modificada de vitaGL, con su licencia LGPL-3.0 y sus cambios, en `tools/third_party/vitaGL`.
- `stb_truetype` (Sean Barrett) y 15 fuentes con licencia OFL 1.1, cada una con la suya. Las tablas de Direct3D salen de las cabeceras de MinGW-w64.
- El conversor baja, si faltan y con permiso: Python (nuget.org), NumPy, Pillow, lz4 y zstandard (pypi.org), VitaSDK (GitHub) y binutils (MSYS2).
- Análisis local del juego con [UndertaleModTool](https://github.com/UnderminersTeam/UndertaleModTool) (no se incluye nada de lo extraído).
- ShaRKBR33D y VitaShell, de sus respectivos autores.

---

## English

**ULTRA AI VIBECODED!** Experimental port of **Rivals of Aether** to PlayStation Vita. The game's code (32-bit x86, built with GameMaker YYC) is statically translated to C on a PC and compiled for the Vita, together with a custom layer that replaces Windows and Direct3D 11. It is not an emulator and does not use YoYo Loader. Everything is generated from **your own Steam copy**.

**Status: in development.** Fights already run in full on the console, but the whole game has not been played with the buttons yet. You need your own Steam files, either with the PC converter (double-click `CONVERTIR.bat`) or, experimentally, with the self-converting VPK below. See the [roadmap](docs/ROADMAP.md) (Spanish).

### Published version: v0.6.3 (28 Dec 2026)

In [Releases](https://github.com/Botarguirix/RoAVita/releases/tag/v0.6.3) there are two files:

| File | What it is | Contains |
|---|---|---|
| `RivalsVita-v0.6.3.vpk` (public) | Converts your game on the console | Our layer, fonts, icon and LiveArea artwork; no game code or data |
| `RivalsConversor.exe` | Builds your personal VPK on the PC | The program; the VPK it builds contains your game code and files: **do not share it** |

Supported version: Steam 2.1.9.1 (build 18481652).
`RivalsofAether.exe` SHA-256 `920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8`
`data.win` SHA-256 `2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751`

Seen on a PCH-1001 with this version (game built on PC): first load went from about 250 to 140 s; 4-player matches improve only about 5% and remain far from 60 fps. ✅ The v0.6.3 public VPK converts on the console in 9 min 49 s and the result performs the same as the PC-built game. Custom LiveArea images are not supported yet.

### Status (2026-12-20, seen on a real PCH-1101 at 444 MHz)

| Part | Status |
|---|---|
| Boot | ✅ About 2 minutes to the title screen |
| Title screen | ✅ 60 fps |
| Menus and story map | ✅ 60 fps |
| Character and stage select | 🔶 33–37 and 44 fps |
| Practice match | 🔶 Playable with the buttons: the game runs at 60 steps per second, 57–62 fps |
| 1-vs-1 fight (CPU vs CPU) | 🔶 About 54 fps on average; 60 half of the time |
| 4-fighter fight (CPU vs CPU) | 🔶 42–55 fps depending on the stage, with the game at 93 % of its speed (with the MODS menu cuts) |
| Sound and music | 🔶 Own player: plays on the console without gaps and costs under 1 ms per frame; not yet heard by a person |
| Game modes (versus, story, Abyss, tutorials) | ⬜ Not tested |
| Steam online play and Workshop | Out of scope |
| Vita-to-Vita play | 🔶 Wi-Fi, on the same network: whole fights between two consoles, and 3 players (third one on an emulator). From the game's **Online** menu: pick Wi-Fi and the same number of consoles on all of them; the game restarts, finds the others, then go to Local → Versus. Ad hoc and Internet are written but not tested |

The CPU is the bottleneck: the game logic is translated GameMaker code running on one core. Goals: a stable 30 fps with 4 fighters and 60 in 1 vs 1.

### 🤖 100 % vibecoded

**All the code, tools, tests and documentation in this repository were written by AI** (**Claude Opus 5.5**, through Claude Code). The user directs the project and tests on a real PS Vita. AI-generated code may contain bugs nobody reviewed line by line.

### ⚠️ Legal notice

- **This project does NOT condone, promote or facilitate piracy.** You need your **own legal Steam copy of Rivals of Aether**. Do not request or share game files here.
- The repository **does not include the game** (no original or translated code, graphics, music, text or `.exe`), only tools and documents.
- The published VPK's icon and LiveArea use game artwork, which belongs to its rights holders.
- The VPK built by the PC converter contains code translated from your copy: **personal use only, never share it**.
- Rivals of Aether belongs to **Dan Fornace** and its respective rights holders. Non-profit fan project, not affiliated with them, Valve or Sony.

### Required Steam version

Steam App ID **383980**, version 2.1.9.1, build **18481652**; hashes in the Spanish table above. Code addresses are tied to that `.exe`: other builds will not work.

### RivalsConversor.exe: fast Windows converter (experimental)

A single 5 MB file from [Releases](https://github.com/Botarguirix/RoAVita/releases), no Python or compilers. Double-click it: it finds your Steam copy (or drop the game folder on it) and in about a minute writes `RivalsVita.vpk`, the `data` folder for `ux0:` and a `LEEME.txt` (Spanish and English). It downloads and sends nothing. ⚠️ **The game it builds has only been seen in the Vita3K emulator, not confirmed on a PS Vita.** The one seen on a console comes from `CONVERTIR.bat`.

### Self-converting VPK (experimental, since v0.6.0)

⚠️ **You need v0.6.2 or later: with v0.6.0 and v0.6.1 the game does not start on a real PS Vita.** Seen on a PCH-1101: the conversion finishes in 7 min 32 s (v0.6.1), and the game boots, reaches the menu and plays a 4-player match (v0.6.2). Booting takes over 2 minutes, and 4-player matches run slower than with the full PC converter.

No PC conversion: the console translates the game itself.

1. Download `RivalsVita-v0.6.3.vpk` from [Releases](https://github.com/Botarguirix/RoAVita/releases) and install it with VitaShell. It uses the same Title ID as the converter's VPK and replaces it.
2. Copy **everything inside** your Steam `Rivals of Aether` folder to `ux0:data/rivals/`. Allow about 1 GB in total.
3. Plug the console in and open the game. It checks the files, translates the code and converts textures and sounds. ○ stops it; it continues where it was next time.

The VPK contains our own layer, the fonts and the icon/LiveArea artwork, but none of the game's code or data. What it creates on your console does come from your copy: do not share it.

### Build your VPK (converter)

Windows 10/11 64-bit, 8 GB of RAM and 6 GB of free disk space.

1. Download this repository (**Code → Download ZIP**) and unzip it into a short path such as `C:\RivalsVita`.
2. Double-click **`CONVERTIR.bat`**. If tools are missing (Python, VitaSDK, objdump; about 100 MB) it says where they come from and asks before downloading. They stay in `work\herramientas`; nothing is installed in Windows.
3. It finds your Steam copy and checks its version.
4. Wait: compiling the game's code is the long part, **about 3 hours in total with 6 parallel processes**, longer on a modest PC. You can close it and open it again: it continues where it was.
5. The result is in `work\para_la_vita`: `rivals_run.vpk`, the `data` folder for `ux0:` and `LEEME.txt` with the steps on the console.

The converter does not download the game or send anything. Messages are in Spanish; the full log is `work\conv\convertir.log`. For network play every console needs a VPK made with the same converter version.

### Controls

The Vita appears to the game as an Xbox pad: ✕ ○ □ △ = A B X Y, L = LB, R = RB, START/SELECT = Start/Back. START, ✕, ○, □ and the D-pad have been checked on the console so far. **L + R + SELECT** opens the MODS menu (the game pauses): fps (60, fixed 30, automatic), effects (all, reduced, automatic), half-rate HUD, no far background, half-rate CPU players, counter. Every cut can be set back to original and none changes the rules, damage or controls.
