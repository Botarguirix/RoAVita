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
