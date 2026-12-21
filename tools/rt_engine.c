#include <stdlib.h>
#ifndef __vita__
void h2_log(const char *fmt, ...);
#endif
/* Funciones pequenas del motor de GameMaker que el juego llama miles de veces por fotograma, en C nativo.
   Mismo convenio que las traducidas. tools/engine_over.sh cambia el nombre de la original a orig_XXXX en su .o
   (sin volver a traducir ni compilar el juego) y el enlace usa estas; los casos raros llaman a la original.
   Las que tocan el gestor de memoria solo cambian en la Vita (alli hay un unico hilo). */
#include <string.h>
#include "rt_native.h"
#define ORIG(a) extern uint64_t orig_##a(uint32_t, uint32_t, uint32_t)
#define FN(a) ORIG(a); uint64_t f_##a(uint32_t esp, uint32_t ecx, uint32_t edx)

static inline int rv_heavy(uint32_t rv) { return !((LD32(rv + 0xC) - 1) & 0xFFFFFCu); }  /* cadena, array, puntero u objeto */

/* CallLegacyFunction(self, other, RValue &res, argc, id, RValue **args): puente del GML a las integradas */
FN(5549fd0) {
    uint32_t res = LD32(esp + 12), argc = LD32(esp + 16), ent = LD32(D(0x6063b90u)) + LD32(esp + 20) * 0x4Cu, av = LD32(esp + 24);
    uint32_t a = (esp - 64u - 16u * argc) & ~15u, sp = a - 32u;
    for (uint32_t i = 0; i < argc; i++) memcpy(P(a + 16u * i), P(LD32(av + 4u * i)), 16);
    if (rv_heavy(res)) { ST32(sp, res); rtn_401680_slow(sp, ecx, edx); }
    ST32(res + 8, 0); ST32(res + 12, 5); ST32(res, 0);
    uint32_t prev = LD32(D(0x604ba5cu)); ST32(D(0x604ba5cu), ent);
    ST32(sp, res); ST32(sp + 4, LD32(esp + 4)); ST32(sp + 8, LD32(esp + 8)); ST32(sp + 12, argc); ST32(sp + 16, a);
    dispatch(LD32(ent + 0x40))(sp - 4, ent, edx);
    ST32(D(0x604ba5cu), prev);
    g_esp = esp + 4; return res;
}

/* tabla de variables de una instancia (CHashMap<int, RValue *>, entradas de 12 bytes {valor, clave, hash}) */
static inline uint32_t hfind(uint32_t m, uint32_t key) {
    uint32_t h = (1u - key * 0x61c8864fu) & 0x7FFFFFFFu, mask = LD32(m + 8), arr = LD32(m + 16), n = LD32(m), i = h & mask;
    for (int32_t d = 0;; d++) {
        uint32_t e = LD32(arr + i * 12u + 8);
        if (!e) return 0xFFFFFFFFu;
        if (e == h) return i;
        if (d > (int32_t)((n - (e & mask) + i) & mask)) return 0xFFFFFFFFu;
        i = (i + 1) & mask;
    }
}
FN(5543e70) { uint32_t r = hfind(ecx, LD32(LD32(esp + 4))); g_esp = esp + 8; return r | ((uint64_t)edx << 32); }
/* tabla de eventos de los objetos (clave de 64 bits, entradas de 24 bytes {valor, ?, clave, hash}): posicion o -1. La original
   multiplicaba 64 x 64 bits con una funcion aparte; se busca en cada evento lanzado, tambien en los que el objeto no tiene. */
FN(562c4b0) {
    uint32_t kp = LD32(esp + 4), lo = LD32(kp), hi = LD32(kp + 4), mask = LD32(ecx + 8), arr = LD32(ecx + 16), n = LD32(ecx), r = 0xFFFFFFFFu;
    uint32_t h = ((uint32_t)((((uint64_t)hi << 32 | lo) * 0x9e3779b97f4a7c55ull) >> 32) + 1u) & 0x7FFFFFFFu, i = h & mask;
    for (int32_t d = 0;; d++) {
        uint32_t p = arr + i * 24u, e = LD32(p + 16);
        if (!e) break;
        if (e == h && LD32(p + 8) == lo && LD32(p + 12) == hi) { r = i; break; }
        if ((int32_t)((n - (mask & e) + i) & mask) < d) break;
        i = (i + 1) & mask;
    }
#ifdef CMP_EV
    { static uint32_t c, bad; uint32_t o = (uint32_t)orig_562c4b0(esp, ecx, edx); bad += o != r; if (++c % 500000 == 0) h2_log("EVENTOS: %u busquedas, %u distintas\n", c, bad); }
#endif
    g_esp = esp + 8; return r | ((uint64_t)edx << 32);
}
/* RValue *YYObjectBase::InternalGetYYVarRef(id): thiscall, ret 4; si no existe, la original la crea */
FN(5553410) {
    uint32_t m = LD32(ecx + 0x2C), i;
    if (m && (i = hfind(m, LD32(esp + 4))) != 0xFFFFFFFFu) { uint32_t v = LD32(LD32(m + 16) + i * 12u); g_esp = esp + 8; return v; }
    return orig_5553410(esp, ecx, edx);
}

/* lo que el traductor pone en lugar de `push id; call [vtabla+4]` (x86rt.h). Las de global se recuerdan: sus RValue no se
   mueven. Son miles por fotograma. */
uint32_t yyref(uint32_t t, uint32_t self, uint32_t id, uint32_t esp) {
    static uint32_t gself, gv[16384];
    if (self == gself && id < 16384 && gv[id]) return gv[id];
    if (t == D(0x5553410u)) {
        uint32_t m = LD32(self + 0x2C), i;
        if (m && (i = hfind(m, id)) != 0xFFFFFFFFu) {
            uint32_t v = LD32(LD32(m + 16) + i * 12u);
            if (id < 16384 && self == LD32(D(0x604a8d8u))) { if (self != gself) { memset(gv, 0, sizeof gv); gself = self; } gv[id] = v; }
            return v;
        }
    }
    ST32(esp - 4, id); return (uint32_t)dispatch(t)(esp - 8, self, 0);
}

/* numeros: YYGetInt64(RValue *), YYGetInt32(RValue *, i) y YYGetFloat(RValue *, i) */
static inline int d2l(double v, int64_t *r) {
    if (v > -2147483000.0 && v < 2147483000.0) { *r = (int32_t)v; return 1; }
    if (v > -9.2e18 && v < 9.2e18) { *r = (int64_t)v; return 1; }
    return 0;
}
FN(55576c0) {
    uint32_t rv = LD32(esp + 4), k = RV_KIND(rv); int64_t r;
    if (k == K_REAL || k == K_BOOL) { if (!d2l(LDD(rv), &r)) return orig_55576c0(esp, ecx, edx); }
    else if (k == K_INT64) r = (int64_t)LD64(rv);
    else if (k == K_INT32) r = (int32_t)LD32(rv);
    else return orig_55576c0(esp, ecx, edx);
    g_esp = esp + 4; return (uint64_t)r;
}
FN(55590a0) {
    uint32_t rv = LD32(esp + 4) + 16u * LD32(esp + 8), k = RV_KIND(rv); int64_t r;
    if (k == K_REAL || k == K_BOOL) { if (!d2l(LDD(rv), &r)) return orig_55590a0(esp, ecx, edx); }
    else if (k == K_INT64 || k == K_INT32) r = (int32_t)LD32(rv);
    else return orig_55590a0(esp, ecx, edx);
    g_esp = esp + 4; return (uint64_t)r;
}
FN(5558f80) {
    uint32_t rv = LD32(esp + 4) + 16u * LD32(esp + 8), k = RV_KIND(rv);
    if (k == K_REAL || k == K_BOOL) FPUSH((double)(float)LDD(rv));
    else if (k == K_INT32) FPUSH((double)(float)(int32_t)LD32(rv));
    else return orig_5558f80(esp, ecx, edx);
    g_esp = esp + 4; return (uint64_t)edx << 32;
}
/* ldiv(a, b): cociente en eax, resto en edx (indices de arrays: i / 32000) */
FN(5780ea8) {
    int32_t a = (int32_t)LD32(esp + 4), b = (int32_t)LD32(esp + 8);
    if (!b || b == -1) return orig_5780ea8(esp, ecx, edx);
    g_esp = esp + 4; return (uint32_t)(a / b) | ((uint64_t)(uint32_t)(a % b) << 32);
}
/* marcas de tiempo del depurador de GameMaker (entrar y salir de una zona): nadie las lee */
FN(56062c0) { (void)ecx; g_esp = esp + 4; return (uint64_t)edx << 32; }
FN(5606040) { (void)ecx; g_esp = esp + 4; return (uint64_t)edx << 32; }

/* ---- arrays y listas: cada paso del juego crea, rellena y tira cientos de arrays de 4 numeros ---- */
static uint32_t call(uint64_t (*f)(uint32_t, uint32_t, uint32_t), uint32_t sp, uint32_t ecx) { return (uint32_t)f(sp - 4, ecx, 0); }
extern uint64_t f_559c640(uint32_t, uint32_t, uint32_t), f_559c800(uint32_t, uint32_t, uint32_t), f_556a3d0(uint32_t, uint32_t, uint32_t),
    f_554a320(uint32_t, uint32_t, uint32_t), f_554a660(uint32_t, uint32_t, uint32_t), f_554a250(uint32_t, uint32_t, uint32_t);
static uint32_t yalloc(uint32_t esp, uint32_t n) { uint32_t sp = (esp - 48u) & ~15u; ST32(sp, n); ST32(sp + 4, D(0x5a33a94u)); ST32(sp + 8, 0x244); ST32(sp + 12, 1); return call(f_559c640, sp, 0); }
static void yfree(uint32_t esp, uint32_t p) { if (p) { uint32_t sp = (esp - 48u) & ~15u; ST32(sp, p); call(f_559c800, sp, 0); } }
/* array {usos, filas, duena, ?, numero de filas}, fila {n, datos}: uno de una fila con esos n valores sin memoria propia */
/* reserva de arrays de una fila de 4 ya soltados por rt_array_release: evita 3 pedidas y 3 liberaciones por array */
static uint32_t ap_h[64], ap_r[64], ap_d[64], ap_n; uint32_t g_ap_hit, g_ap_new;
static void array_new(uint32_t esp, uint32_t res, uint32_t owner, uint32_t n, const uint32_t *src) {
    uint32_t h, rows, d;
    if (n == 4 && ap_n) { ap_n--; h = ap_h[ap_n]; rows = ap_r[ap_n]; d = ap_d[ap_n]; g_ap_hit++; }
    else { h = yalloc(esp, 0x14); rows = yalloc(esp, 8); d = yalloc(esp, 16u * n); g_ap_new++; }
    ST32(h, 1); ST32(h + 4, rows); ST32(h + 8, owner); ST32(h + 12, 0); ST32(h + 16, 1); ST32(rows, n); ST32(rows + 4, d);
    for (uint32_t i = 0; i < n; i++) memcpy(P(d + 16u * i), P(src[i]), 16);
    ST32(res + 8, 0); ST32(res + 12, 2); ST32(res, h);
}
/* soltar el array de una variable (la parte de array de YYFree) */
void rt_array_release(uint32_t esp, uint32_t rv) {
    uint32_t a = LD32(rv); if (!a) return;
    ST32(a, LD32(a) - 1); if (LD32(a + 8) == rv) ST32(a + 8, 0);
    if ((int32_t)LD32(a) > 0) return;
    uint32_t rows = LD32(a + 4), n = LD32(a + 16);
    if (n == 1 && LD32(rows) == 4 && ap_n < 64) {  /* a la reserva */
        uint32_t d = LD32(rows + 4);
        for (uint32_t q = d; q < d + 64; q += 16) if (rv_heavy(q)) { uint32_t sp = (esp - 48u) & ~15u; ST32(sp, q); rtn_401680_slow(sp, 0, 0); ST32(q + 8, 0); ST32(q + 12, 5); ST32(q, 0); }
        ap_h[ap_n] = a; ap_r[ap_n] = rows; ap_d[ap_n] = d; ap_n++; ST32(rv, 0); return;
    }
    for (uint32_t i = 0; (int32_t)i < (int32_t)n; i++) {
        uint32_t d = LD32(rows + 8 * i + 4), e = d + 16u * LD32(rows + 8 * i);
        for (uint32_t q = d; q < e; q += 16) if (rv_heavy(q)) { uint32_t sp = (esp - 48u) & ~15u; ST32(sp, q); rtn_401680_slow(sp, 0, 0); ST32(q + 8, 0); ST32(q + 12, 5); ST32(q, 0); }
        ST32(rows + 8 * i + 4, 0); yfree(esp, d);
    }
    ST32(a + 4, 0); yfree(esp, rows); yfree(esp, a); ST32(rv, 0);
}
/* @@NewGMLArray@@(res, self, other, argc, args) */
FN(55de5b0) {
    uint32_t res = LD32(esp + 4), n = LD32(esp + 16), a = LD32(esp + 20), src[16];
    if (n - 1 >= 16) return orig_55de5b0(esp, ecx, edx);
    for (uint32_t i = 0; i < n; i++) { src[i] = a + 16 * i; if (rv_heavy(src[i])) return orig_55de5b0(esp, ecx, edx); }
    array_new(esp, res, res, n, src); g_esp = esp + 4; return 0;
}
/* array[i] = valor (array, valor, indice), sin crecer y sin memoria propia en ninguno de los dos */
FN(55580c0) {
    uint32_t a = LD32(LD32(esp + 4)), v = LD32(esp + 8), i = LD32(esp + 12);
    if (i < 32000u && (int32_t)LD32(a + 16) > 0 && !rv_heavy(v)) {
        uint32_t r = LD32(a + 4);
        if (i < LD32(r)) { uint32_t q = LD32(r + 4) + 16 * i, k = RV_KIND(v); if (!rv_heavy(q) && (k == K_REAL || k == K_BOOL || k == K_INT64)) { memcpy(P(q), P(v), 16); g_esp = esp + 4; return 0; } }
    }
    return orig_55580c0(esp, ecx, edx);
}
/* CDS_List {tabla, n, sitio, datos}::Clear(), si solo guarda numeros */
FN(556ca90) {
    uint32_t n = LD32(ecx + 4), d = LD32(ecx + 12);
    if ((int32_t)n > 0) {
        if (n > 64) return orig_556ca90(esp, ecx, edx);
        for (uint32_t i = 0; i < n; i++) if (rv_heavy(d + 16 * i) || (LD32(d + 16 * i + 12) & 0xC0000000u)) return orig_556ca90(esp, ecx, edx);
        for (uint32_t i = 0; i < n; i++) { ST32(d + 16 * i + 8, 0); ST32(d + 16 * i + 12, 5); ST32(d + 16 * i, 0); }
    }
    ST32(ecx + 4, 0); g_esp = esp + 4; return 0;
}
static inline int num_int(uint32_t rv, int32_t *o) { uint32_t k = RV_KIND(rv); if (k != K_REAL && k != K_BOOL) return 0; double v = LDD(rv); if (!(v >= 0 && v < 1e9)) return 0; *o = (int32_t)v; return *o == v; }
static inline uint32_t ds_list(int32_t h) { return h >= 0 && h < (int32_t)LD32(D(0x6051c24u)) ? LD32(LD32(D(0x6051c20u)) + 4u * (uint32_t)h) : 0; }
static void set_real(uint32_t rv, double v) { ST32(rv + 8, 0); ST32(rv + 12, 0); STD(rv, v); }

/* instance_loop(a): a = [instancia, i, n, lista]; pasa a la siguiente y dice si la hay */
FN(34c9760) {
    uint32_t res = LD32(esp + 12), av = LD32(esp + 20); int32_t i, n, h;
    if ((int32_t)LD32(esp + 16) < 1) return orig_34c9760(esp, ecx, edx);
    uint32_t rv = LD32(av), a;
    if (RV_KIND(rv) != K_ARRAY || !(a = LD32(rv)) || (int32_t)LD32(a + 16) < 1 || rv_heavy(res)) return orig_34c9760(esp, ecx, edx);
    uint32_t row = LD32(a + 4), d = LD32(row + 4);
    if (LD32(row) < 4 || rv_heavy(d) || !num_int(d + 16, &i) || !num_int(d + 32, &n) || !num_int(d + 48, &h)) return orig_34c9760(esp, ecx, edx);
    if (i >= n) { set_real(d, -4.0); set_real(res, 0.0); g_esp = esp + 4; return res; }
    uint32_t l = ds_list(h); if (!l || i >= (int32_t)LD32(l + 4)) return orig_34c9760(esp, ecx, edx);
    uint32_t e = LD32(l + 12) + 16u * (uint32_t)i; if (RV_KIND(e) != K_INT64) return orig_34c9760(esp, ecx, edx);
    set_real(d + 16, i + 1.0);
    ST32(d, LD32(e)); ST32(d + 4, 0); ST32(d + 8, 0); ST32(d + 12, K_INT64);
    set_real(res, 1.0); g_esp = esp + 4; return res;
}

/* __with_sync(objeto): lista de sus instancias ordenada por (numero de sincronia << 32 | id), sacada de una cola de listas
   reutilizables. Devuelve [-4, 0, n, lista] para instance_loop. */
static void builtin(uint32_t sp, uint32_t id, uint32_t res, uint32_t self, uint32_t other, uint32_t argc, uint32_t args) {
    uint32_t ent = LD32(D(0x6063b90u)) + LD32(id) * 0x4Cu, prev = LD32(D(0x604ba5cu)); ST32(D(0x604ba5cu), ent);
    ST32(sp, res); ST32(sp + 4, self); ST32(sp + 8, other); ST32(sp + 12, argc); ST32(sp + 16, args); dispatch(LD32(ent + 0x40))(sp - 4, ent, 0);
    ST32(D(0x604ba5cu), prev);
}
static uint32_t yyvar(uint32_t esp, uint32_t in, uint32_t i) {  /* variable i de una instancia, o de global */
    uint32_t v = LD32(in + 4), sp = (esp - 48u) & ~15u; if (v) return v + 16u * i;
    ST32(sp, i); return (uint32_t)dispatch(LD32(LD32(in) + 4))(sp - 4, in, 0);
}
static inline uint32_t obj_find(uint32_t id);
static uint32_t ev_find(uint32_t o, uint32_t type, uint32_t num);
/* AdvanceGameFrame llama 5 veces a __with_sync(0), siempre y en el mismo orden, solo para lanzar a cada instancia sincronizada
   event_user(0..4), y casi ninguna lo tiene (en la seleccion de personaje, 149 por vuelta). Si el que llama a __with_sync es ese
   script, la lista lleva solo las que tienen el evento; a las demas no les hacia nada. La vuelta se cuenta: en la Vita los scripts
   no apuntan su linea. En el PC si (0x23, 0x27, 0x2b, 0x2f y 0x33), y g_adv_n[2] cuenta las veces que no cuadra. */
static int adv_k = -1;
FN(2b63ac0) { int o = adv_k; adv_k = 0; uint64_t r = orig_2b63ac0(esp, ecx, edx); adv_k = o; return r; }
static int adv_event(int32_t obj) {
    static uint32_t name; extern uint32_t g_adv_n[3]; uint32_t t = LD32(D(0x604a560u)), n;
    if (adv_k < 0 || adv_k > 4 || obj || !t || !(n = LD32(t + 4))) return -1;
    if (n != name) { if (strcmp(P(n), "gml_Script_AdvanceGameFrame")) return -1; name = n; }
#ifndef __arm__
    if (LD32(t + 8) != 0x23u + 4u * (uint32_t)adv_k) g_adv_n[2]++;
#endif
    return adv_k++;
}
uint32_t g_adv_n[3];  /* instancias que quedan en la lista y que se ahorran */
static int adv_keep(uint32_t in, int k) {
    if (k < 0) return 1;
    uint32_t o = obj_find(LD32(in + 0x7C)); int r = o && ev_find(o, 7, 10u + (uint32_t)k); g_adv_n[!r]++; return r;
}
static inline void sync_add(uint32_t sp, uint32_t l, uint32_t ar, uint32_t in) {  /* a la lista: sincronia << 32 | id */
    uint32_t v = LD32(in + 4) ? LD32(in + 4) + 16u * 0x22 : yyref(LD32(LD32(in) + 4), in, 0x22, sp), n = LD32(l + 4), e = LD32(l + 12) + 16 * n;
    ST32(sp, v); int64_t b = (int64_t)f_55576c0(sp - 4, 0, 0), a = (int32_t)LD32(in + 0x78);
    ST64(ar, (uint64_t)a | (uint64_t)b << 32); ST32(ar + 8, 0); ST32(ar + 12, K_INT64);
    if ((int32_t)n < (int32_t)LD32(l + 8) && !rv_heavy(e)) { memcpy(P(e), P(ar), 16); ST32(l + 4, n + 1); } else { ST32(sp, ar); call(f_556a3d0, sp, l); }
}
FN(34c7280) {
    uint32_t self = LD32(esp + 4), other = LD32(esp + 8), res = LD32(esp + 12), g = LD32(D(0x604a8d8u)), av = LD32(esp + 20); int32_t obj, h;
    if ((int32_t)LD32(esp + 16) < 1 || rv_heavy(res) || !num_int(LD32(av), &obj) || obj >= 100000) { adv_k = 9; return orig_34c7280(esp, ecx, edx); }  /* 9: sin contar esta vuelta no se filtra ninguna mas */
    uint32_t q = yyvar(esp, g, 0x185c), q2 = yyvar(esp, g, 0x185d);
    if (rv_heavy(q) || rv_heavy(q2)) { adv_k = 9; return orig_34c7280(esp, ecx, edx); }
    uint32_t fr = (esp - 160u) & ~15u, tmp = fr, ar = fr + 16, it = fr + 64, ps = fr + 80, sp = fr - 64;  /* tmp: lista; ar: 3 valores */
    memcpy(P(ar), P(q), 16); ST32(tmp + 8, 0); ST32(tmp + 12, 5); ST32(tmp, 0); ST32(tmp + 4, 0);
    builtin(sp, D(0x5fb41c4u), tmp, self, other, 1, ar);
    uint32_t l; int ak;
    if (!num_int(tmp, &h) || !(l = ds_list(h))) { adv_event(obj); return orig_34c7280(esp, ecx, edx); }  /* cola vacia (las primeras veces): la original crea la lista */
    ak = adv_event(obj);
    call(f_556ca90, sp, l);
    if ((int32_t)LD32(D(0x6071a58u)) > 0 || (int32_t)LD32(D(0x6071a30u)) > 0) {  /* instancias pendientes: con el with del motor */
        ST32(ps, self); ST32(ps + 4, other);
        ST32(sp, it); ST32(sp + 4, ps); ST32(sp + 8, ps + 4); ST32(sp + 12, (uint32_t)obj);
        if ((int32_t)call(f_554a320, sp, 0) > 0) do {
            if (adv_keep(LD32(ps), ak)) sync_add(sp, l, ar, LD32(ps));
            ST32(sp, it); ST32(sp + 4, ps); ST32(sp + 8, ps + 4);
        } while (call(f_554a660, sp, 0) & 0xFF);
        ST32(sp, it); ST32(sp + 4, ps); ST32(sp + 8, ps + 4); call(f_554a250, sp, 0);
    } else {
        uint32_t o = obj_find((uint32_t)obj), k, in;
        if (o) for (k = LD32(o + 0x44); k && (in = LD32(k + 8)); k = LD32(k)) if (!(LD32(in + 0x74) & 3) && adv_keep(in, ak)) sync_add(sp, l, ar, in);
    }
    uint32_t n = LD32(l + 4), tr = ar + 32;  /* tr: resultado que nadie usa */
    ST32(tr + 8, 0); ST32(tr + 12, 5); ST32(tr, 0);
    if (n > 1) {
        uint32_t d = LD32(l + 12);
        uint32_t kd = RV_KIND(D(0x6047008u));
        if (n <= 512 && (kd == K_REAL || kd == K_BOOL)) {  /* numeros distintos: por insercion (las selecciones de personaje tienen cientos de botones) */
            int up = LDD(D(0x6047008u)) > 0.5; int64_t f = (int64_t)LD64(d), z = (int64_t)LD64(d + 16 * (n - 1));
            if (up ? f > z : f < z) for (uint32_t a = 0, b = n - 1; a < b; a++, b--) { uint64_t t = LD64(d + 16 * a); ST64(d + 16 * a, LD64(d + 16 * b)); ST64(d + 16 * b, t); }  /* al reves: se da la vuelta */
            for (uint32_t i = 1; i < n; i++) {
                int64_t v = (int64_t)LD64(d + 16 * i); uint32_t m = i;
                while (m && (up ? (int64_t)LD64(d + 16 * m - 16) > v : (int64_t)LD64(d + 16 * m - 16) < v)) { ST64(d + 16 * m, LD64(d + 16 * m - 16)); m--; }
                if (m != i) ST64(d + 16 * m, (uint64_t)v);
            }
#ifdef CMP_EV
            { static uint32_t c, bad, big; static uint64_t cp[512]; for (uint32_t i = 0; i < n; i++) cp[i] = LD64(d + 16 * i);
              memcpy(P(ar), P(tmp), 16); memcpy(P(ar + 16), P(D(0x6047008u)), 16); builtin(sp, D(0x5fb4104u), tr, self, other, 2, ar);
              for (uint32_t i = 0; i < n; i++) if (cp[i] != LD64(d + 16 * i) || RV_KIND(d + 16 * i) != K_INT64) { bad++; break; }
              if (n > big) big = n;
              if (++c % 5000 == 0) h2_log("ORDEN: %u listas, %u distintas, la mayor de %u, tipo %u\n", c, bad, big, kd); }
#endif
        } else { memcpy(P(ar), P(tmp), 16); memcpy(P(ar + 16), P(D(0x6047008u)), 16); builtin(sp, D(0x5fb4104u), tr, self, other, 2, ar); }
    }
    memcpy(P(ar), P(q2), 16); memcpy(P(ar + 16), P(tmp), 16); builtin(sp, D(0x5fb41b4u), tr, self, other, 2, ar);
    set_real(ar, n); uint32_t src[4] = {D(0x5f69d08u), D(0x6047008u), ar, tmp};
    array_new(sp, res, 0, 4, src); g_esp = esp + 4; return res;
}

/* is_gameplay_room(): solo lee una variable del motor (var_get de la id en 0x5faaff4, la sala) y la compara con numeros fijos.
   Se guarda el resultado de la original por valor (0..1023); otro tipo de valor, la original. */
extern uint64_t f_554b070(uint32_t, uint32_t, uint32_t);
static uint8_t igr_k[1024]; static uint32_t igr_v[1024][4]; uint32_t g_igr_n[2];
FN(2272980) {
    uint32_t res = LD32(esp + 12), fr = (esp - 96u) & ~15u, tmp = fr, sp = fr - 64;
    if (rv_heavy(res)) return orig_2272980(esp, ecx, edx);
    ST32(tmp, 0); ST32(tmp + 4, 0); ST32(tmp + 8, 0); ST32(tmp + 12, 5);
    ST32(sp, LD32(esp + 4)); ST32(sp + 4, LD32(D(0x5faaff4u))); ST32(sp + 8, 0x80000000u); ST32(sp + 12, tmp); f_554b070(sp - 4, 0, 0);
    double v; int32_t r;
    if (RV_KIND(tmp) != K_REAL || (v = LDD(tmp), !(v >= 0 && v < 1024)) || (r = (int32_t)v) != v) {
        if (rv_heavy(tmp)) { ST32(sp, tmp); rtn_401680_slow(sp, 0, 0); }
        return orig_2272980(esp, ecx, edx);
    }
    if (igr_k[r]) { memcpy(P(res), igr_v[r], 16); g_igr_n[0]++; g_esp = esp + 4; return res; }
    uint64_t o = orig_2272980(esp, ecx, edx);
    if (RV_KIND(res) == K_REAL) { memcpy(igr_v[r], P(res), 16); igr_k[r] = 1; } g_igr_n[1]++;
    return o;
}

/* gtxt(clave, args...): busca el texto traducido y cambia %1..%4 por los argumentos. Depende solo de los argumentos y de los
   textos cargados (gtxt_init vacia la tabla; gtxt_on_off solo lee). Se guarda el texto de la original por argumentos (textos y
   numeros, hasta 5); la tabla se queda una referencia de cada resultado. */
#define GT_N 1024
static struct { uint32_t h, len, s; uint8_t *k; } gt_tab[GT_N]; uint32_t g_gt_n[3];
static void gt_drop(uint32_t esp, uint32_t s) { uint32_t t = (esp - 96u) & ~15u, rv = t + 32; ST32(rv, s); ST32(rv + 4, 0); ST32(rv + 8, 0); ST32(rv + 12, K_STRING); ST32(t, rv); rtn_401680_slow(t, 0, 0); }
static void gt_clear(uint32_t esp) { for (int i = 0; i < GT_N; i++) if (gt_tab[i].k) { gt_drop(esp, gt_tab[i].s); free(gt_tab[i].k); gt_tab[i].k = 0; } }
FN(310a780) { gt_clear(esp); return orig_310a780(esp, ecx, edx); }  /* gtxt_init */
FN(3112ad0) {
    uint32_t res = LD32(esp + 12), argc = LD32(esp + 16), av = LD32(esp + 20); static uint8_t key[2048]; uint32_t kl = 0;
    if (argc - 1 >= 5 || rv_heavy(res)) return orig_3112ad0(esp, ecx, edx);
    {   /* el texto tambien depende de global.language (0xdd9): si cambia, tabla nueva */
        static uint8_t lang[16]; uint8_t *l = P(yyvar((esp - 4096u) & ~15u, LD32(D(0x604a8d8u)), 0xdd9));
        if (memcmp(l, lang, 16)) { memcpy(lang, l, 16); gt_clear(esp - 4096u); }
    }
    for (uint32_t i = 0; i < argc; i++) {
        uint32_t a = LD32(av + 4 * i), k = RV_KIND(a);
        if (k == K_REAL) { if (kl + 9 > sizeof key) return orig_3112ad0(esp, ecx, edx); key[kl++] = 0; memcpy(key + kl, P(a), 8); kl += 8; }
        else if (k == K_STRING) {
            uint32_t rs = LD32(a), c = rs ? LD32(rs) : 0, n = c ? (uint32_t)strlen((const char *)P(c)) : 0;
            if (kl + 5 + n > sizeof key) return orig_3112ad0(esp, ecx, edx);
            key[kl++] = 1; memcpy(key + kl, &n, 4); kl += 4; if (n) memcpy(key + kl, P(c), n); kl += n;
        } else return orig_3112ad0(esp, ecx, edx);
    }
    uint32_t h = 2166136261u; for (uint32_t i = 0; i < kl; i++) h = (h ^ key[i]) * 16777619u;
    uint32_t sl = h & (GT_N - 1);
    if (gt_tab[sl].k && gt_tab[sl].h == h && gt_tab[sl].len == kl && !memcmp(gt_tab[sl].k, key, kl)) {
        uint32_t st = gt_tab[sl].s;
#ifndef __vita__
        static int cmp = -1; if (cmp < 0) cmp = getenv("H2_GTXTCMP") != NULL;
        if (cmp) {
            uint64_t o = orig_3112ad0(esp, ecx, edx); (void)o; uint32_t a = LD32(res), b = st;
            const char *x = RV_KIND(res) == K_STRING && a && LD32(a) ? (const char *)P(LD32(a)) : "", *y = LD32(b) ? (const char *)P(LD32(b)) : "";
            if (strcmp(x, y)) { g_gt_n[2]++; if (g_gt_n[2] < 20) h2_log("gtxt distinto: '%s' / '%s'\n", x, y); }
            if (rv_heavy(res)) { uint32_t t = (esp - 96u) & ~15u; ST32(t, res); rtn_401680_slow(t, 0, 0); }
        }
#endif
        ST32(st + 4, LD32(st + 4) + 1); ST32(res, st); ST32(res + 4, 0); ST32(res + 8, 0); ST32(res + 12, K_STRING); g_gt_n[0]++;
        g_esp = esp + 4; return res;
    }
    uint64_t o = orig_3112ad0(esp, ecx, edx); g_gt_n[1]++;
    if (RV_KIND(res) == K_STRING && LD32(res)) {
        uint32_t st = LD32(res);
        if (gt_tab[sl].k) { gt_drop(esp, gt_tab[sl].s); free(gt_tab[sl].k); gt_tab[sl].k = 0; }
        uint8_t *m = malloc(kl ? kl : 1);
        if (m) { memcpy(m, key, kl); gt_tab[sl].k = m; gt_tab[sl].h = h; gt_tab[sl].len = kl; gt_tab[sl].s = st; ST32(st + 4, LD32(st + 4) + 1); }
    }
    return o;
}

/* string_upper(res, self, other, argc, args): la original pasa cada letra por la CRT de Windows (idioma, cerrojos...), y los
   botones del menu y el mapa de historia lo repiten en cada imagen (24 ms de 30 en la Vita). El resultado solo depende del
   texto: se guarda el de la original, con una referencia propia, como en gtxt. */
#define SU_N 512
static struct { uint32_t h, s; char *k; } su_tab[SU_N]; uint32_t g_su_n[3];
FN(558b120) {
    uint32_t res = LD32(esp + 4), a = LD32(esp + 20), rs = (int32_t)LD32(esp + 16) >= 1 && RV_KIND(a) == K_STRING ? LD32(a) : 0, c = rs ? LD32(rs) : 0;
    if (!c || rv_heavy(res)) return orig_558b120(esp, ecx, edx);
    const char *t = (const char *)P(c); uint32_t h = 2166136261u, n = 0;
    for (; t[n]; n++) { if (n > 1023) return orig_558b120(esp, ecx, edx); h = (h ^ (uint8_t)t[n]) * 16777619u; }
    uint32_t sl = (h ^ h >> 13) & (SU_N - 1);
    if (su_tab[sl].k && su_tab[sl].h == h && !strcmp(su_tab[sl].k, t)) {
        uint32_t st = su_tab[sl].s; g_su_n[0]++;
#ifdef CMP_EV
        { static uint32_t n1, bad; uint32_t sv[4]; memcpy(sv, P(res), 16); orig_558b120(esp, ecx, edx);
          if (RV_KIND(res) != K_STRING || strcmp((const char *)P(LD32(LD32(res))), (const char *)P(LD32(st)))) { if (bad++ < 9) h2_log("MAYUSCULAS distinto: '%s'\n", t); }
          uint32_t q = (esp - 96u) & ~15u; ST32(q, res); rtn_401680_slow(q, 0, 0); memcpy(P(res), sv, 16);
          if (++n1 % 1000 == 0) h2_log("MAYUSCULAS: %u comparadas, %u distintas\n", n1, bad); }
#endif
        ST32(st + 4, LD32(st + 4) + 1); ST32(res, st); ST32(res + 12, K_STRING); g_esp = esp + 4; return 0;
    }
    char *k = malloc(n + 1); if (k) memcpy(k, t, n + 1);  /* antes de llamar: res puede ser el argumento */
    uint64_t o = orig_558b120(esp, ecx, edx); g_su_n[1]++;
    if (k && RV_KIND(res) == K_STRING && LD32(res)) {
        uint32_t st = LD32(res);
        if (su_tab[sl].k) { gt_drop(esp, su_tab[sl].s); free(su_tab[sl].k); }
        su_tab[sl].k = k; su_tab[sl].h = h; su_tab[sl].s = st; ST32(st + 4, LD32(st + 4) + 1);
    } else free(k);
    return o;
}

/* var_get(instancia, id, indice, salida): las variables integradas 0 (x), 1 (y) y 112 son el 70 % de las lecturas, y sus
   lectoras solo copian un float de la instancia o un entero global a double. Se hacen aqui si la tabla del motor apunta a
   esas lectoras; si no, la original. */
uint32_t g_vg_n[2];
FN(554b070) {
    uint32_t self = LD32(esp + 4), id = LD32(esp + 8), out = LD32(esp + 16);
    if (id == 0 || id == 1 || id == 112) {
        uint32_t g = LD32(D(0x604fac4u) + 16u * id);
        if (id < 2 ? g == D(id ? 0x55ce820u : 0x55ce790u) : g == D(0x55cd9d0u)) {
            double v = id < 2 ? (double)LDF(self + (id ? 0xA4u : 0xA0u)) : (double)(int32_t)LD32(D(0x6066780u));
            ST32(out + 12, 0); STD(out, v); g_vg_n[0]++; g_esp = esp + 4; return 1;
        }
    }
    g_vg_n[1]++; return orig_554b070(esp, ecx, edx);
}

/* ---- choque preciso entre dos sprites (CSprite::precise_collision). Argumentos: fotograma, caja, x, y, escalas y
   angulo de A (ecx), y lo mismo de B. Con algun giro, la original. */
static const uint8_t *col_mask(uint32_t s, int32_t f) {  /* NULL: macizo */
    if (!LD8(s + 0x7f)) return NULL;
    int32_t n = (int32_t)LD32(s + 4); if (n > 0) f %= n;
    if (f < 0) f += n;
    return P(LD32(LD32(s + 8) + 8u * (uint32_t)f + 4));
}
#define MAXW 2048
static int col_hit(uint32_t esp, uint32_t A, uint32_t B) {
    uint32_t ra = LD32(esp + 8), rb = LD32(esp + 0x28); int32_t q[4];
    for (int i = 0; i < 4; i++) { int32_t a = (int32_t)LD32(ra + 4u * i), b = (int32_t)LD32(rb + 4u * i); q[i] = i < 2 ? (a > b ? a : b) : (a < b ? a : b); }
    const uint8_t *ma = col_mask(A, (int32_t)LD32(esp + 4)), *mb = col_mask(B, (int32_t)LD32(esp + 0x24));
    float sx = 1.0f / LDF(esp + 0x14), sy = 1.0f / LDF(esp + 0x18), tx = 1.0f / LDF(esp + 0x34), ty = 1.0f / LDF(esp + 0x38);
    int32_t ax = (int32_t)LD32(esp + 0xC), ay = (int32_t)LD32(esp + 0x10), bx = (int32_t)LD32(esp + 0x2C), by = (int32_t)LD32(esp + 0x30);
    int32_t axo = (int32_t)LD32(A + 0x58), ayo = (int32_t)LD32(A + 0x5C), bxo = (int32_t)LD32(B + 0x58), byo = (int32_t)LD32(B + 0x5C);
    int32_t aw = (int32_t)LD32(A + 0x50), ah = (int32_t)LD32(A + 0x54), bw = (int32_t)LD32(B + 0x50), bh = (int32_t)LD32(B + 0x54);
    if (sx == 1 && sy == 1 && tx == 1 && ty == 1) {
        int32_t x0 = q[0], x1 = q[2], y0 = q[1], y1 = q[3], da = axo - ax, ea = ayo - ay, db = bxo - bx, eb = byo - by;
        if (x0 < -da) x0 = -da;
        if (x0 < -db) x0 = -db;
        if (x1 >= aw - da) x1 = aw - da - 1;
        if (x1 >= bw - db) x1 = bw - db - 1;
        if (y0 < -ea) y0 = -ea;
        if (y0 < -eb) y0 = -eb;
        if (y1 >= ah - ea) y1 = ah - ea - 1;
        if (y1 >= bh - eb) y1 = bh - eb - 1;
        if (x0 > x1 || y0 > y1) return 0;
        if (!ma && !mb) return 1;
        for (int32_t y = y0; y <= y1; y++) {
            const uint8_t *a = ma ? ma + (y + ea) * aw + x0 + da : NULL, *b = mb ? mb + (y + eb) * bw + x0 + db : NULL; int32_t n = x1 - x0 + 1, i = 0;
            if (!a) a = b;
            if (!b) b = a;
            for (; i + 4 <= n; i += 4) { uint32_t u, v; memcpy(&u, a + i, 4); memcpy(&v, b + i, 4); if (u & v) return 1; }  /* valen 0 o 1 */
            for (; i < n; i++) if (a[i] & b[i]) return 1;
        }
        return 0;
    }
    if (q[2] - q[0] >= MAXW) return -1;
    static int16_t ua[MAXW], ub[MAXW]; int n = 0;
    if (sx < 0) ax--;
    if (sy < 0) ay--;
    if (tx < 0) bx--;
    if (ty < 0) by--;
    for (int32_t x = q[0]; x <= q[2]; x++) {
        float f = (float)(x - ax) * sx; f = f + (float)axo; float g = (float)(x - bx) * tx; g = g + (float)bxo; int32_t u = (int32_t)f, v = (int32_t)g;
        if (u >= 0 && u < aw && v >= 0 && v < bw) { ua[n] = (int16_t)u; ub[n++] = (int16_t)v; }
    }
    if (n) for (int32_t y = q[1]; y <= q[3]; y++) {
        float f = (float)(y - ay) * sy; f = f + (float)ayo; float g = (float)(y - by) * ty; g = g + (float)byo; int32_t u = (int32_t)f, v = (int32_t)g;
        if (u < 0 || u >= ah || v < 0 || v >= bh) continue;
        const uint8_t *a = ma ? ma + u * aw : NULL, *b = mb ? mb + v * bw : NULL;
        for (int i = 0; i < n; i++) if ((!a || a[ua[i]]) && (!b || b[ub[i]])) return 1;
    }
    return 0;
}
FN(563f990) {
    uint32_t B = LD32(esp + 0x20); int r = 0;
    if (LDF(esp + 0x1C) != 0 || LDF(esp + 0x3C) != 0) return orig_563f990(esp, ecx, edx);
    if (B && (int32_t)LD32(ecx + 0x4C) > 0 && (int32_t)LD32(B + 0x4C) > 0 && LDF(esp + 0x14) != 0 && LDF(esp + 0x18) != 0 && LDF(esp + 0x34) != 0 && LDF(esp + 0x38) != 0) {
        uint32_t sp = (esp - 32u) & ~15u; ST32(sp, LD32(esp + 4)); rtn_5641bc0(sp, ecx, 0); ST32(sp, LD32(esp + 0x24)); rtn_5641bc0(sp, B, 0);
        if ((r = col_hit(esp, ecx, B)) < 0) return orig_563f990(esp, ecx, edx);
    }
    g_esp = esp + 64; return (uint64_t)(uint32_t)r;
}

/* ---- busquedas de choques (place_meeting, instance_place, collision_line...) sin el arbol del motor.
   GameMaker guarda las instancias en un arbol R y lo pone al dia antes de cada busqueda con todo lo que se ha movido;
   ademas place_meeting mueve y devuelve a quien pregunta, que vuelve a quedar pendiente. Con la hierba de Sylvanos una sola
   busqueda costaba 1,4 ms. Aqui se recorre la lista del objeto comparando cajas, y solo las que se tocan pasan a la
   comprobacion del motor. Si nadie usa el arbol para un objeto, sus instancias ni se apuntan como pendientes.
   Con varias instancias a la vez el orden es el de la lista, no el del arbol (en GameMaker es arbitrario). */
extern uint64_t f_562d8d0(uint32_t, uint32_t, uint32_t), f_554fd20(uint32_t, uint32_t, uint32_t), f_5550030(uint32_t, uint32_t, uint32_t), f_5550f50(uint32_t, uint32_t, uint32_t);
static inline int32_t rnd(float v) {  /* al entero mas cercano, .5 al par; fuera de rango, 0 (lrintf de la CRT) */
    if (!(v > -2147483648.0f && v < 2147483648.0f)) return 0;
#ifdef __vita__
    float o; int32_t r; __asm__("vcvtr.s32.f32 %0, %1" : "=t"(o) : "t"(v)); memcpy(&r, &o, 4); return r;
#else
    return (int32_t)__builtin_lrintf(v);
#endif
}
static inline uint32_t spr_of(uint32_t in) {  /* mask_index o, si no hay, sprite_index */
    int32_t i = (int32_t)LD32(in + 0x128); if (i < 0) i = (int32_t)LD32(in + 0x80);
    return i >= 0 && i < (int32_t)LD32(D(0x605b47cu)) ? LD32(LD32(D(0x605b484u)) + 4u * (uint32_t)i) : 0;
}
static inline uint32_t obj_find(uint32_t id) {
    uint32_t m = LD32(D(0x605b474u)), e = LD32(LD32(m) + 8u * (LD32(m + 4) & id));
    while (e && LD32(e + 8) != id) e = LD32(e + 4);
    return e ? LD32(e + 12) : 0;
}
/* CInstance::Compute_BoundingBox(avisar al arbol): thiscall, ret 4 */
FN(5550f50) {
    uint32_t in = ecx, s = spr_of(in);
    if (!s || LDF(in + 0x94) != 0) return orig_5550f50(esp, ecx, edx);
    uint8_t old[16]; memcpy(old, P(in + 0xD4), 16);
    int32_t l = (int32_t)LD32(s + 0x3C), t = (int32_t)LD32(s + 0x40), w = (int32_t)LD32(s + 0x44) - l + 1, h = (int32_t)LD32(s + 0x48) - t + 1, a, b;
    float v = (float)(l - (int32_t)LD32(s + 0x58)) * LDF(in + 0x8C); v = v + LDF(in + 0xA0); a = rnd(v);
    v = (float)w * LDF(in + 0x8C); v = v + (float)a; b = rnd(v);
    ST32(in + 0xD4, (uint32_t)(a < b ? a : b)); ST32(in + 0xDC, (uint32_t)((a < b ? b : a) - 1));
    v = (float)(t - (int32_t)LD32(s + 0x5C)) * LDF(in + 0x90); v = v + LDF(in + 0xA4); a = rnd(v);
    v = (float)h * LDF(in + 0x90); v = v + (float)a; b = rnd(v);
    ST32(in + 0xD8, (uint32_t)(a < b ? a : b)); ST32(in + 0xE0, (uint32_t)((a < b ? b : a) - 1));
    uint32_t f = LD32(in + 0x74) & ~0x208u; if (LD8(s + 0x7D)) f |= 0x200; ST32(in + 0x74, f);
    if (LD8(esp + 4)) {
        uint32_t of = LD32(LD32(in + 0x68) + 0x50);
        if ((of & 0x10) && ((of & 0x28) || (f & 0x20) || LD8(D(0x6280bc8u)))) { uint32_t sp = (esp - 64u) & ~15u; memcpy(P(sp + 16), old, 16); ST32(sp, in); ST32(sp + 4, sp + 16); call(f_562d8d0, sp, 0); }
    }
    g_esp = esp + 8; return 0;
}
static inline void bbox_ready(uint32_t sp, uint32_t in, uint32_t tell) { if (LD32(in + 0x74) & 8) { ST32(sp, tell); call(f_5550f50, sp, in); } }
/* como se busca (objeto, &CObjectGM): -1 no hay, 1 por el arbol, 2 por la lista. Siempre por la lista. */
FN(5644980) {
    int32_t id = (int32_t)LD32(esp + 4); uint32_t o, r = 2; g_esp = esp + 4;
    if (id < 100000 && id != -3) { o = obj_find((uint32_t)id); ST32(LD32(esp + 8), o); if (!o || !LD32(o + 0x4C)) r = 0xFFFFFFFFu; }
    return r;
}
static void list_add(uint32_t sp, uint32_t l, uint32_t in) { uint32_t v = sp + 16; ST32(v, in); ST32(v + 4, 0); ST32(v + 8, 0); ST32(v + 12, 3); ST32(sp, v); call(f_556a3d0, sp, l); }
/* primera instancia de obj que choca con self puesto en (x, y); con lista, todas a la lista y 0 */
FN(56435c0) {
    uint32_t self = LD32(esp + 4), l = LD32(esp + 20), sp = (esp - 96u) & ~15u, r = 0; int32_t id = (int32_t)LD32(esp + 16);
    if (id < 0 || id >= 100000) return orig_56435c0(esp, ecx, edx);
    uint32_t o = obj_find((uint32_t)id), n = o ? LD32(o + 0x44) : 0, in;
    if (!n || !LD32(o + 0x4C)) { g_esp = esp + 4; return 0; }
    uint32_t f0 = LD32(self + 0x74), x0 = LD32(self + 0xA0), y0 = LD32(self + 0xA4); uint8_t bb[16]; memcpy(bb, P(self + 0xD4), 16);
    ST32(self + 0xA0, LD32(esp + 8)); ST32(self + 0xA4, LD32(esp + 12)); ST32(sp, 0); call(f_5550f50, sp, self);
    int32_t L = (int32_t)LD32(self + 0xD4), T = (int32_t)LD32(self + 0xD8), R = (int32_t)LD32(self + 0xDC), B = (int32_t)LD32(self + 0xE0);
    int sk = LD32(self + 0x70) != 0;
    while (n && (in = LD32(n + 8))) {
        n = LD32(n); if (n) __builtin_prefetch(P(n));
        if (in == self || (LD32(in + 0x74) & 3)) continue;
        bbox_ready(sp, in, 1);
        if (!sk && !LD32(in + 0x70) && (L > (int32_t)LD32(in + 0xDC) || R < (int32_t)LD32(in + 0xD4) || T > (int32_t)LD32(in + 0xE0) || B < (int32_t)LD32(in + 0xD8))) continue;
        ST32(sp, self); ST32(sp + 4, 1); ST32(sp + 8, 0);
        if (!(call(f_554fd20, sp, in) & 0xFF)) continue;
        if (!l) { r = in; break; }
        list_add(sp, l, in);
    }
    ST32(self + 0xA0, x0); ST32(self + 0xA4, y0); memcpy(P(self + 0xD4), bb, 16); ST32(self + 0x74, f0);
    g_esp = esp + 4; return r;
}
/* lo mismo con una linea: (self, x1, y1, x2, y2, obj, preciso, sin mi, lista) */
FN(5642550) {
    uint32_t self = LD32(esp + 4), l = LD32(esp + 36), sp = (esp - 96u) & ~15u; int32_t id = (int32_t)LD32(esp + 24); int nome = LD8(esp + 32);
    if (id < 0 || id >= 100000) return orig_5642550(esp, ecx, edx);
    uint32_t o = obj_find((uint32_t)id), n = o && LD32(o + 0x4C) ? LD32(o + 0x44) : 0, in;
    float xa = LDF(esp + 8), ya = LDF(esp + 12), xb = LDF(esp + 16), yb = LDF(esp + 20), t;
    if (xb < xa) { t = xa; xa = xb; xb = t; }
    if (yb < ya) { t = ya; ya = yb; yb = t; }
    while (n && (in = LD32(n + 8))) {
        n = LD32(n); if (n) __builtin_prefetch(P(n));
        if ((nome && in == self) || (LD32(in + 0x74) & 3)) continue;
        if (!LD32(in + 0x70)) {
            bbox_ready(sp, in, 1);
            if (xa >= (float)((int32_t)LD32(in + 0xDC) + 1) || (float)(int32_t)LD32(in + 0xD4) > xb || ya >= (float)((int32_t)LD32(in + 0xE0) + 1) || (float)(int32_t)LD32(in + 0xD8) > yb) continue;
        }
        memcpy(P(sp), P(esp + 8), 16); ST32(sp + 16, LD32(esp + 28));
        if (!(call(f_5550030, sp, in) & 0xFF)) continue;
        if (!l) { g_esp = esp + 4; return in; }
        list_add(sp, l, in);
    }
    g_esp = esp + 4; return 0;
}

/* CDS_Map::Find(clave): devuelve el nodo. Cadenas de nodos {.., siguiente, hash, valor} por cubo */
extern uint64_t f_55709d0(uint32_t, uint32_t, uint32_t);
FN(5570390) {
    uint32_t key = LD32(esp + 4), sp = (esp - 64u) & ~15u; ST32(sp, key);
    uint32_t h = call(f_55709d0, sp, 0), t = LD32(ecx), n = LD32(LD32(t) + 8u * (LD32(t + 4) & h)), r = 0;
    for (; n; n = LD32(n + 4)) {
        if (LD32(n + 8) != h) continue;
        ST32(sp, LD32(n + 12)); ST32(sp + 4, key); memcpy(P(sp + 8), P(D(0x5fc38d8u)), 8); ST32(sp + 16, 0);
        if (!(uint32_t)rtn_5577260(sp, 0, 0)) { r = LD32(n + 12); break; }
    }
    g_esp = esp + 8; return r;
}

/* CDS_Map::FindNext(clave) (ds_map_find_next): la original busca la clave recorriendo el mapa desde el principio en cada llamada,
   asi que recorrer un mapa entero cuesta n^2 comparaciones (get_sword_spr con pieles, entre otros). Aqui se recuerda donde
   quedo el ultimo resultado: si la clave que llega es de texto (unicas en un mapa) y coincide con la del nodo recordado,
   se sigue desde ahi. Si no, el mismo recorrido que la original. Cubos de 8 bytes {cabeza, ..}; nodo {.., siguiente, .., entrada};
   entrada {clave RValue, valor RValue}. thiscall, ret 4. En el PC, H2_NEXTCMP=1 compara cada llamada con la original. */
static uint32_t nx_map, nx_base, nx_max, nx_bi, nx_node; static uint32_t nx_hit, nx_miss;
static int nx_eq(uint32_t sp, uint32_t key, uint32_t e) {
    uint32_t c = sp + 32; memcpy(P(c), P(e), 12); ST32(c + 12, LD32(e + 12) & 0xFFFFFFu);
    ST32(sp, key); ST32(sp + 4, c); memcpy(P(sp + 8), P(D(0x5fc38d8u)), 8); ST32(sp + 16, 0);
    return !(uint32_t)rtn_5577260(sp, 0, 0);
}
static uint32_t nx_after(uint32_t base, uint32_t max, uint32_t bi, uint32_t n) {  /* entrada que sigue al nodo n del cubo bi; 0 si no hay */
    n = LD32(n + 4);
    while (!n) { if (++bi > max) return 0; n = LD32(base + 8u * bi); }
    nx_bi = bi; nx_node = n; return LD32(n + 12);
}
static uint32_t nx_scan(uint32_t sp, uint32_t base, uint32_t max, uint32_t key) {  /* como la original */
    uint32_t bi = 0, n = LD32(base);
    while (!n) { if (++bi > max) return 0; n = LD32(base + 8u * bi); }
    for (int hit = 0;;) {
        for (; n; n = LD32(n + 4)) {
            uint32_t e = LD32(n + 12);
            if (!e) return 0;
            if (hit) { nx_bi = bi; nx_node = n; return e; }
            hit = nx_eq(sp, key, e);
        }
        do { if (++bi > max) return 0; n = LD32(base + 8u * bi); } while (!n);
    }
}
static uint32_t nx_find(uint32_t esp, uint32_t map, uint32_t key) {
    uint32_t sp = (esp - 96u) & ~15u, t = LD32(map), base = LD32(t), max = LD32(t + 4), r;
    if (RV_KIND(key) == K_STRING && nx_map == map && nx_base == base && nx_max == max && nx_bi <= max) {
        uint32_t n = LD32(base + 8u * nx_bi);
        while (n && n != nx_node) n = LD32(n + 4);
        uint32_t e = n ? LD32(n + 12) : 0;
        if (e && nx_eq(sp, key, e)) {
            nx_hit++; r = nx_after(base, max, nx_bi, n);
            if (!r) nx_map = 0;
            return r;
        }
    }
    nx_miss++; nx_map = 0; r = nx_scan(sp, base, max, key);
    if (r) { nx_map = map; nx_base = base; nx_max = max; }
    return r;
}
#ifdef __vita__
FN(5570620) { uint32_t r = nx_find(esp, ecx, LD32(esp + 4)); g_esp = esp + 8; return r; }
FN(55854b0) { return orig_55854b0(esp, ecx, edx); }  /* en el PC fuerza la ventana */
#else
#include <stdlib.h>
void h2_log(const char *fmt, ...);
/* window_set_fullscreen en el PC: siempre en ventana (la Vita no tiene pantalla completa; no se toca profiles.ini) */
FN(55854b0) { uint32_t v = LD32(esp + 20); if (getenv("H2_COMPLETA") == NULL && RV_KIND(v) == K_REAL) STD(v, 0.0); return orig_55854b0(esp, ecx, edx); }
FN(5570620) {
    static int cmp = -1; if (cmp < 0) { const char *e = getenv("H2_NEXTCMP"); cmp = e && *e == '1'; }
    uint32_t r = nx_find(esp, ecx, LD32(esp + 4));
    if (cmp) {
        static uint32_t n, bad; uint32_t o = (uint32_t)orig_5570620(esp, ecx, edx);
        if (o != r && bad++ < 20) h2_log("FindNext distinto: nativa %x, original %x (clave tipo %u)\n", r, o, RV_KIND(LD32(esp + 4)));
        if (++n % 200000 == 0) h2_log("FindNext: %u llamadas, %u distintas, %u aciertos de la cache, %u fallos\n", n, bad, nx_hit, nx_miss);
    }
    g_esp = esp + 8; return r;
}
#endif

/* with: apunta las instancias activas en {self, other, tabla, fin} y deja en *self la ultima. El motor las pasaba por una lista
   enlazada (tres escrituras en cada instancia) y pedia memoria para la tabla; aqui las tablas van en una pila propia, porque
   los with se cierran en orden inverso. Un return dentro de un with suelta la tabla con YYFree (5558eb0), sin pasar por el fin:
   with_own la reconoce. Con instancias recien creadas o pendientes, la original. */
static uint32_t wtab[4096], wtop, wzero[2];  /* wzero: la tabla de los with de una sola instancia, {0} */
#define WA(x) ((uint32_t)(uintptr_t)(x))
static int with_own(uint32_t t) { if (t - WA(wtab) < sizeof wtab) { wtop = (t - WA(wtab)) / 4; return 1; } return t == WA(wzero); }
static uint32_t with1(uint32_t esp, uint32_t it, uint32_t po) { ST32(it + 8, WA(wzero)); ST32(it + 12, WA(wzero + 1)); ST32(po, LD32(it)); g_esp = esp + 4; return 1; }
FN(554a320) {
    int32_t id = (int32_t)LD32(esp + 16); uint32_t it = LD32(esp + 4), ps = LD32(esp + 8), po = LD32(esp + 12), o, n = 0, in, k, last = 0;
    if (id < 0 && id != -1 && id != -2) return orig_554a320(esp, ecx, edx);
    if (id >= 0 && id < 100000 && ((int32_t)LD32(D(0x6071a58u)) > 0 || (int32_t)LD32(D(0x6071a30u)) > 0)) return orig_554a320(esp, ecx, edx);
    uint32_t oth = LD32(po); ST32(it, LD32(ps)); ST32(it + 4, oth); ST32(it + 8, 0); ST32(it + 12, 0);
    if (id < 0) { if (id == -2) ST32(ps, oth); return with1(esp, it, po); }
    if (id >= 100000) {
        for (k = LD32(LD32(D(0x5fc3884u)) + 8u * (LD32(D(0x5fc3888u)) & (uint32_t)id)); k && LD32(k + 8) != (uint32_t)id; k = LD32(k + 4));
        if (!k || !(in = LD32(k + 12)) || (LD32(in + 0x74) & 3)) { g_esp = esp + 4; return 0; }
        ST32(ps, in); return with1(esp, it, po);
    }
    o = obj_find((uint32_t)id);
    if (o) for (k = LD32(o + 0x44); k && (in = LD32(k + 8)); k = LD32(k)) if (!(LD32(in + 0x74) & 3)) { n++; last = in; }
    if (n == 1) { ST32(ps, last); return with1(esp, it, po); }
    if (n) {
        uint32_t t; last = 0;
        if (n < 4096 - wtop) { t = WA(wtab + wtop); wtop += n; } else t = yalloc(esp, 4 * n);
        ST32(it + 8, t); ST32(po, LD32(it));
        for (k = LD32(o + 0x44); k && (in = LD32(k + 8)); k = LD32(k)) if (!(LD32(in + 0x74) & 3)) { ST32(t, last); t += 4; last = in; }
        ST32(ps, last); ST32(it + 12, t);
    }
    g_esp = esp + 4; return n;
}
FN(554a660) {  /* siguiente */
    uint32_t it = LD32(esp + 4), q; g_esp = esp + 4; (void)ecx; (void)edx;
    if (!LD32(it + 8)) return 0;
    q = LD32(it + 12) - 4; ST32(it + 12, q); q = LD32(q); if (!q) return 0;
    ST32(LD32(esp + 8), q); return 1;
}
FN(554a250) {  /* fin */
    uint32_t it = LD32(esp + 4), t = LD32(it + 8);
    if (t) { if (!with_own(t)) yfree(esp, t); ST32(it + 8, 0); }
    ST32(LD32(esp + 8), LD32(it)); ST32(LD32(esp + 12), LD32(it + 4)); (void)ecx; (void)edx;
    g_esp = esp + 4; return 0;
}
FN(5558eb0) { if (with_own(LD32(esp + 4))) { g_esp = esp + 4; return 0; } return orig_5558eb0(esp, ecx, edx); }
#ifndef __vita__
FN(559c800) { if (with_own(LD32(esp + 4))) { g_esp = esp + 4; return 0; } return orig_559c800(esp, ecx, edx); }
#endif

/* ---- reparto de eventos y repasos por instancia de cada paso (paso, alarmas, movimiento, imagen). En la seleccion de personaje
   hay cientos de botones y el motor gastaba 7 ms por imagen en estos bucles, sin contar el GML. Mismo orden y mismas
   condiciones que los originales; lo raro (esqueletos, caminos, friccion, medidor del motor encendido) va a los originales. */
extern uint64_t f_562d640(uint32_t, uint32_t, uint32_t), f_5554a20(uint32_t, uint32_t, uint32_t), f_554d440(uint32_t, uint32_t, uint32_t), f_554ce90(uint32_t, uint32_t, uint32_t), f_568a890(uint32_t, uint32_t, uint32_t), f_565f930(uint32_t, uint32_t, uint32_t), orig_565f930(uint32_t, uint32_t, uint32_t);
uint32_t g_ev_n[4];  /* eventos: con codigo directo, por el camino del motor, sin evento; imagenes avanzadas */
/* CObjectGM: evento (tipo, numero) en la tabla de +0xC, o 0 */
static uint32_t ev_find(uint32_t o, uint32_t type, uint32_t num) {
    uint32_t t = LD32(o + 12), hi = type | (uint32_t)((int32_t)num >> 31), mask = LD32(t + 8), arr = LD32(t + 16), n = LD32(t);
    uint32_t h = ((uint32_t)((((uint64_t)hi << 32 | num) * 0x9e3779b97f4a7c55ull) >> 32) + 1u) & 0x7FFFFFFFu, i = h & mask;
    for (int32_t d = 0;; d++) {
        uint32_t p = arr + i * 24u, e = LD32(p + 16);
        if (!e) return 0;
        if (e == h && LD32(p + 8) == num && LD32(p + 12) == hi) return LD32(p);
        if ((int32_t)((n - (mask & e) + i) & mask) < d) return 0;
        i = (i + 1) & mask;
    }
}
/* 0x565f930 (Perform_Event del objeto) y, por dentro, 0x568a890, 0x55564b0 y 0x5556bf0. sp: pila libre por debajo */
static void ev_run(uint32_t sp, uint32_t in, uint32_t other, uint32_t obj, uint32_t type, uint32_t num) {
    uint32_t o = obj_find(obj), ev = o ? ev_find(o, type, num) : 0;
    if (!ev) { g_ev_n[2]++; return; }
    uint32_t code = LD32(ev), fn = 0; int32_t kind = code ? (int32_t)LD32(code + 8) : 0;
    if (kind > 0 && kind < 3) fn = LD32(code + 100);
    if ((int32_t)LD32(D(0x62811fcu)) >= 32 || !fn || !LD8(D(0x5fc374fu))) {
        ST32(sp, in); ST32(sp + 4, other); ST32(sp + 8, obj); ST32(sp + 12, type); ST32(sp + 16, num); g_ev_n[1]++;
        orig_565f930(sp - 4, 0, 0); return;
    }
    uint32_t a = LD32(D(0x60667acu)), b = LD32(D(0x60667b0u)), c = LD32(D(0x5fc4344u));  /* tipo, numero y objeto del evento en marcha */ uint8_t e = LD8(D(0x6051bd4u));
    ST32(D(0x62811fcu), LD32(D(0x62811fcu)) + 1);
    ST32(D(0x60667acu), type); ST32(D(0x60667b0u), num); ST32(D(0x5fc4344u), LD32(ev + 4));
    ST8(D(0x6051bd4u), 0); ST8(D(0x605b532u), 0);
    ST32(sp, in); ST32(sp + 4, other); g_ev_n[0]++;
    dispatch(LD32(fn + 4))(sp - 4, 0, 0);
    ST8(D(0x6051bd4u), e);
    ST32(D(0x62811fcu), LD32(D(0x62811fcu)) - 1);
    ST32(D(0x60667acu), a); ST32(D(0x60667b0u), b); ST32(D(0x5fc4344u), c);
}
/* 0x565f8d0: si toca lanzarlo */
static inline int ev_allowed(uint32_t in, uint32_t type) {
    if (type == 12) return !LD8(D(0x605b532u));
    if (LD32(D(0x6066784u)) == 0xFFFFFFFFu) return 1;  /* no hay cambio de sala pendiente */
    if (!(LD32(in + 0x74) >> 6 & 1) && !LD8(LD32(D(0x6066758u)) + 0x18)) return 0;
    return type == 0 || type == 14 || type == 1 || type == 2 || type == 7;
}
FN(565f930) { ev_run((esp - 64u) & ~15u, LD32(esp + 4), LD32(esp + 8), LD32(esp + 12), LD32(esp + 16), LD32(esp + 20)); g_esp = esp + 4; return 0; }
FN(565f8d0) { if (ev_allowed(LD32(esp + 4), LD32(esp + 16))) ev_run((esp - 64u) & ~15u, LD32(esp + 4), LD32(esp + 8), LD32(esp + 12), LD32(esp + 16), LD32(esp + 20)); g_esp = esp + 4; return 0; }
FN(565f7f0) { uint32_t in = LD32(esp + 4); if (in && ev_allowed(in, LD32(esp + 12))) ev_run((esp - 64u) & ~15u, in, LD32(esp + 8), LD32(in + 0x7C), LD32(esp + 12), LD32(esp + 16)); g_esp = esp + 4; return 0; }
static inline void ev_self(uint32_t sp, uint32_t in, uint32_t type, uint32_t num) { if (ev_allowed(in, type)) ev_run(sp, in, in, LD32(in + 0x7C), type, num); }
/* marca de creacion: las instancias nacidas durante el repaso esperan al siguiente */
static inline int64_t born_mark(void) { uint32_t p = D(0x6051a20u); uint64_t v = LD64(p); ST64(p, v + 1); return (int64_t)v; }
#define BORN(in) ((int64_t)LD64((in) + 0x60))
FN(56c5240) {  /* evento de paso num (0 normal, 1 principio, 2 final) */
    if (LD8(D(0x606f908u))) return orig_56c5240(esp, ecx, edx);
    uint32_t num = LD32(esp + 4), sp = (esp - 64u) & ~15u; int64_t t = born_mark(); int32_t n = (int32_t)LD32(D(0x629a360u) + num * 4u);
    for (int32_t k = 0; k < n; k++) {
        uint32_t o = obj_find(LD32(LD32(D(0x6293764u) + num * 8u) + 4u * (uint32_t)k)), l = o ? LD32(o + 0x38) : 0, in;
        while (l && (in = LD32(l + 8))) { l = LD32(l); if (!(LD8(in + 0x74) & 3) && BORN(in) <= t) ev_self(sp, in, 3, num); }
    }
    g_esp = esp + 4; return 0;
}
FN(56c3790) {  /* alarmas */
    if (LD8(D(0x606f908u))) return orig_56c3790(esp, ecx, edx);
    uint32_t sp = (esp - 64u) & ~15u; int64_t t = born_mark();
    for (uint32_t a = 0; a < 12; a++) for (int32_t k = 0; k < (int32_t)LD32(D(0x6299f60u) + a * 4u); k++) {
        uint32_t o = obj_find(LD32(LD32(D(0x6292f64u) + a * 8u) + 4u * (uint32_t)k)), l = o ? LD32(o + 0x38) : 0, in;
        while (l && (in = LD32(l + 8))) {
            l = LD32(l); if ((LD8(in + 0x74) & 3) || BORN(in) > t) continue;
            uint32_t p = in + 0xE4u + 4u * a; int32_t v = (int32_t)LD32(p); if (v < 0) continue;
            ST32(p, (uint32_t)(v - 1)); if (v == 1) ev_self(sp, in, 2, a);
        }
    }
    g_esp = esp + 4; return 0;
}
static inline uint32_t spr_idx(uint32_t in) { int32_t i = (int32_t)LD32(in + 0x80); return i >= 0 && i < (int32_t)LD32(D(0x605b47cu)) ? LD32(LD32(D(0x605b484u)) + 4u * (uint32_t)i) : 0; }
FN(5629080) {  /* movimiento: friccion, gravedad, camino y velocidad */
    uint32_t room = LD32(D(0x6066758u)), sp = (esp - 64u) & ~15u;
    if (LD8(D(0x606f908u)) || LD32(room + 0xB4)) return orig_5629080(esp, ecx, edx);
    int64_t t = born_mark();
    for (uint32_t in = LD32(room + 0x80), nx; in; in = nx) {
        nx = LD32(in + 0x130); if (nx) __builtin_prefetch(P(nx + 0xA0));
        if (LDF(in + 0xC0) != 0 || LDF(in + 0xC8) != 0) call(f_554d440, sp, in);
        if (LD32(in + 0x114) && (call(f_554ce90, sp, in) & 0xFF) && BORN(in) <= t) ev_self(sp, in, 7, 8);
        float x = LDF(in + 0xA0), y = LDF(in + 0xA4), nx_ = LDF(in + 0xCC) + x, ny = LDF(in + 0xD0) + y; uint32_t s;
        if (!LD32(in + 0x70) && nx_ == x && ny == y && (!(s = spr_idx(in)) || LD32(s + 0x78) != 2)) continue;
        STF(sp, nx_); STF(sp + 4, ny); call(f_5554a20, sp, in);
    }
    g_esp = esp + 4; return 0;
}
FN(5629220) {  /* avanzar la imagen; al dar la vuelta (o sin sprite), evento de fin de animacion */
    uint32_t in = LD32(esp + 4), s = spr_idx(in); float v = LDF(in + 0x88), i = LDF(in + 0x84), n;
    if (LD32(in + 0x70) || (s && LD32(s + 0x78) == 2)) return orig_5629220(esp, ecx, edx);
    if (LD8(D(0x60667d4u)) && s) {
        if (LD32(s + 0x74) == 1) i = (float)((double)i + (double)(LDF(s + 0x70) * v));
        else { double f = LDD(D(0x60667e8u) + 0x18); if (!(f > 0)) return orig_5629220(esp, ecx, edx); i = (float)((double)i + (double)(LDF(s + 0x70) / (float)f * v)); }
    } else i = (float)((double)i + (double)v);
    n = s ? (float)(int32_t)LD32(s + 0x4C) : 0; g_ev_n[3]++;
    if (!(i < n)) i = (float)((double)i - (double)n); else if (0.0f > i) i = (float)((double)n + (double)i); else { STF(in + 0x84, i); g_esp = esp + 4; return 0; }
    STF(in + 0x84, i); ev_self((esp - 64u) & ~15u, in, 7, 7); g_esp = esp + 4; return 0;
}

/* textos con borde de una pieza (rt_text.c) */
extern uint64_t text_outline(uint32_t, uint32_t, uint32_t, uint64_t (*)(uint32_t, uint32_t, uint32_t), uint32_t);
FN(d8ca30) { return text_outline(esp, ecx, edx, orig_d8ca30, 1); }  /* draw_white_text_outline */
FN(d8b1f0) { return text_outline(esp, ecx, edx, orig_d8b1f0, 2); }  /* draw_text_outline_color */

/* ---- scripts de GML recortados: f(self, other, res, argc, args) */
static inline void res_clear(uint32_t esp, uint32_t res) { if (rv_heavy(res)) { uint32_t sp = (esp - 48u) & ~15u; ST32(sp, res); rtn_401680_slow(sp, 0, 0); } ST32(res, 0); ST32(res + 4, 0); ST32(res + 8, 0); ST32(res + 12, 0); }
/* ds_list_create_track / ds_list_destroy_track: rastreador de depuracion que el juego dejo puesto; por cada lista guardaba la
   pila de llamadas entera en un mapa que solo lee ds_tracking_dump. Aqui, la lista y nada mas. */
FN(408ed0) { uint32_t res = LD32(esp + 12), sp = (esp - 64u) & ~15u; res_clear(esp, res); builtin(sp, D(0x5fb394cu), res, LD32(esp + 4), LD32(esp + 8), 0, sp + 32); g_esp = esp + 4; return res; }
FN(4097b0) {
    uint32_t res = LD32(esp + 12), sp = (esp - 96u) & ~15u, v = sp + 32; int32_t h;
    if ((int32_t)LD32(esp + 16) < 1 || !num_int(LD32(LD32(esp + 20)), &h)) return orig_4097b0(esp, ecx, edx);
    res_clear(esp, res); set_real(v, h); builtin(sp, D(0x5fb3974u), v + 16, LD32(esp + 4), LD32(esp + 8), 1, v); g_esp = esp + 4; return res;
}
/* gamepad_is_connected_ext(n): se recuerda 4 pasos; player_assign_free_gamepad (buscar mandos sin dueno): 1 de cada 4 pasos */
FN(cfca80) {
    static struct { uint32_t t; uint8_t v[16]; } c[16]; int32_t n; uint32_t t = LD32(D(0x60667a8u)) / 4 + 1, res = LD32(esp + 12);
    if ((int32_t)LD32(esp + 16) < 1 || !num_int(LD32(LD32(esp + 20)), &n) || n < 0 || n > 15) return orig_cfca80(esp, ecx, edx);
    if (c[n].t == t && !rv_heavy(res)) { memcpy(P(res), c[n].v, 16); g_esp = esp + 4; return res; }
    uint64_t r = orig_cfca80(esp, ecx, edx); c[n].t = rv_heavy(res) ? 0 : t; memcpy(c[n].v, P(res), 16); return r;
}
#ifdef __vita__
/* En cada paso mira todos los mandos y, si se toca uno sin dueno, anade un jugador. La Vita solo tiene el 0: cuando ya es de
   alguien (gamepad_in_use) no hay nada que buscar, y se repite lo que contesto la ultima vez que paso eso. */
extern uint64_t f_cfc660(uint32_t, uint32_t, uint32_t);
FN(d75710) {
    static uint8_t last[16]; static int known; uint32_t res = LD32(esp + 12), sp = (esp - 128u) & ~15u, v = sp + 32; int used;
    set_real(v, 0); ST32(v + 16, 0); ST32(v + 20, 0); ST32(v + 24, 0); ST32(v + 28, 5); ST32(v + 32, v);
    ST32(sp, LD32(esp + 4)); ST32(sp + 4, LD32(esp + 8)); ST32(sp + 8, v + 16); ST32(sp + 12, 1); ST32(sp + 16, v + 32); call(f_cfc660, sp, 0);
    used = (RV_KIND(v + 16) == K_REAL || RV_KIND(v + 16) == K_BOOL) && LDD(v + 16) > 0.5;
    if (used && known && !rv_heavy(res)) { memcpy(P(res), last, 16); g_esp = esp + 4; return res; }
    uint64_t r = orig_d75710(esp, ecx, edx); known = used && !rv_heavy(res); memcpy(last, P(res), 16);
    static int lg; if (known && lg++ < 3) { extern void vr_log(const char *, ...); vr_log("mando 0 con dueno: ya no se buscan mas (respuesta tipo %u, %d)\n", (unsigned)RV_KIND(res), (int)LDD(res)); }
    return r;
}
FN(3122870) { uint32_t res = LD32(esp + 12); res_clear(esp, res); g_esp = esp + 4; return res; }  /* trace(): mensajes de consola */
/* ---- sonido: audio_* de GameMaker, en tools/vita_run/audio.c. (RValue &res, self, other, argc, RValue *args) */
int vr_snd_play(int, int, int), vr_snd_play_at(int, const double *, double, double, double, int, int), vr_snd_play_on(int, int, int, int),
    vr_snd_playing(int), vr_snd_exists(int), vr_snd_stream(const char *), vr_snd_unstream(int), vr_snd_emitter(void);
double vr_snd_get_pitch(int), vr_snd_length(int), vr_snd_pos(int);
void vr_snd_stop(int), vr_snd_stop_all(void), vr_snd_gain(int, float, int), vr_snd_pitch(int, float), vr_snd_set_pos(int, double), vr_snd_emitter_free(int),
    vr_snd_emitter_pos(int, const double *), vr_snd_emitter_falloff(int, double, double, double), vr_snd_listener(const double *), vr_snd_model(int), vr_snd_call(uint32_t);
const char *vr_snd_name(int);
extern uint64_t sceKernelGetProcessTimeWide(void), f_5559460(uint32_t, uint32_t, uint32_t), f_5549730(uint32_t, uint32_t, uint32_t);
static double ar(uint32_t esp, uint32_t i) {
    if (i >= LD32(esp + 16)) return 0;
    uint32_t v = LD32(esp + 20) + 16u * i, k = RV_KIND(v);
    return k == K_REAL || k == K_BOOL ? LDD(v) : k == K_INT32 ? (double)(int32_t)LD32(v) : k == K_INT64 ? (double)(int64_t)LD64(v) : 0;
}
/* como YYGetInt32; lo que no es un numero (audio_play_sound de algo sin definir) no es ningun sonido */
static int ai(uint32_t esp, uint32_t i) { if (i < LD32(esp + 16)) { uint32_t k = RV_KIND(LD32(esp + 20) + 16u * i); if (k != K_REAL && k != K_BOOL && k != K_INT32 && k != K_INT64) return -1; } double d = ar(esp, i); return d > -2e9 && d < 2e9 ? (int)d : -1; }
static const double *a3(uint32_t esp, uint32_t i, double *v) { for (uint32_t k = 0; k < 3; k++) v[k] = ar(esp, i + k); return v; }
static const char *astr(uint32_t esp) { uint32_t sp = (esp - 64u) & ~15u; ST32(sp, LD32(esp + 20)); ST32(sp + 4, 0); return P(call(f_5559460, sp, 0)); }
#define SNDI(x) { uint64_t t = sceKernelGetProcessTimeWide(); double v[3]; (void)v; double r = (x); uint32_t res = LD32(esp + 4); ST32(res + 12, 0); STD(res, r); vr_snd_call((uint32_t)(sceKernelGetProcessTimeWide() - t)); g_esp = esp + 4; return 0; }
#define SNDV(x) { uint64_t t = sceKernelGetProcessTimeWide(); double v[3]; (void)v; (x); vr_snd_call((uint32_t)(sceKernelGetProcessTimeWide() - t)); g_esp = esp + 4; return 0; }
FN(56ad2c0) SNDI(vr_snd_play(ai(esp, 0), ai(esp, 2), ai(esp, 1)))
FN(56ad320) SNDI(vr_snd_play_at(ai(esp, 0), a3(esp, 1, v), ar(esp, 4), ar(esp, 5), ar(esp, 6), ai(esp, 7), ai(esp, 8)))
FN(56ad3c0) SNDI(vr_snd_play_on(ai(esp, 0), ai(esp, 1), ai(esp, 2), ai(esp, 3)))
FN(56adae0) SNDV(vr_snd_stop(ai(esp, 0)))
FN(56adaa0) SNDV(vr_snd_stop_all())
FN(56ad140) SNDI(vr_snd_playing(ai(esp, 0)))
FN(56acc50) SNDI(vr_snd_exists(ai(esp, 0)))
FN(56ad900) SNDV(vr_snd_gain(ai(esp, 0), (float)ar(esp, 1), ai(esp, 2)))
FN(56ada00) SNDV(vr_snd_pitch(ai(esp, 0), (float)ar(esp, 1)))
FN(56ad060) SNDI(vr_snd_get_pitch(ai(esp, 0)))
FN(56ad9d0) SNDI(vr_snd_length(ai(esp, 0)))
FN(56ad090) SNDI(vr_snd_pos(ai(esp, 0)))
FN(56ad8b0) SNDV(vr_snd_set_pos(ai(esp, 0), ar(esp, 1)))
FN(56aca60) SNDI(vr_snd_stream(astr(esp)))
FN(56acb20) SNDI(vr_snd_unstream(ai(esp, 0)))
FN(56aca30) SNDI(vr_snd_emitter())
FN(56ad420) SNDV(vr_snd_emitter_free(ai(esp, 0)))
FN(56ad570) SNDV(vr_snd_emitter_pos(ai(esp, 0), a3(esp, 1, v)))
FN(56ad4c0) SNDV(vr_snd_emitter_falloff(ai(esp, 0), ar(esp, 1), ar(esp, 2), ar(esp, 3)))
FN(56ad700) SNDV(vr_snd_listener(a3(esp, 0, v)))
FN(56adff0) SNDV(vr_snd_model(ai(esp, 0)))
FN(56ad000) { uint32_t sp = (esp - 64u) & ~15u, res = LD32(esp + 4); ST32(sp, res); ST32(sp + 4, (uint32_t)(uintptr_t)vr_snd_name(ai(esp, 0))); call(f_5549730, sp, 0); g_esp = esp + 4; return 0; }
#endif

/* ---- banco de pruebas (rt_bench: banco.txt en la Vita, H2_BANCO en el PC): la demostracion repite siempre los mismos combates.
   El azar se fija al empezar cada combate y en cada paso de PARTIDA; por paso del motor no vale, porque en un paso del motor
   caben de 0 a 4 de partida segun lo lento que vaya. Cada 300 pasos apunta donde estan los luchadores (deben coincidir). */
int rt_bench; static uint32_t bench_n, bench_k;
#ifdef __vita__
#define blog vr_log
#else
#define blog h2_log
#endif
extern void blog(const char *, ...);
extern uint64_t f_5604d80(uint32_t, uint32_t, uint32_t);
static void bench_seed(uint32_t esp, uint32_t v) { uint32_t sp = (esp - 64u) & ~15u; ST32(sp, v); f_5604d80(sp - 4, 0, 0); }
FN(5589ee0) { if (!rt_bench) return orig_5589ee0(esp, ecx, edx); bench_seed(esp, 20261207u + bench_k); set_real(LD32(esp + 4), 1); g_esp = esp + 4; return 0; }  /* randomize() */
/* random_set_seed(): start_attract_mode pone la hora, que es lo que hacia distinto cada combate */
FN(5589eb0) { if (!rt_bench) return orig_5589eb0(esp, ecx, edx); bench_seed(esp, 20261207u + bench_k); set_real(LD32(esp + 4), 0); g_esp = esp + 4; return 0; }
/* rt_bench 2: la demostracion, 1 contra 1. Elemento de un array global: {.., filas} y en cada fila {largo, RValue *} */
static uint32_t bench_elem(uint32_t esp, uint32_t id, uint32_t i) {
    uint32_t g = LD32(D(0x604a8d8u)), rv = yyref(LD32(LD32(g) + 4), g, id, (esp - 256u) & ~15u);
    uint32_t arr = rv && RV_KIND(rv) == 2 ? LD32(rv) : 0, f = arr ? LD32(arr + 4) : 0;
    return f && i < LD32(f) ? LD32(f + 4) + 16 * i : 0;
}
FN(f0fb70) {  /* start_attract_mode */
    if (!rt_bench) return orig_f0fb70(esp, ecx, edx);
    { extern unsigned rt_game_steps; rt_game_steps = 0; }  /* IA a medio ritmo: la paridad no debe depender de los pasos de antes */
    bench_n = 0; bench_seed(esp, 20261207u + ++bench_k); blog("banco: combate %u%c", (unsigned)bench_k, 10);
    uint64_t r = orig_f0fb70(esp, ecx, edx); uint32_t ge = g_esp;
    static const uint32_t ID[4] = {0x1281, 0x12d3, 0x1277, 0x12c5};  /* player_connected, player_team, player_ai, player_select */
    for (int v = 0; v < 4; v++) { blog("  %x:", (unsigned)ID[v]); for (uint32_t i = 0; i < 8; i++) { uint32_t e = bench_elem(esp, ID[v], i); if (e) blog(" %d", RV_KIND(e) ? -99 : (int)LDD(e)); } blog("%c", 10); }
    if (rt_bench == 2) for (uint32_t i = 2; i <= 4; i += 2) { uint32_t e = bench_elem(esp, 0x1281, i); if (e && !RV_KIND(e)) set_real(e, 0); }
    g_esp = ge; return r;
}
/* Si un paso de partida cuesta cerca de 16,7 ms, recuperar el tiempo (hasta 4 pasos por paso del motor) atrasa todavia mas y se
   hunde a 5 imagenes por segundo. rt_adv_cap: pasos por imagen; los demas se pierden y la partida va algo mas lenta. 0: sin tope.
   NetworkManager_Step_0 no usa el resultado. port_opts.c pone rt_adv_n a cero en cada imagen. */
int rt_adv_cap, rt_adv_n; unsigned rt_adv_done, rt_adv_lost;
/* IA a medio ritmo (opcion IA del menu MODS; H2_IA=1 en el PC): cada maquina piensa (ai_update) un paso de partida si y otro no,
   alternando por numero de jugador. En los pasos sin pensar mantiene lo que tenia sostenido (direcciones, palanca, escudo...) y
   suelta las pulsaciones de un toque (saltar, atacar...), que si no se repetirian. Las reglas no cambian; la maquina reacciona algo
   mas despacio y sus contadores internos avanzan a la mitad. */
int rt_ai_half; unsigned rt_game_steps, rt_ai_think, rt_ai_skip;
static const uint16_t AI_PRESSED[] = {272, 3627, 5266, 1421, 6807, 3639, 5280, 1430, 6815, 3417, 323, 5832, 5627, 5980, 352, 3626, 5264, 1420, 6806, 6265};
FN(24042c0) {  /* ai_update */
    if (!rt_ai_half) return orig_24042c0(esp, ecx, edx);
    uint32_t self = LD32(esp + 4), res = LD32(esp + 12), sp = (esp - 128u) & ~15u, t = LD32(LD32(self) + 4);
    uint32_t pv = yyref(t, self, 4725, sp);  /* player */
    int pl = pv && (RV_KIND(pv) == K_REAL || RV_KIND(pv) == K_BOOL) ? (int)LDD(pv) : 0;
    if (((rt_game_steps + (unsigned)pl) & 1) == 0) { rt_ai_think++; return orig_24042c0(esp, ecx, edx); }
    for (unsigned i = 0; i < sizeof AI_PRESSED / sizeof AI_PRESSED[0]; i++) {
        uint32_t v = yyref(t, self, AI_PRESSED[i], sp);
        if (v && (RV_KIND(v) == K_REAL || RV_KIND(v) == K_BOOL)) STD(v, 0.0);
    }
    rt_ai_skip++; res_clear(esp, res); g_esp = esp + 4; return res;
}
FN(2b536d0) {  /* NetworkAdvanceFrame: un paso de partida */
    rt_adv_n++;
    if (rt_adv_cap && rt_adv_n > rt_adv_cap) { rt_adv_lost++; g_esp = esp + 4; return LD32(esp + 12); }
    rt_adv_done++; rt_game_steps++;
    if (rt_bench && bench_k) {
        uint32_t o = obj_find(3), k, in; if (o && LD32(o + 0x4C)) bench_n++; else bench_n = 0;  /* desde que hay luchadores */
        bench_seed(esp, 20261207u + bench_k * 104729u + bench_n * 7919u);
        if (bench_n && bench_n % 60 == 0 && bench_n % 300) {  /* resumen: para ver en que paso se separan dos pasadas */
            uint32_t hs = 2166136261u; for (k = LD32(o + 0x44); k && (in = LD32(k + 8)); k = LD32(k)) { hs = (hs ^ LD32(in + 0xA0)) * 16777619u; hs = (hs ^ LD32(in + 0xA4)) * 16777619u; }
            blog("banco: combate %u paso %u resumen %08x%c", (unsigned)bench_k, (unsigned)bench_n, hs, 10); }
        if (bench_n && bench_n % 300 == 0) { blog("banco: combate %u paso %u:", (unsigned)bench_k, (unsigned)bench_n); for (k = LD32(o + 0x44); k && (in = LD32(k + 8)); k = LD32(k)) blog(" %d,%d", (int)LDF(in + 0xA0), (int)LDF(in + 0xA4)); blog("%c", 10); }
    }
    return orig_2b536d0(esp, ecx, edx);
}

#ifdef __vita__
/* MemoryManager::Alloc(n, archivo, linea, a cero): hasta 512 bytes salen de siete listas de bloques iguales
   {.., .., primero, usados, libres} cada 0x14 bytes. Sin bloques libres, la original reserva mas. */
FN(559c640) {
    uint32_t n = LD32(esp + 4);
    if (n - 1 < 512 && LD8(D(0x605b464u))) {
        uint32_t c = n <= 8 ? 0 : 29 - __builtin_clz(n - 1), s = D(0x5fc39f4u) + 0x14u * c, b = LD32(s + 8);
        if (b) {
            ST32(s + 8, LD32(b)); ST32(s + 12, LD32(s + 12) + 1); ST32(s + 16, LD32(s + 16) - 1);
            if (LD8(esp + 16)) memset(P(b), 0, 8u << c);
            g_esp = esp + 4; return b;
        }
    }
    return orig_559c640(esp, ecx, edx);
}
/* MemoryManager::Free(p): las zonas de bloques estan en una tabla ordenada {inicio, fin}... con su duena en +4 */
FN(559c800) {
    uint32_t p = LD32(esp + 4), t = LD32(D(0x605b250u)); int32_t n = (int32_t)LD32(D(0x605b24cu)) * 2; uint32_t lo = 0;
    if (!p || with_own(p)) { g_esp = esp + 4; return 0; }
    while (n > 0) { int32_t h = n / 2; if (LD32(t + 4u * (lo + (uint32_t)h)) < p) { lo += (uint32_t)h + 1; n -= h + 1; } else n = h; }
    if (lo & 1) {
        uint32_t o = LD32(LD32(t + 4u * (lo - 1)) + 4);
        if (o) {
            uint32_t sp = esp - 16; ST32(sp, p);
            uint32_t r = (uint32_t)dispatch(LD32(LD32(o) + 12))(sp - 4, o, edx);
            if (r & 0xFF) { g_esp = esp + 4; return r; }
        }
    }
    return orig_559c800(esp, ecx, edx);
}
#endif

#ifndef __vita__
/* Arnes de PC: que reservas de la CRT (> 512 bytes) siguen vivas y quien las pidio (tamano y linea de GML). h2_leak(0) apunta el estado; h2_leak(1) lista lo que ha crecido desde entonces (H2_LEAK). */
#include <stdio.h>
void h2_log(const char *fmt, ...);
typedef struct { uint32_t p, n, site; } lrec;
static lrec lt[1 << 17]; static struct { uint32_t file, line, gml, gl; uint32_t bytes, cnt, b0, c0; } ls[4096]; static uint32_t nls;
int h2_leak_on;
static uint32_t lsite(uint32_t f, uint32_t l) {
    uint32_t t = LD32(D(0x604a560u)), g = t ? LD32(t + 4) : 0, gl = t ? LD32(t + 8) : 0, i = ((g >> 2) * 31u + gl) * 2654435761u >> 20;
    for (uint32_t k = 0; k < 4096; k++, i = (i + 1) & 4095) {
        if (ls[i].file && ls[i].gml == g && ls[i].gl == gl) return i;
        if (!ls[i].file) { ls[i].file = 1; ls[i].line = l; ls[i].gml = g; ls[i].gl = gl; nls = 4096; return i; }
    }
    return 0;
}
static void ladd(uint32_t p, uint32_t n, uint32_t f, uint32_t l) {
    if (!p || n <= 512) return;
    for (uint32_t i = (p >> 4) * 2654435761u >> 15, k = 0; k < (1u << 17); k++, i = (i + 1) & 0x1FFFF)
        if (lt[i].p <= 1) { uint32_t s = lsite(f, l); ls[s].line = n; lt[i].p = p; lt[i].n = n; lt[i].site = s; ls[s].bytes += n; ls[s].cnt++; return; }
}
static void ldel(uint32_t p) {
    for (uint32_t i = (p >> 4) * 2654435761u >> 15, k = 0; p && k < (1u << 17) && lt[i].p; k++, i = (i + 1) & 0x1FFFF)
        if (lt[i].p == p) { ls[lt[i].site].bytes -= lt[i].n; ls[lt[i].site].cnt--; lt[i].p = 1; return; }
}
/* malloc y free de la CRT, por debajo de todos los gestores del motor */
extern char __ImageBase;
static void lstack(uint32_t n) {  /* quien llama, por las direcciones de vuelta que hay en la pila real */
    uint32_t *q = (uint32_t *)__builtin_frame_address(0), b = (uint32_t)&__ImageBase; char t[400]; int k = 0, m = 0;
    for (int i = 0; i < 1500 && k < 16; i++) { uint32_t r = q[i] - b; if (r > 0x1010 && r < 0x9000000 && (((uint8_t *)q[i])[-5] == 0xE8 || (((uint8_t *)q[i])[-2] == 0xFF && (((uint8_t *)q[i])[-1] & 0x38) == 0x10))) { m += snprintf(t + m, sizeof t - m, " %x", r); k++; } }
    h2_log("pila de una reserva de %u:%s%c", n, t, 10);
}
FN(578ee3e) {
    uint32_t n = LD32(esp + 4); uint64_t r = orig_578ee3e(esp, ecx, edx);
    if (h2_leak_on) { ladd((uint32_t)r, n, 0, n); static int c; uint32_t t = LD32(D(0x604a560u)); if (n > 4096 && t && h2_leak_on == 2 && strstr(P(LD32(t + 4)), "pHurtBox_Other_12") && c++ < 12) lstack(n); }
    return r;
}
FN(5780fca) { if (h2_leak_on) ldel(LD32(esp + 4)); return orig_5780fca(esp, ecx, edx); }
void h2_leak(int report) {
    if (!report) { h2_leak_on = 2; for (uint32_t i = 0; i < nls; i++) { ls[i].b0 = ls[i].bytes; ls[i].c0 = ls[i].cnt; } return; }
    for (int k = 0; k < 25; k++) {
        uint32_t b = 0; int32_t m = 0;
        for (uint32_t i = 0; i < nls; i++) if ((int32_t)(ls[i].bytes - ls[i].b0) > m) { m = (int32_t)(ls[i].bytes - ls[i].b0); b = i; }
        if (m < 20000) break;
        h2_log("fuga: +%d KiB en %d bloques, %s:%u, script %s:%d%c", m / 1024, (int)(ls[b].cnt - ls[b].c0), "ultimo tamano", ls[b].line, ls[b].gml ? (char *)P(ls[b].gml) : "-", (int)ls[b].gl, 10);
        ls[b].b0 = ls[b].bytes;
    }
}
#endif
