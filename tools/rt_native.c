/* Cuerpos completos del runtime nativo (ver rt_native.h). Fuera de linea a proposito: meterlos
   en linea en las ~25 000 llamadas agrandaba el ARM un 71 % (docs/RUNTIME_NATIVO.md).
   Lo que no es comun se delega a la original rt_XXXX. */
#include "rt_native.h"
#include <math.h>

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

/* ---------- Fase 2 ---------- */

/* 0x408350 YYRValue::operator+=(int) thiscall (ecx = this), ret 4; devuelve this.
   OJO: compara el campo kind ENTERO (sin enmascarar 24 bits), como la original. */
uint64_t rtn_408350_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    int32_t i = (int32_t)LD32(esp);
    switch (LD32(ecx + 0xC)) {
    case K_REAL: case K_BOOL: STD(ecx, LDD(ecx) + (double)i); break;
    case K_INT32: ST32(ecx, LD32(ecx) + (uint32_t)i); break;
    case K_INT64: ST64(ecx, LD64(ecx) + (uint64_t)(int64_t)i); break;
    default: RTN_FALLBACK(rt_408350);  /* string: YYError; resto: suma generica (0x408890) */
    }
    return ecx | ((uint64_t)edx << 32);
}

/* 0x453880 YYRValue operator+(const YYRValue &a, int b) cdecl: (resultado, a, b); devuelve resultado.
   Como la original: tmp = a; tmp += b; resultado = tmp; liberar tmp. El temporal vive en la pila
   del juego (por si una llamada delegada necesita su direccion). */
uint64_t rtn_453880_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t res = LD32(esp), a = LD32(esp + 4), b = LD32(esp + 8);
    uint32_t tmp = (esp - 0x30) & ~7u, sp = tmp - 0x10;
    ST32(sp, a);   rtn_401870_slow(sp, tmp, edx);
    ST32(sp, b);   rtn_408350_slow(sp, tmp, edx);
    ST32(sp, tmp); rtn_401870_slow(sp, res, edx);
    if (((LD32(tmp + 0xC) - 1) & 0xFFFFFCu) == 0) { ST32(sp, tmp); rtn_401680_slow(sp, 0, edx); }
    return res | ((uint64_t)edx << 32);
}

/* 0x5577260 int YYCompareVal(const RValue *a, const RValue *b, double prec) cdecl: -1, 0, 1.
   Nativo: pares numericos (REAL, BOOL, INT32, INT64), UNDEFINED/UNDEFINED y los pares de tipos
   distintos sin comparacion propia (devuelven 1 si el kind de a no es REAL, si no -1). Strings, PTR y arrays: original. */
static inline int32_t sgn32(uint32_t d) { return d == 0 ? 0 : ((int32_t)d < 0 ? -1 : 1); }
static inline int32_t sgn64(uint64_t d) { return d == 0 ? 0 : ((int32_t)(d >> 32) < 0 ? -1 : 1); }
static inline int64_t DTOL(double v) {  /* __dtol3: fuera de rango o NaN -> 0x8000000000000000 */
    return (v > -9223372036854777856.0 && v < 9223372036854775808.0) ? (int64_t)v : INT64_MIN;
}
static inline int dtest_inf(double v) { uint64_t u; memcpy(&u, &v, 8); return (u & 0x7FFFFFFFFFFFFFFFull) == 0x7FF0000000000000ull; }
static int32_t cmp_float(float x, float y, double prec) {  /* I/R y R/I: en float, como la original */
    float d = x - y;
    double ad = fabs((double)d);
    if (prec >= ad) return 0;
    return (0.0f <= d || d != d) ? 1 : -1;  /* NaN: comiss desordenado -> setbe -> 1 */
}
uint64_t rtn_5577260_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t a = LD32(esp), b = LD32(esp + 4);
    double prec = LDD(esp + 8);
    uint32_t ka = RV_KIND(a), kb = RV_KIND(b);
    int32_t r;
    #define NUM(k) ((k) == K_REAL || (k) == K_BOOL)
    if (NUM(ka) && NUM(kb)) {
        double x = LDD(a), y = LDD(b), d = x - y;
        if (d != d && dtest_inf(x) && dtest_inf(y)) d = 0.0;  /* inf - inf: iguales */
        if (prec >= fabs(d)) r = 0;
        else r = (0.0 <= d || d != d) ? 1 : -1;
    }
    else if (ka == K_BOOL && kb == K_INT32) r = sgn32(CVTT(LDD(a)) - LD32(b));
    else if (ka == K_INT32 && kb == K_BOOL) r = sgn32(LD32(a) - CVTT(LDD(b)));
    else if (ka == K_INT32 && kb == K_INT32) r = sgn32(LD32(a) - LD32(b));
    else if (ka == K_INT32 && kb == K_REAL) r = cmp_float((float)(int32_t)LD32(a), (float)LDD(b), prec);
    else if (ka == K_REAL && kb == K_INT32) r = cmp_float((float)LDD(a), (float)(int32_t)LD32(b), prec);
    else if (ka == K_INT32 && kb == K_INT64) r = sgn64((uint64_t)(int64_t)(int32_t)LD32(a) - LD64(b));
    else if (ka == K_INT64 && kb == K_INT32) r = sgn64(LD64(a) - (uint64_t)(int64_t)(int32_t)LD32(b));
    else if (ka == K_INT64 && kb == K_INT64) r = sgn64(LD64(a) - LD64(b));
    else if (NUM(ka) && kb == K_INT64) r = sgn64((uint64_t)DTOL(LDD(a)) - LD64(b));
    else if (ka == K_INT64 && NUM(kb)) r = sgn64(LD64(a) - (uint64_t)DTOL(LDD(b)));
    else if (ka == 5 && kb == 5) r = 0;
    else if ((ka == K_PTR && kb == K_PTR) || (ka == K_ARRAY && kb == K_ARRAY) ||
             ka == K_STRING || kb == K_STRING) {
        if (ka == K_STRING || kb == K_STRING) {
            /* S/S y string con numero tienen su propio caso; string con otra cosa cae en el generico */
            int other = ka == K_STRING ? kb : ka;
            if (other == K_STRING || NUM(other) || other == K_INT32 || other == K_INT64) RTN_FALLBACK(rt_5577260);
            r = ka ? 1 : -1;
        } else RTN_FALLBACK(rt_5577260);
    }
    else r = ka ? 1 : -1;  /* tipos sin comparacion propia: la original mira el kind de a (lo guarda en la ranura del argumento) */
    #undef NUM
    return (uint32_t)r | ((uint64_t)(uint32_t)r << 32);
}

/* ---------- Fase 3: arrays ---------- */

/* Puntero al elemento (fila, columna) si el indice cabe en el array; 0 si no. Sin efectos. */
static inline uint32_t arr_elem(uint32_t arr, int32_t idx) {
    if (idx < 0) return 0;                       /* negativos: errores o casos raros */
    uint32_t row = (uint32_t)idx / 32000u, col = (uint32_t)idx % 32000u;
    if ((int32_t)LD32(arr + 0x10) <= (int32_t)row) return 0;  /* comparaciones con signo, como la original */
    uint32_t pa = LD32(arr + 4);
    if (!pa) return 0;                           /* SET devuelve 0 aqui; operator[] fallaria igual */
    uint32_t r = pa + row * 8;
    if ((int32_t)LD32(r) <= (int32_t)col) return 0;
    return LD32(r + 4) + col * 16;
}

/* 0x408290 YYRValue::operator[](int) const, thiscall (ecx = el RValue del array), ret 4.
   Devuelve el RValue* del elemento (eax = edx). Si el array no tiene dueno, este RValue pasa a
   serlo. Nativo: array no nulo e indice dentro de los limites. Errores (no es array, fuera de
   rango, negativos: YYError): original, que hace lo mismo con el dueno antes del error. */
uint64_t rtn_408290_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t arr = LD32(ecx), e;
    if (RV_KIND(ecx) != K_ARRAY || !arr || !(e = arr_elem(arr, (int32_t)LD32(esp)))) RTN_FALLBACK(rt_408290);
    if (LD32(arr + 8) == 0) ST32(arr + 8, ecx);
    return e | ((uint64_t)e << 32);
}

/* 0x5555F00 RValue *SET_RValue_Array(RValue *rv, int index) cdecl: puntero al elemento para
   escribir, creando, copiando (copy-on-write) o haciendo crecer el array. Nativo: rv ya es un
   array no nulo que no hay que copiar (este RValue es el dueno o refcount == 1) y el indice cabe.
   Lo demas (crear, copiar, crecer, liberar el valor anterior, negativos): original. */
uint64_t rtn_5555f00_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp), arr = LD32(rv), e;
    int32_t idx = (int32_t)LD32(esp + 4);
    if (RV_KIND(rv) != K_ARRAY || !arr || (LD32(arr + 8) != rv && LD32(arr) != 1) ||
        !(e = arr_elem(arr, idx))) RTN_FALLBACK(rt_5555f00);
    return e | ((uint64_t)((uint32_t)idx % 32000u) << 32);  /* edx = columna (resto de ldiv) */
}
