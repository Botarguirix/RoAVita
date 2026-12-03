# Runtime nativo: funciones del runtime de YYC y su ABI (roadmap §9)

Hecho el 30-11-2026 en la PC de casa, con `RivalsofAether.exe` de Steam (SHA-256 `920E149D…8D37D8`, 100 625 408 bytes, mismo build que `work/roa.exe`). Herramientas: `objdump` de MSYS2, capstone y un recuento de `call rel32` (E8) en todo `.text`. Ese recuento sobrecuenta algo por bytes E8 que no son instrucciones, pero el orden coincide con `work/rtcalls.txt`. Nada de esto se ha probado en la Vita.

Leyenda: ✅ verificado en la Vita · 🖥️ verificado en el PC · 🔶 deducido del desensamblado con alta confianza · ⚠️ deducción probable.

## 1. Disposición en memoria

### RValue (16 bytes, alineación 8) 🔶
| Offset | Campo | Notas |
|---|---|---|
| +0x0 | `val` (8 bytes) | `double` (REAL, BOOL), `int32` (INT32, PTR), `int64` (INT64) o puntero (STRING → `RefString*`, ARRAY → `RefDynamicArrayOfRValue*`, OBJECT → `YYObjectBase*`) |
| +0x8 | `flags` | El bit 3 (`0x8`) en un PTR indica que es propietario: al liberarlo se llama al destructor virtual |
| +0xC | `kind` | Solo cuentan los 24 bits bajos (`& 0xFFFFFF`) |

Kinds que se ven en las tablas de salto de `REAL_RValue` e `INT32_RValue`:

| kind | Tipo | REAL_RValue | INT32_RValue |
|---|---|---|---|
| 0 | REAL | `val.d` | `cvttsd2si` |
| 1 | STRING | `atof`, o error *unable to convert string "%s" to number* | ídem, como entero |
| 2 | ARRAY | error *REAL argument is array* | error |
| 3 | PTR | `(double)int32` | `int32` |
| 5 | UNDEFINED | error *…is undefined* | error |
| 7 | INT32 | `(double)int32` | `int32` |
| 10 | INT64 | `__ltod` | `int32` bajo |
| 13 | BOOL | `val.d` (se guarda como double) | `cvttsd2si` |
| 0xFFFFFF | UNSET | error *…is unset* | error |
| 4, 6, 8, 9, 11, 12 | VEC3, OBJECT, VEC4, VEC44, ACCESSOR, NULL | error *incorrect type %d* | ídem |

Regla para saber si hay que liberar, en línea en el código GML: `((kind - 1) & 0xFFFFFC) == 0`, es decir, kind de 1 a 4 (STRING, ARRAY, PTR, VEC3). Solo en ese caso se llama a `FREE_RValue`. Es la razón de que haya 800 000 llamadas: el código generado lo comprueba antes de cada sobrescritura.

### RefString (12 bytes) 🔶
`{ char *str; int32 refcount; int32 size; }`. La crea `YYCreateString` (`0x554A750`): `operator new(12)`, `strdup`, refcount = 1, kind = 1. Al liberarse (`0x4017D0`), se decrementa el refcount y, si llega a 0, se llama a `free(str)` y se borra el objeto.

### RefDynamicArrayOfRValue 🔶
| Offset | Campo |
|---|---|
| +0x0 | `refcount` |
| +0x4 | `pArray`: vector de filas `{ int32 length; RValue *data; }` (8 bytes por fila) |
| +0x8 | `owner`: el RValue propietario, para copy-on-write |
| +0x10 | `rows`: número de filas |

Los arrays de GMS 2.2 son 2D. El índice `i*32000 + j` se separa con `ldiv(index, 32000)` (`0x5780EA8`) en las funciones de acceso. Al liberarlo con refcount ≤ 1, cada elemento con kind de 1 a 4 se libera de forma recursiva y queda como `kind = 5` (UNDEFINED).

## 2. Funciones más llamadas (llamadas en todo el exe)

| Dirección | Llamadas | Qué es | Confianza | Convención |
|---|---|---|---|---|
| `0x401680` | 802 026 | `FREE_RValue(RValue*)`: libera STRING, ARRAY o PTR propietario; el bucle interior reinicia los elementos a UNDEFINED | 🔶 | cdecl, 1 argumento |
| `0x5555F00` | 69 261 | Escritura en un elemento de array (`SET_RValue_Array(RValue *arr, RValue *val, …, int index)`), con copy-on-write (`0x55566B0` copia si refcount ≠ 1 y el dueño no es este RValue) e índice /32000 | 🔶 | cdecl, SEH |
| `0x5557A60` | 67 628 | `double REAL_RValue(const RValue*)`; devuelve el valor en `st0` (x87) | 🔶 | cdecl |
| `0x401870` | 59 885 | `YYRValue::YYRValue(const YYRValue&)`: constructor de copia (sube el refcount de STRING y ARRAY) | 🔶 | thiscall (`ecx` = destino) |
| `0x453880` | 58 587 | `operator+(const YYRValue&, int)`: copia, `+=` (`0x408350`), copia al resultado y libera el temporal | 🔶 | cdecl, resultado oculto en el arg. 0 |
| `0x5577260` | 56 161 | `YYCompareVal(a, b, prec)`: compara por pares de kinds (`kind_b*16 + kind_a`) y devuelve −1, 0 o 1 | 🔶 | cdecl |
| `0x55575C0` | 52 072 | `int INT32_RValue(const RValue*)` | 🔶 | cdecl |
| `0x408290` | 47 963 | `YYRValue::operator[](int) const`: lectura de un elemento de array 2D (devuelve `RValue*`) | 🔶 | thiscall |
| `0x5549FD0` | 41 909 | Llamada a una función integrada (`YYGML_CallLegacyFunction(self, other, result, argc, id, args**)`): tabla `0x6063B90` con entradas de 0x4C bytes; copia los argumentos a un RValue[] en la pila | 🔶 | cdecl |
| `0x55522E0` / `0x55442E0` | 31 581 cada una | **Barrera de escritura del recolector de basura** (generacional): el constructor de copia la llama al copiar un OBJECT. `0x55442E0` devuelve el contexto actual (cima de la pila `0x604BA60`/`0x604BA64`); `0x55522E0(ctx, obj)` solo actúa si el GC está activo (`0x604BA4E`) y compara las generaciones (+0x44) | 🔶 | cdecl |
| `0x554A750` | 22 785 | `YYCreateString(RValue *out, const char*)` | 🔶 | cdecl |
| `0x5556250` | 20 771 | `bool BOOL_RValue(const RValue*)`: un REAL es verdadero si es > 0,5 | 🔶 | cdecl |
| `0x554B070` | 20 042 | Lectura de una variable integrada (x, y, sprite_index…): `var ≤ 9999` y tabla `0x604FAC0` con entradas de 16 bytes, donde +4 es el getter | 🔶 | cdecl |
| `0x408070` | 15 720 | `operator+(const YYRValue&, const YYRValue&)`, mediante `0x4084B0` (`+=`, que también concatena strings) | 🔶 | cdecl |
| `0x554BC00` | 10 696 | Comprobación o escritura de una variable integrada (lee el byte +0xC de la misma tabla) | ⚠️ | cdecl |
| `0x554BE80` / `0x554BC80` | 7 561 / 5 833 | Acceso a variables de otra instancia (`obj.var`). El id −3 recorre la lista de instancias (`[0x6066758]+0x80`, enlace +0x130) y salta las que tienen `[+0x74] & 3` (desactivadas o borradas) | ⚠️ | cdecl |
| `0x441C20` | 5 978 | Operador binario `(int, YYRValue)`: convierte el int a REAL y opera | ⚠️ | cdecl |
| `0x408890` | 4 518 | Concatenación de strings (usa `0x408A40`, conversión a string) | ⚠️ | cdecl |
| `0x5558EB0` | 4 327 | `YYFree` (salto a `free`) | 🔶 | cdecl |
| `0x408610`, `0x441D70` | 3 998 / 647 | `operator-` (mediante `0x408D20`, `-=`) | 🔶 | cdecl |
| `0x441EA0` | 1 145 | `operator*` (mediante `0x441FD0`, `*=`) | 🔶 | cdecl |
| `0x5549940` | 3 008 | `YYError(fmt, …)` (VM_Exec.cpp) | 🔶 | cdecl |

`0x5780EA8` es `ldiv`. `0x5553510` / `0x5554C50` son el candado y el desbloqueo de `MemoryManagerMutex` (recursivo), alrededor de cada cambio de refcount 🔶. `0x554A830` libera los bloques de un array y `0x552CF70` es `operator delete`.

## 3. Plan de reescritura en C nativo

Objetivo: que el código traducido deje de pasar por la emulación x86 (`g_esp`, registros en memoria) en estas llamadas y llame directamente a funciones C con la misma semántica.

1. **`rt_rvalue.h`**: definir `RValue` (16 bytes, `_Static_assert`), los kinds y `RefString` y `RefDyn` con los offsets de arriba. El traductor sigue leyendo memoria con las direcciones de 32 bits del juego, así que las estructuras deben quedar idénticas byte a byte.
2. **Enganche en `x86c.py`**: una tabla `NATIVE = {0x401680: "rt_free_rvalue", …}` y, en cada `call` a esas direcciones, emitir la llamada C con los argumentos leídos de la pila emulada en lugar de `f_xxxx(esp, ecx, edx)`. Para las funciones thiscall, `ecx` es el primer argumento. Para las que devuelven en `st0` (`REAL_RValue`), escribir el resultado donde el traductor espera `st0`.
3. **Orden** (por llamadas y simplicidad): `FREE_RValue` → `REAL_RValue`, `INT32_RValue`, `BOOL_RValue` → constructor de copia → `YYCreateString` → `operator[]` y `SET_RValue_Array` → `YYCompareVal` → operadores `+ - *` → variables integradas y `CallLegacyFunction`, que necesitan el modelo de instancias de §9.2.
4. **Inline**: además, sustituir en el traductor el patrón `((kind-1) & 0xFFFFFC) == 0 → call 0x401680` por una macro C, para que el caso común (REAL, sin nada que liberar) no haga ninguna llamada.
5. **Prueba**: un test en el PC que compare, para cada kind, el resultado de la función nativa con el de la traducida (el mismo RValue de entrada y la memoria resultante). Después, medir en la Vita.

Pendiente de investigar: `0x5553510`, el objeto de instancia (`CInstance`: +0x4 vector de variables de 16 bytes por id, +0x74 banderas, +0x130 siguiente) y la tabla de funciones integradas `0x6063B90`.

## 4. Fase 1 hecha (30-11-2026) 🖥️
**Qué hay:** [tools/rt_native.h](../tools/rt_native.h) (declaraciones) y [tools/rt_native.c](../tools/rt_native.c) (cuerpos) con `FREE_RValue` (`0x401680`), el constructor de copia (`0x401870`), `REAL_RValue` (`0x5557A60`), `INT32_RValue` (`0x55575C0`) y `BOOL_RValue` (`0x5556250`). `x86c.py` (`NATIVE`) cambia cada `call` a esas direcciones por `rtn_XXXX(esp, ecx, edx)` en línea: sin hueco para la dirección de vuelta, sin `g_esp` y con `esp += RTN_POP_XXXX` para los `ret N`. Las llamadas de cola (`jmp`) siguen yendo a la versión traducida.

**Qué es nativo y qué se delega:**
- Nativo: REAL, BOOL, INT32, PTR e INT64 en las conversiones; todos los kinds salvo OBJECT en la copia; liberar STRING (con los ganchos `yy_mm_lock`/`yy_mm_unlock`/`yy_free`/`yy_delete` del futuro gestor de memoria) y los kinds sin nada que liberar.
- Se delega a la función original `rt_XXXX`: strings que hay que convertir a número, errores (`YYError`), OBJECT (barrera del GC), liberar ARRAY y PTR propietario, y PTR en `BOOL_RValue`.

**Prueba diferencial** (`tools/test_rtn/`):
1. `ref.py gen` ejecuta las funciones **originales del exe** en unicorn (x86 de 32 bits, con ganchos para el mutex, `YYFree` y `delete`) sobre 972 casos: valores límite de double (NaN, ±inf, ±0, 0,5 ± ε, fuera del rango de int32), int32, int64, PTR, strings con refcount 1/2/5 o nulos, arrays con y sin dueño, y bits altos en el campo kind.
2. `harness.c` (gcc de WSL, arena mapeada en una dirección baja fija) ejecuta `rt_native.c` sobre los mismos casos.
3. `ref.py cmp` compara eax (al en BOOL), st0 (bit a bit), los `ret N`, la secuencia de llamadas al gestor de memoria y los 256 bytes de memoria.

Resultado: **901 casos iguales, 0 distintos, 71 delegados a la original.** Con dos errores metidos a propósito (`>= 0.5` en BOOL y quitar el refcount −1 del destructor), el test los detecta (5 diferencias).

Comandos (desde la raíz del repo):
`python -P tools/test_rtn/ref.py work/roa.exe gen work/test_rtn` → en WSL `gcc -O2 -I tools -o work/test_rtn/harness tools/test_rtn/harness.c tools/rt_native.c -lm && work/test_rtn/harness work/test_rtn/casos.bin work/test_rtn/nat.bin` → `python -P tools/test_rtn/ref.py work/roa.exe cmp work/test_rtn`.
Necesita `pip install --user unicorn` (2.1.4); `-P` en lugar de `-I` para que Python vea los paquetes del usuario.

**Tamaño en ARM** (47 funciones de prueba, 1,86 MiB de x86, 173 archivos; gcc 15.2 `-O2 -mthumb`, 8 procesos, i7 de casa):

| Variante | `.text` ARM | Frente a lo traducido | Pared / CPU | Más lento |
|---|---|---|---|---|
| Sin nativas (todo traducido) | 2 340 136 B | — | 132 s / 985 s | 19 s |
| Cuerpos enteros en línea en cada llamada | 3 993 412 B | **+71 %** | 250 s / 1938 s | 34 s |
| Solo el caso REAL en línea (`-DRTN_INLINE_REAL`) | 2 532 172 B | +8 % | 153 s / 1164 s | 27 s |
| **Todo como llamada a `rt_native.c` (por defecto)** | **2 197 844 B** | **−6 %** | 118 s / 886 s | 16 s |

Meter el cuerpo en línea en las 24 835 llamadas sale muy caro. Una llamada nativa ocupa menos que la llamada traducida (ya no prepara la pila emulada ni lee `g_esp`), así que por defecto todo es llamada. La variante sin nativas da exactamente el mismo tamaño que en la PC de trabajo (2 340 136 B), así que las dos PCs generan lo mismo.
**Falta medir la velocidad en la Vita** (9.4): por defecto contra `RTN_INLINE_REAL`, que ahorra un salto en el caso común pero ocupa un 8 % más con una caché pequeña.

## 5. Fase 2 hecha (01-12-2026) 🖥️
Nativas nuevas en `tools/rt_native.c`:
- `0x408350` `YYRValue::operator+=(int)` (thiscall, `ret 4`). **Compara el campo kind entero, sin enmascarar los 24 bits**: con bits altos en el kind, la original va a la suma genérica (`0x408890`), y la nativa también la delega.
- `0x453880` `operator+(const YYRValue&, int)`: copia, `+=`, copia al resultado y libera el temporal. El temporal vive en la pila del juego por si una llamada delegada necesita su dirección.
- `0x5577260` `YYCompareVal(a, b, double prec)` → −1, 0 o 1. Despacha por `kind_a*16 + kind_b`:
  - REAL/BOOL contra REAL/BOOL: `d = a − b`. Si `d` es NaN y los dos son infinitos, cuentan como iguales. Si `prec ≥ |d|`, devuelve 0; si `d ≥ 0` o es NaN, 1.
  - INT32 contra REAL (y al revés): **en float** (`cvtdq2ps`/`cvtpd2ps`, `subss`), no en double.
  - Enteros: el signo de la resta **con desbordamiento** (32 o 64 bits), no una comparación real. INT64 contra REAL/BOOL usa `__dtol3` (fuera de rango, `0x8000000000000000`).
  - UNDEFINED contra UNDEFINED: 0.
  - Pares sin comparación propia: 1, salvo que `a` sea REAL, que da −1. La original reutiliza la ranura del argumento `a` para guardar su kind y luego la compara con 0. El test lo encontró: la primera versión miraba el puntero.
  - Strings, PTR/PTR y ARRAY/ARRAY: se delegan.

Prueba diferencial: **2517 casos, 1679 iguales, 0 distintos, 838 delegados** (strings, PTR, objetos, kinds con bits altos en `+=` y `+`, pares con string en la comparación).
ARM con las fases 1 y 2 (29 126 llamadas nativas): **2 197 216 B** (−6,1 % frente a 2 340 136 B), 119 s de pared y 893 s de CPU, el archivo más lento 17 s.

## 6. Medido en la Vita (01-12-2026) ✅
Consola 192.168.1.41 (PCH-1010, firmware real 3.65), **relojes de serie: CPU 333 MHz, bus 222 MHz, GPU 41 MHz** (sin overclock). Banco: `tools/test_rtn/vita/` (VPK privado `RIVRTN001`, se genera con `build.sh` en `work/vita_rtn/`).

**Qué hace el banco:** para cada uno de los 1698 casos válidos del test diferencial (`ref.py vitaprep`: los 2517 menos los que en el x86 acaban en `YYError`, destructores virtuales, etc.) ejecuta:
- **T**: la función **original traducida** por `x86c.py` (9 funciones del runtime más `_dtest` e `isinf`, en `work/vita_rtn/rt_orig.c`, que deriva del juego). Lleva solo 2 páginas de `.rdata` (0,5 y la máscara de valor absoluto).
- **N**: la versión nativa (`rt_native.c`). Sus delegaciones van a la traducida.

Luego `ref.py vitacmp` compara las dos con el x86 real (unicorn).

**Corrección en la Vita:**

| FPSCR | Traducida | Nativa |
|---|---|---|
| El del sistema: `0x03000000` (**FZ=1**, **DN=1**) | 1638 iguales, **2 distintos** | 1696 iguales, **2 distintos** |
| Con FZ (bit 24) limpio | **1640 iguales**, 0 distintos (58 fuera del banco) | **1698 iguales, 0 distintos** |

Los 2 casos distintos son el denormal `5e-324 + 0`: la Vita lo aplana a 0 (flush-to-zero), igual que se vio en Momodora. **Conclusión: el port debe limpiar el bit FZ del FPSCR al arrancar cada hilo que ejecute lógica del juego.** Así el código traducido y el nativo dan lo mismo que el x86 bit a bit en estos casos. DN (NaN por defecto) sigue activo; los casos con NaN coinciden, pero el test solo usa el NaN canónico: ⚠️ falta probar NaN con otra carga útil.

Los 58 casos "fuera del banco" de la traducida son llamadas a `__dtol3`/`__ltod3` (INT64), que usan un convenio con `xmm0` que el traductor todavía no modela (ver TRADUCTOR.md), y errores. La nativa no los necesita.

**Tiempos en la Vita** (ns por llamada, con el FPSCR del sistema; cada caso cargado una vez y llamado 2000 veces, descontando un bucle vacío que también reescribe los argumentos):

| Función | Casos | Original traducida | Nativa | Ganancia |
|---|---|---|---|---|
| `FREE_RValue` (sin liberar) | 199 | 103,2 | 85,6 | ×1,21 |
| copia | 120 | 122,8 | 88,3 | ×1,39 |
| `REAL_RValue` | 174 | 160,0 | 95,1 | ×1,68 |
| `INT32_RValue` | 208 | 166,6 | 119,8 | ×1,39 |
| `BOOL_RValue` | 177 | 176,0 | 119,2 | ×1,48 |
| `+=` int | 264 | 195,1 | 105,1 | ×1,86 |
| `operator+` int | 264 | 517,8 | 325,7 | ×1,59 |
| `YYCompareVal` | 228 | 305,0 | 216,3 | ×1,41 |
| **Media sin ponderar** | | **218,3** | **144,4** | **×1,51** |

A 333 MHz, 100 ns son unos 33 ciclos: la llamada indirecta y los accesos con `memcpy` (`LD32`/`ST32`) pesan mucho en funciones tan cortas. Con 500 MHz (PSVshell) bajarían en proporción.
Primera medida (descartada): incluía `setjmp` y recargar la arena en cada llamada (~300 ns fijos), y daba entre ×1,09 y ×1,45.

## 7. Fase 3 hecha: arrays (03-12-2026) 🖥️
Nativas nuevas en `tools/rt_native.c` (solo el camino común; lo demás va a la original):
- `0x408290` `YYRValue::operator[](int) const` (thiscall, `ret 4`): índice `i*32000 + j` (`ldiv`, que trunca hacia cero), filas y columnas comparadas **con signo** como la original. Si el array no tiene dueño (+8), este RValue pasa a serlo. Devuelve el `RValue*` del elemento en eax y en edx. Nativo: array no nulo e índice dentro de los límites. Errores (no es array, fuera de rango, negativos: `YYError`): se delegan antes de tocar nada, y la original hace lo mismo con el dueño antes del error.
- `0x5555F00` `SET_RValue_Array(RValue *rv, int index)` (cdecl, marco SEH): devuelve el puntero al elemento para escribir. Nativo si `rv` ya es un array no nulo que no hay que copiar (este RValue es el dueño o refcount = 1) y el índice cabe. Se delegan crear el array (liberando el valor anterior), el copy-on-write (`0x55566B0`), el crecimiento (`ReAlloc` del gestor de memoria, `0x559CBE0`) y los negativos. La original lee la cookie de /GS (`0x5FC36C0`) pero no la comprueba.

**Prueba diferencial:** 3733 casos (refcount 1/2, dueño 0/propio/ajeno, 1 o 2 filas, filas de 4/2/0 elementos, bits altos en kind, índices límite: negativos, 31 999, 32 000, 32 004, 64 000, `0x7FFFFFFF`; no arrays y arrays nulos): **1939 iguales, 0 distintos**, 1794 delegados. Con dos errores metidos a propósito (no poner el dueño y equivocar la columna), 100 diferencias. Se quitó el índice −32 000 en SET: con fila −1 la original lee la dirección 0, que en unicorn está mapeada (por `fs:`); en Windows y en la Vita también fallaría.
**Banco (en el PC):** nativa 1990/1990 iguales al x86; traducida 1932 iguales, 0 distintos, 58 fuera (los mismos de antes). Tiempo en el PC (x86-64, solo orientativo): lectura ×2,48, escritura ×2,14.
**ARM** (muestra del 10 %, con flags podados): 8 745 759 → **8 597 591 B (−1,7 %)**, 13 395 llamadas nativas nuevas (5940 lecturas, 7455 escrituras).

Arreglos del banco en el PC (no afectan al port): compilar con **`-no-pie`** (si no, `FS()` y los punteros de 32 bits se cortan cuando el programa se carga en una dirección alta: caídas al azar); la imagen de datos llega hasta la página de la cookie (`RDATA_N` hasta `0x5FC4000`, ceros salvo las dos páginas de `.rdata`). `rt_orig.c` lleva ahora también `operator[]`, SET y `ldiv` (14 funciones); la copia del 01-12 está en `work/test_rtn/vita_0112/`.
⚠️ Falta medir en la Vita: bancos `-O2`/`-O1` listos en `work/vita_rtn_O2|O1` (VPK `RIVRTN001`).

## 8. Fase 4 hecha: operadores y YYCreateString (03-12-2026) 🖥️
Llamadas en todo el exe: `YYCreateString` 22 893, `operator+(RV, RV)` 15 720, `operator*(RV, int)` 5978, `operator-(RV, RV)` 3998, `+=` 1714, `operator*(int, RV)` 1145, `-=` 1026, `operator-(int, RV)` 647, `*=` 470.

Nativas nuevas en `tools/rt_native.c` (todas las decisiones se toman antes de escribir nada, así que delegar no deja nada a medias):
- **`+=` (`0x4084B0`), `-=` (`0x408D20`), `*=` (`0x441FD0`)**, thiscall, `ret 4`, por el kind de `this` en 24 bits:
  - REAL/BOOL op valor real de b (REAL, BOOL, INT32, PTR, INT64); el kind no cambia. El orden de los operandos copia el de la original (`b + this`, `this − b`, `b · this`).
  - INT32 con REAL → REAL. INT32 con lo demás: `+`/`−` con `INT32_RValue(b)`; en `*`: INT32 → INT32, INT64 → INT64 (multiplica los 64 bits de this, palabra alta incluida, como la original) y lo demás → REAL.
  - INT64 con REAL → REAL. En `*`: INT64 · INT64 e INT64 · INT32 → INT64.
  - Se delegan: strings (concatenar; `−=` convierte el string a número; número · string lo repite, `0x5558BB0`, mirando el kind ENTERO de this), INT64 ± no REAL (`INT64_RValue`, `0x55576C0`) y la operación genérica (`0x408890`).
- **Binarios** `a + b` (`0x408070`), `a − b` (`0x408610`), `a · int` (`0x441C20`), `int · b` (`0x441EA0`), `int − b` (`0x441D70`): temporales en la pila del juego, `t = a; t op= b; res = t;` y se liberan los de kind 1..4. En las variantes con int, el temporal REAL de la original tiene en flags la basura de la pila, que se copia al resultado; la nativa pone 0 (en un REAL no se usa) y la prueba no compara esos 4 bytes.
- **`YYCreateString(out, s)` (`0x554A750`)**: `operator new(12)` (`0x57AF765`, un `malloc`), `YYStrDup` (`0x5542260`: strlen, `MemoryManager::Alloc(len+1)`, memcpy; su candado `0x559D180`/`0x559D170` está vacío), refcount = 1, kind = 1. No toca flags ni la palabra alta. Ganchos nuevos para el gestor de memoria del port: **`yy_new(size)` y `yy_alloc(size)`**.

**Prueba diferencial:** 5279 casos (todos los pares de kinds de los operadores, también con bits altos; enteros límite; strings de largo 0, 1, 5 y 15, NULL y `new` que devuelve 0). unicorn intercepta `operator new` y `Alloc` y devuelve direcciones fijas, así que también se comparan el orden y el tamaño de las reservas. **2703 iguales, 0 distintos**. Con tres errores metidos a propósito (resta al revés, INT32 + REAL sin pasar a REAL, INT32 · INT64 con 32 bits), 207 diferencias.
**Banco (PC, `-no-pie`):** 19 funciones, 2834 casos: traducida 2704 iguales, 0 distintos; nativa 2762 iguales, 0 distintos (72 delegados que salen del banco). En el PC (x86-64, orientativo) los operadores ganan poco (×0,98–×1,62): allí el código traducido ya es rápido. Lo que vale es la Vita.
**ARM** (muestra del 10 %): 8 597 591 → **8 601 619 B (+0,05 %)**, 3916 llamadas nativas nuevas. El tamaño no cambia; la ganancia esperada es de velocidad (sin emular pila y registros en cada operación).

## 9. Medido en la Vita .42 (03-12-2026) ✅
Consola 192.168.1.42 (PCH-1101, firmware real 3.65), **relojes de serie 333/222 MHz**, FPSCR del sistema `0x03000000`. Banco `RIVRTN001` con las 19 funciones y 2834 casos, compilado entero con `-O2` y con `-O1`.

**Tiempo por llamada** (traducida → nativa):

| Función | `-O2` | ×  | `-O1` | × |
|---|---|---|---|---|
| free | 104,9 → 84,8 ns | 1,24 | 89,4 → 61,4 | 1,46 |
| copy | 122,9 → 88,7 | 1,39 | 116,8 → 56,9 | 2,05 |
| real | 162,6 → 93,7 | 1,74 | 155,1 → 71,8 | 2,16 |
| int32 | 167,1 → 118,7 | 1,41 | 133,8 → 82,1 | 1,63 |
| bool | 175,4 → 118,2 | 1,48 | 163,0 → 73,6 | 2,22 |
| += int | 195,6 → 108,2 | 1,81 | 160,1 → 83,0 | 1,93 |
| + int | 367,5 → 324,2 | 1,13 | 350,0 → 284,9 | 1,23 |
| YYCompareVal | 304,7 → 216,2 | 1,41 | 304,1 → 193,2 | 1,57 |
| **lectura de array** | 317,1 → 128,1 | **2,48** | 437,8 → 124,4 | **3,52** |
| **escritura en array** | 388,0 → 214,4 | **1,81** | 501,6 → 251,2 | 2,00 |
| += / -= / *= RValue | 210–238 → 185–207 | 1,11–1,17 | 201–217 → 150–160 | 1,33–1,39 |
| a+b, a−b | 454–455 → 408–411 | 1,10–1,12 | 419–423 → 368–369 | 1,14 |
| a·int, int·b, int−b | 484–509 → 434–480 | 1,05–1,12 | 450–478 → 409–456 | 1,05–1,11 |
| YYCreateString | 181,1 → 97,9 | 1,85 | 178,9 → 88,2 | 2,03 |
| **Media sin ponderar** | **291,6 → 229,8 ns** | **1,27** | **286,5 → 203,1 ns** | **1,41** |

Lectura de los datos:
- **`-O1` no es más lento**: la traducida sale de media un 1,7 % más rápida que con `-O2` y la nativa un 12 %. Solo la lectura y escritura de arrays *traducidas* van peor con `-O1` (+38 % y +29 %), pero esas ya son nativas en el camino común. Con la mitad de tiempo de compilación y un 6 % menos de código (TRADUCTOR.md), **`-O1` es la opción por defecto** mientras la medida del juego real no diga otra cosa.
- Los operadores con RValue ganan poco (×1,05–×1,4): su coste está en las copias y liberaciones de los temporales, no en la emulación. Los arrays, las conversiones y `YYCreateString` sí ganan mucho.
- Cifras a 333 MHz: a 500 MHz serán ~1,5 veces menores.

**Corrección** (las dos variantes dan lo mismo): con el FPSCR del sistema (FZ=1), varios casos con denormales difieren, como ya se vio el 01-12. **Con FZ limpio: 2 casos distintos de 2834**, iguales en la traducida y en la nativa: **`inf × 0`**. El x86 genera el NaN por defecto *negativo* (`0xFFF8000000000000`) y ARM el *positivo* (`0x7FF8000000000000`). Ningún modo del FPSCR lo cambia (el NaN por defecto de ARM siempre es positivo). Solo afecta a los NaN que genera una operación inválida (`inf × 0`, `inf − inf`, `0/0`), no a los que se copian. ⚠️ Diferencia conocida: corregirla costaría una comprobación en cada operación; no se hace mientras el juego no dependa del signo de un NaN.
