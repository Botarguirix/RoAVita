# Rivals of Aether → PS Vita · Viabilidad (30-11-2026)

Leyenda: ✅ visto en la consola · 🖥️ medido en PC · ⚠️ estimación sin confirmar.
Nada de este documento se ha probado todavía en la Vita.

## Copia analizada (Steam, legal)
- App 383980, buildid 18481652, instalada en `C:\Program Files (x86)\Steam\steamapps\common\Rivals of Aether`.
- `RivalsofAether.exe` SHA-256 `920E149D3BB6ACC0C2148E8814AF0DE2653952E95B4F03BD6B576ADFFF8D37D8`.
- `data.win` SHA-256 `2D01E1DB5D273AEBE77D5067399C2B452A0BFAB76D2099D92361C3CAC3552751`.
- El `.exe` no tiene sección `.bind` (no lleva SteamStub): no hay DRM que tocar.

## Medido en el PC 🖥️
| Dato | Valor |
|---|---|
| Motor | Runtime de **GameMaker Studio 2** (bytecode 17, Direct3D 11; el juego nació en GMS1 y se migró), **YYC** (`data.win` sin `CODE`/`VARI`/`FUNC`) |
| Lógica | PE x86 de 32 bits, `.text` **83,7 MiB** (Momodora: 7,8 MiB), 6128 nombres `gml_*`, tabla `.reloc` de 3,5 MiB |
| Recursos | 418 objetos, 122 salas, 5145 sprites, 3922 scripts, 1061 sonidos, 6 fuentes, 14 shaders (GLSL ES) |
| Resolución | 960×540 (87 salas con vista 960×540): encaja casi exacta en 960×544 |
| Texturas | 98 páginas (52 de 2048×2048), **1099 MiB en RGBA** |
| Audio | 9,8 MiB incrustado + 4 `audiogroup*.dat` (~128 MB) + 149 OGG + vídeo `rivals_intro_h264.mp4` |
| Por sala | máx. 295 instancias colocadas, sin tiles |
| Extensiones | Steamworks (78 funciones), GMSched, catch_error_mini, execute_shell, gamepad_force_focus, Rivals_Scripting (Workshop), MP_Steam_Custom |

## Qué significa
- **UndertaleModTool** sirve para los recursos (sprites, salas, sonidos, shaders), **no para la lógica**.
- La lógica solo existe como x86 → única ruta 1:1: **recompilación estática x86 → C → ARM** (la de Momodora, 11× más grande).
- Fuera de alcance: juego online, Workshop y Steam (logros, etc.). Se sustituyen por stubs.

## Riesgos con números ⚠️
| Recurso | Riesgo |
|---|---|
| **CPU** [CPU-bound] | El YYC de GMS1 ya es pesado en PC; traducido y en un Cortex-A9 a 500 MHz puede no llegar a 16,7 ms con 4 personajes. Es el riesgo principal |
| **RAM** [RAM-bound] | Medido en Zetterburn: el código ARM ocupa ×1,14 lo que ocupaba el x86, así que ~92 MiB para todo el juego ⚠️ (ver `TRADUCTOR.md`). Queda margen para el heap y el audio dentro de 381 MiB |
| **VRAM** [VMEM-bound] | 1099 MiB RGBA no caben en 112 MiB: comprimir (DXT5 = 1/4) y cargar por combate (personajes + escenario + HUD) |
| Ancho de banda | Bajo: 2D, 960×544, pocos shaders |

## Ruta de render: vitaGL
- El original dibuja sprites 2D por lotes (Direct3D 11 en Windows) y trae los shaders en GLSL ES: vitaGL los compila con `libshacccg.suprx` y los cachea (`HAVE_SHADER_CACHE`).
- Ya llevó Valdis (GameMaker 1.x) a 60 fps en la consola ✅.
- vkvita no aplica: el origen no es Vulkan ni SDL3 GPU (y es GPL-3.0).
- sceGxm nativo solo si las mediciones muestran que vitaGL no cabe en el frame.

## Plan
1. **Prueba de concepto (decide si se sigue):** traducir el código de un personaje y el bucle de un combate y medir en la Vita los ms por paso y el inflado del código.
2. Si sale viable: traductor completo, capa nativa para las 247 importaciones de Windows (D3D11 sobre vitaGL, entrada, archivos, hilos), audio y paquete de texturas comprimidas.
3. 60 fps bloqueados (ritmo original del juego; un juego de lucha no admite 30).

El código traducido deriva del juego: queda en `work/` y no entra en el repositorio ni en un VPK público.

## Importaciones de Windows 🖥️
247 funciones: KERNEL32 123, USER32 64, WS2_32 25 (red: fuera), WININET 10 (fuera), D3D11/DXGI (se dibuja con interfaces COM, por vtable), WINMM 3, y unas pocas más.
El audio no aparece importado: el runtime lleva una capa tipo OpenAL interna (cadena `OpenAL`) cuya salida se carga en tiempo de ejecución. XInput (`xinput1_3.dll`) también se carga con `LoadLibrary`. En la Vita se sustituyen la salida de audio por `sceAudioOut` y XInput por `sceCtrl`.

## CPU: medida del original y proporción PC/Vita (30-11-2026)
**Original en el PC** 🖥️ (i7-4770, demo de la pantalla de título = combate de 4 jugadores CPU, 4 muestras de 10 s):
hilo principal **2,0–3,4 ms por frame (media ~2,5)**, con el envío a Direct3D incluido; segundo hilo ~0,4–0,5 ms. RAM en el PC: 588 MiB (privada 535).

**Mismo código traducido en el PC y en la Vita** (funciones de la prueba de Momodora, 400 casos × 200 repeticiones):
| Función | Vita 333 MHz ✅ | PC 🖥️ | Vita/PC |
|---|---|---|---|
| meshcenter | 13,05 µs | 0,28–0,44 µs | 30–46× |
| matscale | 0,48 µs | 0,019–0,023 µs | 21–25× |
| pointtri | 0,45 µs | 0,030–0,046 µs | 10–15× |
| gridfill | 3,10 µs | 0,066–0,10 µs | 30–47× |
Media geométrica 20–30× a 333 MHz → **~14–20× a 500 MHz** ⚠️ (escalado lineal con el reloj).

**Proyección** ⚠️ [CPU-bound, un núcleo haciendo toda la lógica]: traducido frente a nativo en el PC suele costar ×1,5–2 → la Vita sería 20–40× más lenta que el original.
- 4 jugadores: 2,5 ms × 20–40 = **50–100 ms por frame**, menos la parte de Direct3D (que en la Vita va a otro núcleo) → ~35–80 ms.
- 1 contra 1 (≈ la mitad de lógica por jugadores): **~20–45 ms**.
- Presupuesto a 60 fps: **16,7 ms**. Faltan entre 1,2× y 5× según el caso.
Las funciones de la prueba son matemáticas; el código de GameMaker persigue punteros y la RAM de la Vita es lenta, así que lo realista está más cerca del extremo malo.
