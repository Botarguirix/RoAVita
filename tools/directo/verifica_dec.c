/* Comprueba x86dec.c con objdump: misma longitud en cada instruccion de las funciones gml y rt.
   uso: verifica_dec roa.exe funciones.tsv < salida de objdump -d --no-show-raw-insn (o con addrs ya filtradas) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x86dec.h"
static int norel(void *c, uint32_t v) { (void)c; (void)v; return 0; }
int main(int n, char **v) {
    FILE *f = fopen(v[1], "rb"); fseek(f, 0, 2); long sz = ftell(f); rewind(f); uint8_t *d = malloc(sz); if (fread(d, 1, sz, f) != (size_t)sz) return 1; fclose(f);
    uint32_t (*F)[2] = malloc(8 * 600000); uint32_t nf = 0; char l[4096]; f = fopen(v[2], "r"); (void)n;
    while (fgets(l, sizeof l, f)) { char *p = l; uint32_t a = strtoul(p, &p, 16), b = strtoul(p, &p, 16); char *q = strchr(p + 1, '\t'); if (!a || !q) continue; q++;
        if (!strncmp(q, "eh", 2)) continue; F[nf][0] = a; F[nf][1] = b; nf++; }
    uint32_t base = 0x400000, off = 0x400, va = 0x1000;  /* .text de este exe: comprobado abajo */
    uint32_t pe = *(uint32_t *)(d + 0x3C), s = pe + 24 + *(uint16_t *)(d + pe + 20); va = *(uint32_t *)(d + s + 12); off = *(uint32_t *)(d + s + 20);
    uint32_t pa = 0, k = 0, nok = 0, bad = 0, hist[1024] = {0}; char pl[256] = "";
    while (fgets(l, sizeof l, stdin)) {
        if (l[0] != ' ') continue;
        char *e; uint32_t a = strtoul(l, &e, 16); if (*e != ':') continue;
        while (k + 1 < nf && F[k + 1][0] <= pa) k++;
        if (pa && pa >= F[k][0] && a <= F[k][1]) {
            x86ins i; const uint8_t *p = d + off + (pa - base - va); int len = x86_decode(p, pa, 16, norel, 0, &i);
            if (len == (int)(a - pa)) nok++;
            else { bad++; int h = p[0] == 0x0F ? 256 + p[1] : p[0]; if (hist[h]++ < 2) printf("%x: %d y no %u: %s", pa, len, a - pa, pl); }
        }
        pa = a; snprintf(pl, sizeof pl, "%s", e);
    }
    printf("iguales %u, distintas %u\n", nok, bad);
    for (int h = 0; h < 512; h++) if (hist[h] > 2) printf(" %s%02x x%u", h > 255 ? "0f" : "", h & 255, hist[h]);
    printf("\n"); return 0;
}
