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
/* RValue *YYObjectBase::InternalGetYYVarRef(id): thiscall, ret 4; si no existe, la original la crea */
FN(5553410) {
    uint32_t m = LD32(ecx + 0x2C), i;
    if (m && (i = hfind(m, LD32(esp + 4))) != 0xFFFFFFFFu) { uint32_t v = LD32(LD32(m + 16) + i * 12u); g_esp = esp + 8; return v; }
    return orig_5553410(esp, ecx, edx);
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
    if (!p) { g_esp = esp + 4; return 0; }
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
