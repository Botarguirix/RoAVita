/* Depuracion en la Vita: anillo con las ultimas 40 llamadas del GML a funciones integradas de
   GameMaker (CallLegacyFunction, 0x5549fd0), con nombre y tres primeros argumentos, como en el arnes
   de PC. El traductor inserta h2_logargs/h2_logret en las funciones de X86C_LOGRET (build_all.sh las
   traduce con X86C_LOGRET=5549fd0 cuando hace falta). vr_dump_calls() lo vuelca en run.txt. */
#include <stdio.h>
#include <stdlib.h>
#include "vr.h"

static char ring[40][400];
static uint32_t ring_k;
static FILE *cf;    /* ux0:data/rivals/calls.txt: todas las llamadas (comparar con H2_CALLS del PC) */
static char *cbuf;

static int ok_ptr(uint32_t p) { return p >= 0x81000000u && p < 0xA0000000u; }
static void rv_text(char *o, size_t n, uint32_t rv) {
    if (!ok_ptr(rv)) { snprintf(o, n, "?"); return; }
    uint32_t k = LD32(rv + 12) & 0xFFFFFFu;
    if (k == 1 && ok_ptr(LD32(rv)) && ok_ptr(LD32(LD32(rv)))) {
        const char *c = P(LD32(LD32(rv))); size_t j = 0; o[j++] = '"';
        for (; *c && j < n - 3 && j < 120; c++) o[j++] = (*c >= 32 && *c < 127) ? *c : '?';
        o[j++] = '"'; o[j] = 0;
    } else if (k == 0 || k == 13) snprintf(o, n, "%g", LDD(rv));
    else snprintf(o, n, "k%x:%08x", (unsigned)k, (unsigned)LD32(rv));
}
void h2_logargs(uint32_t f, uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    if (f != 0x5549fd0u) return;
    uint32_t argc = LD32(esp + 16), id = LD32(esp + 20), args = LD32(esp + 24);
    uint32_t tab = LD32(D(0x6063B90u)), ent = tab + id * 0x4Cu;
    char nm[40] = "?";
    if (ok_ptr(tab) && ok_ptr(ent)) {
        const char *c = P(ent); int j = 0;
        for (; j < 39 && c[j] >= 32 && c[j] < 127; j++) nm[j] = c[j];
        nm[j] = 0;
        if (!j && ok_ptr(LD32(ent))) { c = P(LD32(ent)); for (j = 0; j < 39 && c[j] >= 32 && c[j] < 127; j++) nm[j] = c[j]; nm[j] = 0; }
    }
    char *o = ring[ring_k++ % 40]; int n = snprintf(o, 400, "#%u %s(", (unsigned)id, nm);
    for (uint32_t k = 0; k < argc && k < 3 && n < 260; k++) {
        char t[128]; rv_text(t, sizeof t, ok_ptr(args) ? LD32(args + 4 * k) : 0);
        n += snprintf(o + n, 400 - n, "%s%s", k ? ", " : "", t);
    }
    snprintf(o + n, 400 - n, ")");
    /* todas las llamadas a ux0:data/rivals/calls.txt (para comparar con el arnes de PC, H2_CALLS) */
    if (!cf) { cf = fopen("ux0:data/rivals/calls.txt", "w"); cbuf = malloc(1u << 20); if (cf && cbuf) setvbuf(cf, cbuf, _IOFBF, 1u << 20); }
    if (cf) { fputs(o, cf); fputc('\n', cf); if (ring_k % 20000 == 0) fflush(cf); }
}
void h2_logret(uint32_t f, uint32_t at, uint32_t eax) { (void)f; (void)at; (void)eax; }
void vr_dump_calls(void) {
    if (cf) fflush(cf);
    /* pila de GML de GameMaker (SYYStackTrace): cabeza en 0x604a560; cada nivel {siguiente, nombre,
       linea}, montado por cada script YYC en su marco y con la linea actualizada al avanzar */
    vr_log("pila de GML (la mas reciente primero):\n");
    uint32_t p = LD32(D(0x604a560u));
    for (int i = 0; i < 24 && ok_ptr(p); i++, p = LD32(p)) {
        uint32_t nm = LD32(p + 4);
        vr_log("  %s linea %d\n", ok_ptr(nm) ? (const char *)P(nm) : "?", (int)LD32(p + 8));
    }
    vr_log("ultimas llamadas a funciones integradas (la mas reciente al final), %u en total:\n", (unsigned)ring_k);
    for (uint32_t k = ring_k > 40 ? ring_k - 40 : 0; k < ring_k; k++) vr_log("  %s\n", ring[k % 40]);
}
