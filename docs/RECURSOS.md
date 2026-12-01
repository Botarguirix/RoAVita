# Inventario de recursos de data.win (30-11-2026) 🖥️

Medido en el PC con UndertaleModTool CLI 0.9.2.0 (`tools/utmt_cli/`, ignorado por git) y el script `tools/inventario.csx`. Los CSV se escriben en `work/inventario/`, fuera del repo porque salen del juego. Comando:
`ROA_OUT=work/inventario tools/utmt_cli/UndertaleModCli.exe load "<Steam>/Rivals of Aether/data.win" -s tools/inventario.csx`

`data.win`: GMS2, YYC, bytecode 17. No tiene `CODE`, `VARI` ni `FUNC`, porque la lógica está en el exe. Contiene 5145 sprites (44 839 fotogramas), 98 páginas de textura PNG, 1061 sonidos, 122 salas, 418 objetos, 3922 scripts y 6 fuentes.

## Texturas ⚠️ es el límite principal
- Hay 98 páginas: 50 de 2048×2048, 28 de 1024×2048, 12 de 1024×1024 y 8 más pequeñas. En PNG ocupan 34 MiB; descomprimidas en RGBA8, **1099 MiB**. La Vita tiene menos de 112 MiB de VRAM.
- GameMaker mezcla los personajes en las páginas: solo 32 de las 98 pertenecen a un único prefijo. Cargar las páginas de un personaje arrastra páginas compartidas, y cuesta entre 150 y 200 MiB en RGBA8, más que toda la VRAM.
- Lienzo completo de sprites por personaje, en RGBA8 y sin recortar (es una cota superior): wolf 270, sword 248, mech 216, gus 173, frog 163, cat 134 MiB… El área real recortada es menor: en total cabe en los 1099 MiB de las páginas, frente a 4095 MiB de lienzo.

**Plan (§ recursos del roadmap):**
1. Reempaquetar las texturas **por grupo de carga**: personaje, escenario, efectos comunes (`hfx`, `afx`) y menús. Así una partida carga solo lo que usa.
2. Comprimir a **DXT5**, que en la Vita es UBC3 (1 byte por píxel, ×4 menos que RGBA8). Usar DXT1/UBC1 (0,5 B/px) en los sprites sin alfa parcial. El personaje más pesado (wolf) queda en 68 MiB de lienzo DXT5 como cota superior, y por debajo de 30 MiB una vez recortado (por medir).
3. Presupuesto objetivo para un 1 contra 1: dos personajes, escenario, efectos y HUD por debajo de 112 MiB. Hay que medirlo con el área recortada real, que el siguiente paso del script debe exportar (`TexturePageItem`: `SourceWidth` y `SourceHeight`).

## Audio
- Hay 132 sonidos embebidos en `audiogroup_default` (9,8 MiB). El resto está en `audiogroup1..4.dat` (`ag_sfx` 563, `ag_music` 132, `ag_mfx` 48 y `ag_dummy` 37), unos 128 MiB en total en disco.
- Los `music_*.ogg` de la carpeta del juego pesan 3 o 4 KB: son marcadores, y la música real está en `audiogroup2.dat` (60 MB). Hay que transmitir la música en streaming y cargar los efectos por grupo.
