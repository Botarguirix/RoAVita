/* Cuerpos completos del runtime nativo (ver rt_native.h). Fuera de linea a proposito: meterlos
   en linea en las ~25 000 llamadas agrandaba el ARM un 71 % (docs/RUNTIME_NATIVO.md).
   Lo que no es comun se delega a la original rt_XXXX. */
#include "rt_native.h"

/* Llamada a la original: los argumentos ya estan en [esp]; hueco para la direccion de vuelta. */
#define RTN_FALLBACK(fn) return fn(esp - 4, ecx, edx)

/* 0x4017D0: liberar un RefString { char *str; int32 refcount; int32 size; } */
static void rtn_refstring_release(uint32_t s) {
    yy_mm_lock();
    uint32_t rc = LD32(s + 4) - 1;
    ST32(s + 4, rc);
    if (rc == 0) {
        yy_free(LD32(s));
        ST32(s, 0);
        ST32(s + 8, 0);
        /* el destructor vuelve a entrar: refcount 0 -> -1, sin mas efecto */
        yy_mm_lock(); ST32(s + 4, 0xFFFFFFFFu); yy_mm_unlock();
        yy_delete(s);
    }
    yy_mm_unlock();
}

/* 0x401680 FREE_RValue(RValue*) cdecl. Nativo: STRING y kinds sin nada que liberar. */
uint64_t rtn_401680_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp), k = RV_KIND(rv);
    if (k == K_STRING) {
        uint32_t s = LD32(rv);
        if (s) rtn_refstring_release(s);
        ST32(rv, 0);
        return (uint64_t)edx << 32;
    }
    if (k == K_ARRAY || k == K_PTR) RTN_FALLBACK(rt_401680);
    return (uint64_t)edx << 32;
}

/* 0x401870 YYRValue(const YYRValue&) thiscall (ecx = destino), ret 4. Nativo salvo OBJECT (GC). */
uint64_t rtn_401870_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t src = LD32(esp), kf = LD32(src + 0xC), k = kf & 0xFFFFFFu;
    ST32(ecx + 0xC, kf);
    ST32(ecx + 8, LD32(src + 8));
    switch (k) {
    case K_REAL: case K_INT64: case K_BOOL:
        ST64(ecx, LD64(src)); return k | ((uint64_t)edx << 32);
    case K_PTR: case K_INT32: case K_ITER: {
        uint32_t v = LD32(src); ST32(ecx, v); return v | ((uint64_t)edx << 32);
    }
    case K_STRING: {
        uint32_t p = LD32(src); ST32(ecx, p);
        if (p) ST32(p + 4, LD32(p + 4) + 1);
        return p | ((uint64_t)edx << 32);
    }
    case K_ARRAY: {
        uint32_t p = LD32(src); ST32(ecx, p);
        if (p) { ST32(p, LD32(p) + 1); if (LD32(p + 8) == 0) ST32(p + 8, src); }
        return p | ((uint64_t)edx << 32);
    }
    case 6: /* OBJECT: barrera del recolector (0x55442E0 / 0x55522E0) */
        RTN_FALLBACK(rt_401870);
    default:
        return k | ((uint64_t)edx << 32);
    }
}

/* 0x5557A60 double REAL_RValue(const RValue*) cdecl, resultado en st0 (g_st0). */
uint64_t rtn_5557a60_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    switch (RV_KIND(rv)) {
    case K_REAL: case K_BOOL: g_st0 = LDD(rv); return (uint64_t)edx << 32;
    case K_PTR: case K_INT32: g_st0 = (double)(int32_t)LD32(rv); return (uint64_t)edx << 32;
    case K_INT64: g_st0 = (double)(int64_t)LD64(rv); return (uint64_t)edx << 32;
    default: RTN_FALLBACK(rt_5557a60);
    }
}

/* 0x55575C0 int INT32_RValue(const RValue*) cdecl. */
uint64_t rtn_55575c0_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    switch (RV_KIND(rv)) {
    case K_REAL: case K_BOOL: return CVTT(LDD(rv)) | ((uint64_t)rv << 32);
    case K_PTR: case K_INT32: case K_INT64: return LD32(rv) | ((uint64_t)rv << 32);
    default: RTN_FALLBACK(rt_55575c0);
    }
}

/* 0x5556250 bool BOOL_RValue(const RValue*) cdecl: REAL > 0,5; INT32 > 0; INT64 > 0. */
uint64_t rtn_5556250_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    switch (RV_KIND(rv)) {
    case K_REAL: case K_BOOL: return (LDD(rv) > 0.5) | ((uint64_t)rv << 32);
    case K_INT32: return ((int32_t)LD32(rv) > 0) | ((uint64_t)rv << 32);
    case K_INT64: return ((int64_t)LD64(rv) > 0) | ((uint64_t)rv << 32);
    default: RTN_FALLBACK(rt_5556250);
    }
}
