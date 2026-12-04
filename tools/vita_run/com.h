/* Direct3D 11 / DXGI "nulo" de la Vita: tablas generadas por gen_com.py (com_tables.c) y el
   interprete de com.c. Cada metodo de cada interfaz tiene una ranura global; su direccion ficticia
   en las tablas virtuales es COM_BASE + 16 * ranura y dispatch() la manda a com.c. */
#pragma once
#include <stdint.h>

#define COM_BASE 0xFFE00000u
typedef struct {
    const char *name;
    uint8_t nbytes;       /* bytes de argumentos que limpia (stdcall, incluido This) */
    int8_t ret;           /* 0 HRESULT, 1 ULONG, 2 void, 3 otro */
    int16_t out_if;       /* interfaz del objeto de salida (IFoo **), o -1 */
    int8_t out_arg;       /* indice del argumento de salida (IFoo ** o void **), o -1 */
    int8_t riid_arg;      /* indice de un REFIID, o -1 */
    int8_t desc_arg;      /* indice de la descripcion (puntero a *_DESC), o -1 */
    int16_t desc_size;    /* su tamano en 32 bits */
    int8_t in_obj;        /* indice de un objeto de entrada (p. ej. el recurso de una vista), o -1 */
    int8_t desc_out;      /* la descripcion es de salida (GetDesc) */
} com_method;
typedef struct { uint32_t d1; uint16_t d2, d3; uint8_t d4[8]; } com_guid;
typedef struct { const char *name; int first, n; com_guid iid; } com_iface;

extern const int com_niface, com_nslot;
extern const com_method com_methods[];
extern const com_iface com_ifaces[];
