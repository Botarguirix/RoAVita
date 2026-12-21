/* Cuerpos completos del runtime nativo (ver rt_native.h). Fuera de linea a proposito: meterlos
   en linea en las ~25 000 llamadas agrandaba el ARM un 71 % (docs/RUNTIME_NATIVO.md).
   Lo que no es comun se delega a la original rt_XXXX. */
#include "rt_native.h"
#ifdef MARCAS
extern volatile uint32_t g_hot;
static inline void hot_end(uint32_t *o) { g_hot = *o; }
#define HOT(a) __attribute__((cleanup(hot_end))) uint32_t hot_o = g_hot; g_hot = a
#else
#define HOT(a) ((void)0)
#endif
#include <math.h>

/* Llamada a la original: los argumentos ya estan en [esp]; hueco para la direccion de vuelta. */
#define RTN_FALLBACK(fn) return fn(esp - 4, ecx, edx)

/* 0x4017D0: liberar un RefString { char *str; int32 refcount; int32 size; } */
static void rtn_refstring_release(uint32_t sp, uint32_t s) {
    yy_mm_lock(sp);
    uint32_t rc = LD32(s + 4) - 1;
    ST32(s + 4, rc);
    if (rc == 0) {
        yy_free(sp, LD32(s));
        ST32(s, 0);
        ST32(s + 8, 0);
        /* el destructor vuelve a entrar: refcount 0 -> -1, sin mas efecto */
        yy_mm_lock(sp); ST32(s + 4, 0xFFFFFFFFu); yy_mm_unlock(sp);
        yy_delete(sp, s);
    }
    yy_mm_unlock(sp);
}

/* 0x401680 FREE_RValue(RValue*) cdecl. Nativo: STRING y kinds sin nada que liberar. */
uint64_t rtn_401680_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { HOT(3);
    uint32_t rv = LD32(esp), k = RV_KIND(rv);
    if (k == K_STRING) {
        uint32_t s = LD32(rv);
        if (s) rtn_refstring_release(esp - 16, s);
        ST32(rv, 0);
        return (uint64_t)edx << 32;
    }
    if (k == K_ARRAY) { extern void rt_array_release(uint32_t, uint32_t); rt_array_release(esp, rv); return (uint64_t)edx << 32; }
    if (k == K_PTR) RTN_FALLBACK(rt_401680);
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

/* 0x5557A60 double REAL_RValue(const RValue*) cdecl, resultado en st0: se mete en la pila x87 (FPUSH). */
uint64_t rtn_5557a60_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    switch (RV_KIND(rv)) {
    case K_REAL: case K_BOOL: FPUSH(LDD(rv)); return (uint64_t)edx << 32;
    case K_PTR: case K_INT32: FPUSH((double)(int32_t)LD32(rv)); return (uint64_t)edx << 32;
    case K_INT64: FPUSH((double)(int64_t)LD64(rv)); return (uint64_t)edx << 32;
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
    HOT(2);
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
            if (other == K_STRING) {  /* los dos, texto: strcmp; nulo equivale a vacio (miles por fotograma en los switch de GML) */
                uint32_t ra = LD32(a), rb = LD32(b), x = ra ? LD32(ra) : 0, y = rb ? LD32(rb) : 0;
                if (x == y) r = 0;
                else if (x && y) { r = strcmp(P(x), P(y)); r = r < 0 ? -1 : r > 0; }
                else r = LD8(x ? x : y) ? ra != rb : 0;
                return (uint32_t)r | ((uint64_t)(uint32_t)r << 32);
            }
            if (NUM(other) || other == K_INT32 || other == K_INT64) RTN_FALLBACK(rt_5577260);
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

/* ---------- Fase 4: operadores con RValue ---------- */

/* Valor de b como lo dan REAL_RValue / INT32_RValue en los kinds que son nativos (los mismos
   que rtn_5557a60 / rtn_55575c0). 0 = hay que delegar (strings, errores). */
static int real_of(uint32_t b, double *v) {
    switch (RV_KIND(b)) {
    case K_REAL: case K_BOOL: *v = LDD(b); return 1;
    case K_PTR: case K_INT32: *v = (double)(int32_t)LD32(b); return 1;
    case K_INT64: *v = (double)(int64_t)LD64(b); return 1;
    default: return 0;
    }
}
static int int32_of(uint32_t b, uint32_t *v) {
    switch (RV_KIND(b)) {
    case K_REAL: case K_BOOL: *v = CVTT(LDD(b)); return 1;
    case K_PTR: case K_INT32: case K_INT64: *v = LD32(b); return 1;
    default: return 0;
    }
}

/* 0x4084B0 YYRValue::operator+=(const YYRValue &b), thiscall (ecx = this), ret 4; devuelve this.
   Por kind de this (24 bits): REAL/BOOL += valor real de b (el kind no cambia); INT32 + REAL ->
   REAL; INT32 += INT32_RValue(b); INT64 + REAL -> REAL. Strings (concatenar), INT64 con otra
   cosa (INT64_RValue) y el resto (suma generica 0x408890): original. Todas las decisiones se
   toman antes de escribir nada, asi que delegar no deja nada a medias. */
uint64_t rtn_4084b0_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t b = LD32(esp), kb = RV_KIND(b), i;
    double v;
    switch (RV_KIND(ecx)) {
    case K_REAL: case K_BOOL:
        if (kb == K_REAL) v = LDD(b); else if (!real_of(b, &v)) RTN_FALLBACK(rt_4084b0);
        STD(ecx, v + LDD(ecx)); break;
    case K_INT32:
        if (kb == K_REAL) { STD(ecx, (double)(int32_t)LD32(ecx) + LDD(b)); ST32(ecx + 0xC, K_REAL); }
        else if (int32_of(b, &i)) ST32(ecx, LD32(ecx) + i);
        else RTN_FALLBACK(rt_4084b0);
        break;
    case K_INT64:
        if (kb != K_REAL) RTN_FALLBACK(rt_4084b0);
        STD(ecx, LDD(b) + (double)(int64_t)LD64(ecx)); ST32(ecx + 0xC, K_REAL); break;
    default: RTN_FALLBACK(rt_4084b0);
    }
    return ecx | ((uint64_t)edx << 32);
}

/* 0x408D20 YYRValue::operator-=(const YYRValue &b), igual que += (STRING: la original lo
   convierte a numero con REAL_RValue: se delega). */
uint64_t rtn_408d20_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t b = LD32(esp), kb = RV_KIND(b), i;
    double v;
    switch (RV_KIND(ecx)) {
    case K_REAL: case K_BOOL:
        if (kb == K_REAL) v = LDD(b); else if (!real_of(b, &v)) RTN_FALLBACK(rt_408d20);
        STD(ecx, LDD(ecx) - v); break;
    case K_INT32:
        if (kb == K_REAL) { STD(ecx, (double)(int32_t)LD32(ecx) - LDD(b)); ST32(ecx + 0xC, K_REAL); }
        else if (int32_of(b, &i)) ST32(ecx, LD32(ecx) - i);
        else RTN_FALLBACK(rt_408d20);
        break;
    case K_INT64:
        if (kb != K_REAL) RTN_FALLBACK(rt_408d20);
        STD(ecx, (double)(int64_t)LD64(ecx) - LDD(b)); ST32(ecx + 0xC, K_REAL); break;
    default: RTN_FALLBACK(rt_408d20);
    }
    return ecx | ((uint64_t)edx << 32);
}

/* 0x441FD0 YYRValue::operator*=(const YYRValue &b), thiscall, ret 4. Numero * string (kind de
   this ENTERO en {0,7,10,13}): repetir el string (0x5558BB0): original. Por kind (24 bits):
   REAL/BOOL *= real(b); INT32 * INT64 -> INT64 (multiplica los 64 bits de this, incluida la
   palabra alta, como la original); INT32 * INT32 -> INT32; INT32 * otro -> REAL; INT64 * INT64
   y INT64 * INT32 -> INT64; INT64 * otro -> REAL. */
uint64_t rtn_441fd0_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t b = LD32(esp), kb = RV_KIND(b), kf = LD32(ecx + 0xC);
    double v;
    if (kf <= 13 && ((0x2481u >> kf) & 1) && kb == K_STRING) RTN_FALLBACK(rt_441fd0);
    switch (kf & 0xFFFFFFu) {
    case K_REAL: case K_BOOL:
        if (kb == K_REAL) v = LDD(b); else if (!real_of(b, &v)) RTN_FALLBACK(rt_441fd0);
        STD(ecx, v * LDD(ecx)); break;
    case K_INT32:
        if (kb == K_INT64) { ST32(ecx + 0xC, K_INT64); ST64(ecx, LD64(ecx) * LD64(b)); }
        else if (kb == K_INT32) ST32(ecx, LD32(ecx) * LD32(b));
        else {
            if (kb == K_REAL) v = LDD(b); else if (!real_of(b, &v)) RTN_FALLBACK(rt_441fd0);
            ST32(ecx + 0xC, K_REAL); STD(ecx, v * (double)(int32_t)LD32(ecx));
        }
        break;
    case K_INT64:
        if (kb == K_INT64) ST64(ecx, LD64(ecx) * LD64(b));
        else if (kb == K_INT32) ST64(ecx, LD64(ecx) * (uint64_t)(int64_t)(int32_t)LD32(b));
        else {
            if (kb == K_REAL) v = LDD(b); else if (!real_of(b, &v)) RTN_FALLBACK(rt_441fd0);
            ST32(ecx + 0xC, K_REAL); STD(ecx, v * (double)(int64_t)LD64(ecx));
        }
        break;
    default: RTN_FALLBACK(rt_441fd0);
    }
    return ecx | ((uint64_t)edx << 32);
}

/* Operadores binarios: tmp = a; tmp OP= b; resultado = tmp; liberar los temporales (kind 1..4).
   Los temporales viven en la pila del juego, por si una llamada delegada necesita su direccion.
   En las variantes con int, el temporal REAL tiene flags = 0 (la original deja ahi la basura
   de la pila, que se copia al resultado; en un REAL no se usa). */
typedef uint64_t (*opfn)(uint32_t, uint32_t, uint32_t);
static inline void op_free(uint32_t sp, uint32_t t, uint32_t edx) {
    if (((LD32(t + 0xC) - 1) & 0xFFFFFCu) == 0) { ST32(sp, t); rtn_401680_slow(sp, 0, edx); }
}
static inline void op_real(uint32_t t, int32_t i) { STD(t, (double)i); ST32(t + 8, 0); ST32(t + 0xC, K_REAL); }
/* (res, RValue a, RValue b) */
static uint64_t binop_rr(uint32_t esp, uint32_t edx, opfn op) {
    uint32_t res = LD32(esp), a = LD32(esp + 4), b = LD32(esp + 8);
    uint32_t t = (esp - 0x30) & ~7u, sp = t - 0x10;
    ST32(sp, a); rtn_401870_slow(sp, t, edx);
    ST32(sp, b); op(sp, t, edx);
    ST32(sp, t); rtn_401870_slow(sp, res, edx);
    op_free(sp, t, edx);
    return res | ((uint64_t)edx << 32);
}
/* (res, RValue a, int b) y (res, int a, RValue b): t1 = a o REAL(a), t2 = REAL(b) o b; t1 OP= t2 */
static uint64_t binop_ri(uint32_t esp, uint32_t edx, opfn op, int int_first) {
    uint32_t res = LD32(esp);
    uint32_t t1 = (esp - 0x40) & ~7u, t2 = t1 + 0x10, sp = t1 - 0x10;
    if (int_first) { ST32(sp, LD32(esp + 8)); rtn_401870_slow(sp, t2, edx); op_real(t1, (int32_t)LD32(esp + 4)); }
    else { op_real(t2, (int32_t)LD32(esp + 8)); ST32(sp, LD32(esp + 4)); rtn_401870_slow(sp, t1, edx); }
    ST32(sp, t2); op(sp, t1, edx);
    ST32(sp, t1); rtn_401870_slow(sp, res, edx);
    op_free(sp, t1, edx); op_free(sp, t2, edx);
    return res | ((uint64_t)edx << 32);
}
uint64_t rtn_408070_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)ecx; return binop_rr(esp, edx, rtn_4084b0_slow); } /* a + b */
uint64_t rtn_408610_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)ecx; return binop_rr(esp, edx, rtn_408d20_slow); } /* a - b */
uint64_t rtn_441c20_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)ecx; return binop_ri(esp, edx, rtn_441fd0_slow, 0); } /* a * int */
uint64_t rtn_441ea0_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)ecx; return binop_ri(esp, edx, rtn_441fd0_slow, 1); } /* int * b */
uint64_t rtn_441d70_slow(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)ecx; return binop_ri(esp, edx, rtn_408d20_slow, 1); } /* int - b */

/* 0x554A750 YYCreateString(RValue *out, const char *s) cdecl; devuelve out.
   RefString = operator new(12); str = YYStrDup(s, &size) (0x5542260: strlen, Alloc(len+1),
   memcpy; NULL -> size 0 y str NULL; su candado esta vacio); refcount = 1; out = {RefString, kind 1}.
   No toca flags ni la palabra alta del valor. Si new devuelve 0, out->ptr = 0. */
/* Textos constantes compartidos: los switch de texto y las comparaciones con literales crean, comparan y sueltan un texto
   nuevo en cada caso (get_ingame_sprite: decenas por llamada). Si el origen esta en la imagen del .exe, se reutiliza un
   RefString ya hecho: la tabla guarda una referencia propia (nunca llega a 0) y cada acierto suma una. Los literales estan
   en .data (escribible): en cada acierto se comprueba que el texto sea el mismo; si no, se hace uno nuevo. */
uint32_t g_str_n[3];  /* compartidos, creados, distintos */
static struct { uint32_t src, s, len; } str_tab[4096];
uint64_t rtn_554a750_slow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx;
    uint32_t out = LD32(esp), src = LD32(esp + 4);
    uint32_t x = src - g_delta, slot = 0xFFFFFFFFu;
    if (src && x >= 0x57bd000u && x < 0x62a1e44u) {
        slot = (x * 2654435761u) >> 20;
        if (str_tab[slot].src == src) {
            uint32_t s = str_tab[slot].s, len = str_tab[slot].len;
            if (!memcmp(P(LD32(s)), P(src), len + 1)) {
                ST32(s + 4, LD32(s + 4) + 1); ST32(out, s); ST32(out + 0xC, K_STRING); g_str_n[0]++;
                return out | ((uint64_t)edx << 32);
            }
            g_str_n[2]++;
            /* el texto de origen cambio: se suelta la referencia de la tabla */
            uint32_t t = (esp - 64u) & ~15u, rv = t + 32; ST32(rv, s); ST32(rv + 4, 0); ST32(rv + 8, 0); ST32(rv + 12, K_STRING);
            ST32(t, rv); rtn_401680_slow(t, 0, 0); str_tab[slot].src = 0;
        }
    }
    uint32_t s = yy_new(esp - 16, 12);
    if (s) {
        uint32_t len = src ? (uint32_t)strlen((const char *)P(src)) : 0, p = 0;
        ST32(s + 8, len);
        if (src) { p = yy_alloc(esp - 16, len + 1); memcpy(P(p), P(src), len + 1); }
        ST32(s, p);
        ST32(s + 4, 1);
        if (slot != 0xFFFFFFFFu && !str_tab[slot].src && p) {  /* hueco libre: la tabla se queda una referencia */
            str_tab[slot].src = src; str_tab[slot].s = s; str_tab[slot].len = len; ST32(s + 4, 2); g_str_n[1]++;
        }
    }
    ST32(out, s);
    ST32(out + 0xC, K_STRING);
    return out | ((uint64_t)edx << 32);
}

int g_no_devmode = 1;  /* rt_native.h: sin la copia de ataques del modo desarrollador */

/* ver rt_native.h. YYRValue &f(self, other, result, argc, args). Se recuerdan numeros y cadenas; de una cadena
   (cuenta de referencias en +4) la tabla guarda una referencia propia. */
uint64_t f_ce5390(uint32_t, uint32_t, uint32_t);
uint32_t g_memo_dbg[4];  /* primera sin recordar: argc, tipo del argumento, tipo del resultado, valor */
uint32_t g_memo_n[3];  /* aciertos, calculos, sin recordar */
uint64_t rtn_ce5390(uint32_t esp, uint32_t ecx, uint32_t edx) {
    static struct { uint32_t age, kind; uint64_t val; } memo[17];
    uint32_t res = LD32(esp + 8), arg = LD32(esp + 12) == 1 ? LD32(LD32(esp + 16)) : 0, k = 17;
    if (arg) {
        uint32_t t = RV_KIND(arg); double d = t == K_REAL || t == K_BOOL ? LDD(arg) : t == K_INT32 ? (double)(int32_t)LD32(arg) : -1;
        if (d >= 0 && d < 17 && d == (int)d) k = (uint32_t)d;
    }
    if (k < 17 && memo[k].age && memo[k].age++ < 128) {
        if (!((RV_KIND(res) - 1) & 0xFFFFFCu)) { ST32(esp - 4, res); rtn_401680_slow(esp - 4, ecx, edx); }  /* soltar lo que hubiera */
        if (memo[k].kind == K_STRING) { uint32_t s = (uint32_t)memo[k].val; if (s) ST32(s + 4, LD32(s + 4) + 1); }
        ST64(res, memo[k].val); ST32(res + 0xC, memo[k].kind); g_memo_n[0]++;
        return res;
    }
    uint64_t r = f_ce5390(esp - 4, ecx, edx); g_memo_n[1]++;
    uint32_t t = RV_KIND(res);
    if (k < 17 && (t == K_REAL || t == K_BOOL || t == K_INT64 || t == K_INT32 || t == K_STRING)) {
        if (t == K_STRING && LD32(res)) ST32(LD32(res) + 4, LD32(LD32(res) + 4) + 1);
        if (memo[k].kind == K_STRING && (uint32_t)memo[k].val) {  /* soltar la anterior */
            ST32(esp - 4, esp - 20); ST64(esp - 20, memo[k].val); ST32(esp - 8, K_STRING); rtn_401680_slow(esp - 4, ecx, edx);
        }
        memo[k].age = 1; memo[k].kind = t; memo[k].val = LD64(res);
    } else if (!g_memo_n[2]++) { g_memo_dbg[0] = LD32(esp + 12); g_memo_dbg[1] = arg ? RV_KIND(arg) : 99; g_memo_dbg[2] = t; g_memo_dbg[3] = arg ? (uint32_t)(int32_t)LDD(arg) : 0; }
    return r;
}

/* Siluetas para las colisiones precisas. data.win las trae a 1 bit por pixel; la original, la primera vez que un
   sprite choca, pasa TODOS sus fotogramas a 1 byte por pixel y los guarda para siempre (18 MB por combate y un
   tiron cada vez). Aqui solo el fotograma pedido, y por encima de MASK_MAX se sueltan los menos usados.
   CSprite: +4 fotogramas con silueta, +8 tabla {bytes, puntero}, +0x24 datos a 1 bit, +0x50/+0x54 ancho y alto,
   +0x6c siluetas en los datos, +0x7f hay siluetas, +0x83 una por fotograma.
   OJO: con +0x7f a 0 el motor da el sprite por macizo (choca el rectangulo entero): hay que ponerlo a 1, y saber
   aparte que tablas son nuestras y pueden tener fotogramas sin preparar (own[]). */
#define MASK_MAX (10u << 20)
uint64_t f_559cbe0(uint32_t, uint32_t, uint32_t), f_559c800(uint32_t, uint32_t, uint32_t);
static struct { uint32_t spr, arr, i, p, n, used, src; } mk[2048]; static struct { uint32_t spr, arr, src; } own[8192];
#define MK_TAG(q, n) ((q) + (((n) + 3u) & ~3u))  /* tras la silueta, su puesto en mk[] */
static int mk_ours(uint32_t k) { return LD32(mk[k].spr + 8) == mk[k].arr && LD32(mk[k].spr + 0x24) == mk[k].src && LD32(mk[k].arr + 8u * mk[k].i + 4) == mk[k].p; }
static uint32_t nmk, mk_bytes, mk_clock;
static void mask_drop(uint32_t sp, uint32_t k) {
    uint32_t e = mk[k].arr + 8u * mk[k].i;
    if (mk_ours(k)) {  /* sigue siendo suya */
        ST32(sp, mk[k].p); f_559c800(sp - 4, 0, 0); ST32(e, 0); ST32(e + 4, 0);
    }
    mk_bytes -= mk[k].n; mk[k] = mk[--nmk];
    if (k < nmk && mk_ours(k)) ST32(MK_TAG(mk[k].p, mk[k].n), k);
}
uint64_t rtn_5641bc0(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t s = ecx, cnt = LD32(s + 0x6c), src = LD32(s + 0x24), sp = esp - 64, save = g_esp; (void)edx;
    if (!cnt || !src) return 0;
    uint32_t o = (s >> 4) * 2654435761u >> 19, t0 = LD32(s + 8);
    if (LD8(s + 0x7f) == 1) { if (own[o].spr != s || own[o].arr != t0 || own[o].src != src) return 0; }
    else if (own[o].spr && own[o].spr != s) {  /* puesto ocupado por otro sprite (muy raro): la original, con todos los fotogramas */
        uint64_t f_5641bc0(uint32_t, uint32_t, uint32_t); f_5641bc0(esp - 4, ecx, edx); g_esp = save; return 0;
    }
    uint32_t w = LD32(s + 0x50), h = LD32(s + 0x54), n = w * h, row = (w + 7) >> 3, a = LD32(s + 8);
    if (LD8(s + 0x7f) != 1) {
        ST32(s + 8, 0); ST32(sp, s + 8); ST32(sp + 4, cnt * 8); ST32(sp + 8, D(0x5aab994u)); ST32(sp + 12, 0x241);
        f_559cbe0(sp - 4, 0, 0); a = LD32(s + 8); memset(P(a), 0, cnt * 8);
        ST32(s + 4, cnt); ST8(s + 0x83, cnt == LD32(s + 0x4c)); ST8(s + 0x7f, 1); own[o].spr = s; own[o].arr = a; own[o].src = src;
    }
    int32_t i = (int32_t)LD32(esp) % (int32_t)cnt; if (i < 0) i += (int32_t)cnt;
    uint32_t e = a + 8u * (uint32_t)i, p = LD32(e + 4); mk_clock++;
    if (p) {
        uint32_t k = LD32(MK_TAG(p, n)); if (k < nmk && mk[k].p == p) mk[k].used = mk_clock;
        g_esp = save; return 0;
    }
    while (nmk && (mk_bytes + n > MASK_MAX || nmk >= 2048)) {
        uint32_t k = 0; for (uint32_t j = 1; j < nmk; j++) if (mk[j].used < mk[k].used) k = j;
        if (mk[k].used + 4 >= mk_clock) break;  /* la pareja que se esta comparando */
        mask_drop(sp, k);
    }
    ST32(sp, e + 4); ST32(sp + 4, MK_TAG(0u, n) + 4); ST32(sp + 8, D(0x5aab994u)); ST32(sp + 12, 0x247); f_559cbe0(sp - 4, 0, 0);
    p = LD32(e + 4); ST32(e, n);
    ST32(MK_TAG(p, n), nmk); const uint8_t *q = P(src + (uint32_t)i * row * h); uint8_t *d = P(p);
    for (uint32_t y = 0; y < h; y++, q += row) for (uint32_t x = 0; x < w; x++) *d++ = (q[x >> 3] >> (7 - (x & 7))) & 1;
    if (nmk < 2048) { mk[nmk].spr = s; mk[nmk].arr = a; mk[nmk].i = (uint32_t)i; mk[nmk].p = p; mk[nmk].n = n; mk[nmk].src = src; mk[nmk++].used = mk_clock; mk_bytes += n; }
    g_esp = save; return 0;
}
