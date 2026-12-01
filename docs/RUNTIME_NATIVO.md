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
| `0x55522E0` / `0x55442E0` | 31 581 cada una | Pareja que se llama en cada entrada o salida de un script. `0x55442E0` devuelve la cima de una pila global (`0x604BA60`/`0x604BA64`); `0x55522E0` solo actúa si la bandera `0x604BA4E` está activa (¿perfilador o depurador?) | ⚠️ | cdecl |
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

`0x5780EA8` es `ldiv`. `0x5553510` se llama antes de cada decremento de refcount; podría ser un candado o una barrera, todavía sin mirar ⚠️.

## 3. Plan de reescritura en C nativo

Objetivo: que el código traducido deje de pasar por la emulación x86 (`g_esp`, registros en memoria) en estas llamadas y llame directamente a funciones C con la misma semántica.

1. **`rt_rvalue.h`**: definir `RValue` (16 bytes, `_Static_assert`), los kinds y `RefString` y `RefDyn` con los offsets de arriba. El traductor sigue leyendo memoria con las direcciones de 32 bits del juego, así que las estructuras deben quedar idénticas byte a byte.
2. **Enganche en `x86c.py`**: una tabla `NATIVE = {0x401680: "rt_free_rvalue", …}` y, en cada `call` a esas direcciones, emitir la llamada C con los argumentos leídos de la pila emulada en lugar de `f_xxxx(esp, ecx, edx)`. Para las funciones thiscall, `ecx` es el primer argumento. Para las que devuelven en `st0` (`REAL_RValue`), escribir el resultado donde el traductor espera `st0`.
3. **Orden** (por llamadas y simplicidad): `FREE_RValue` → `REAL_RValue`, `INT32_RValue`, `BOOL_RValue` → constructor de copia → `YYCreateString` → `operator[]` y `SET_RValue_Array` → `YYCompareVal` → operadores `+ - *` → variables integradas y `CallLegacyFunction`, que necesitan el modelo de instancias de §9.2.
4. **Inline**: además, sustituir en el traductor el patrón `((kind-1) & 0xFFFFFC) == 0 → call 0x401680` por una macro C, para que el caso común (REAL, sin nada que liberar) no haga ninguna llamada.
5. **Prueba**: un test en el PC que compare, para cada kind, el resultado de la función nativa con el de la traducida (el mismo RValue de entrada y la memoria resultante). Después, medir en la Vita.

Pendiente de investigar: `0x5553510`, el objeto de instancia (`CInstance`: +0x4 vector de variables de 16 bytes por id, +0x74 banderas, +0x130 siguiente) y la tabla de funciones integradas `0x6063B90`.
