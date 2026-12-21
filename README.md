# Rivals of Aether PSVITA

**ULTRA IA VIBECODED!** · 100 % hecho con IA / 100 % AI-made

[Español](#español) · [English](#english)

---

## Español

Port experimental de **Rivals of Aether** para PlayStation Vita. El código del juego (x86 de 32 bits, compilado con GameMaker YYC) se traduce en el PC a C y se compila para la Vita, junto a una capa propia que sustituye a Windows y a Direct3D 11. No es un emulador ni usa YoYo Loader. Todo se genera a partir de **tu propia copia de Steam**.

**Estado: en desarrollo.** Los combates ya corren enteros en la consola, pero aún no se ha probado el juego completo con el mando. **No hay VPK para descargar**: los *releases* solo llevan las herramientas y los documentos, y cada uno genera su VPK con su propia copia. Title ID `RIVRUN001`. Ver [estado y roadmap](docs/ROADMAP.md).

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
| Juego entre Vitas (ad hoc, LAN, Internet) | ⬜ Al final del proyecto |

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
- El VPK que generan estas herramientas lleva código traducido de tu copia: **es solo para uso personal y no se puede compartir**.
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
- Para compilar: Windows con WSL, [VitaSDK](https://vitasdk.org) con vitaGL, MSYS2 y Python 3 con NumPy y Pillow.
- El juego pide los relojes 444/222 MHz al arrancar. Subirlos más con un plugin es decisión y riesgo tuyos: más calor y más desgaste de la batería.

### Compilar

Aún no hay un proceso de un solo comando. El port usa una copia propia de vitaGL (`tools/vita_run/vitagl.sh`). Los pasos del traductor están en [docs/TRADUCTOR.md](docs/TRADUCTOR.md); después, en WSL:

```bash
bash tools/build_all.sh 4        # traduce y compila el juego (la primera vez, unas 2 horas)
bash tools/vita_run/build.sh     # enlaza y crea el VPK personal
```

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
- [VitaSDK](https://vitasdk.org) y [vitaGL](https://github.com/Rinnegatamante/vitaGL) (Rinnegatamante).
- Análisis local del juego con [UndertaleModTool](https://github.com/UnderminersTeam/UndertaleModTool) (no se incluye nada de lo extraído).
- ShaRKBR33D y VitaShell, de sus respectivos autores.

---

## English

**ULTRA AI VIBECODED!** Experimental port of **Rivals of Aether** to PlayStation Vita. The game's code (32-bit x86, built with GameMaker YYC) is statically translated to C on a PC and compiled for the Vita, together with a custom layer that replaces Windows and Direct3D 11. It is not an emulator and does not use YoYo Loader. Everything is generated from **your own Steam copy**.

**Status: in development.** Fights already run in full on the console, but the whole game has not been played with the buttons yet. **There is no VPK to download**: releases only contain the tools and documents, and everyone builds their own VPK from their own copy. See the [roadmap](docs/ROADMAP.md) (Spanish).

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
| Vita-to-Vita play (ad hoc, LAN, Internet) | ⬜ At the end of the project |

The CPU is the bottleneck: the game logic is translated GameMaker code running on one core. Goals: a stable 30 fps with 4 fighters and 60 in 1 vs 1.

### 🤖 100 % vibecoded

**All the code, tools, tests and documentation in this repository were written by AI** (**Claude Opus 5.5**, through Claude Code). The user directs the project and tests on a real PS Vita. AI-generated code may contain bugs nobody reviewed line by line.

### ⚠️ Legal notice

- **This project does NOT condone, promote or facilitate piracy.** You need your **own legal Steam copy of Rivals of Aether**. Do not request or share game files here.
- The repository **does not include the game** (no original or translated code, graphics, music, text or `.exe`), only tools and documents.
- The VPK these tools produce contains code translated from your copy: **personal use only, never share it**.
- Rivals of Aether belongs to **Dan Fornace** and its respective rights holders. Non-profit fan project, not affiliated with them, Valve or Sony.

### Required Steam version

Steam App ID **383980**, version 2.1.9.1, build **18481652**; hashes in the Spanish table above. Code addresses are tied to that `.exe`: other builds will not work.

### Building and controls

There is no one-command build yet: see [docs/TRADUCTOR.md](docs/TRADUCTOR.md) (Spanish) and the commands above. The Vita appears to the game as an Xbox pad: ✕ ○ □ △ = A B X Y, L = LB, R = RB, START/SELECT = Start/Back. START, ✕, ○, □ and the D-pad have been checked on the console so far. **L + R + SELECT** opens the MODS menu (the game pauses): fps (60, fixed 30, automatic), effects (all, reduced, automatic), half-rate HUD, no far background, half-rate CPU players, counter. Every cut can be set back to original and none changes the rules, damage or controls.
