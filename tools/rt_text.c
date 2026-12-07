/* Texto del juego mas barato (Vita y arnes de PC). Rivals hace el borde de cada texto dibujandolo entero de 9 a
   26 veces, y GameMaker repite cada vez todo el trabajo: copiar la cadena, partirla en lineas, medir y buscar
   cada letra. Aqui se guardan los vertices de la primera vez y las demas solo se desplazan.
   Sustituye en la tabla de dispatch() a draw_text (0x5581cd0) y draw_text_transformed (0x5582200):
   void f(RValue &res, self, other, argc, RValue *args). Los vertices los reserva 0x5672630(primitiva, textura,
   paso, n); rtn_5672630 (rt_native.h) los apunta mientras se graba.
   Con alfa global 0 no se dibuja nada. Las entradas caducan a las 2048 llamadas (fuentes con letras dinamicas). */
#include <stdlib.h>
#include <string.h>
#include "rt_native.h"

typedef uint64_t (*xf)(uint32_t, uint32_t, uint32_t);
extern uint64_t f_5581cd0(uint32_t, uint32_t, uint32_t), f_5582200(uint32_t, uint32_t, uint32_t), f_5672630(uint32_t, uint32_t, uint32_t);
void dispatch_override(uint32_t a, xf f);

#define MAXSEG 8
#define MAXV 1200
typedef struct { uint32_t f[9]; char s[128]; } tkey;
typedef struct { tkey k; float x, y; uint32_t born; int nseg, cap; uint32_t tex[MAXSEG], n[MAXSEG]; uint8_t *v; } tent;
static tent tab[256];
static uint32_t calls, live;
uint32_t g_text_n[3];  /* reutilizados, dibujados por GameMaker, transparentes */

static struct { uint32_t p, tex, n; } rec[MAXV / 6]; static int nrec = -1, bad;  /* nrec >= 0: grabando */
uint64_t rtn_5672630(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t prim = LD32(esp), tex = LD32(esp + 4), st = LD32(esp + 8), n = LD32(esp + 12);
    uint64_t r = f_5672630(esp - 4, ecx, edx);
    if (nrec >= 0) {
        if (prim != 4 || st != 24 || !(uint32_t)r || nrec >= MAXV / 6) bad = 1;
        else { rec[nrec].p = (uint32_t)r; rec[nrec].tex = tex; rec[nrec].n = n; nrec++; }
    }
    return r;
}
static float argf(uint32_t a) { return (float)LDD(a); }

static uint64_t text(uint32_t esp, uint32_t ecx, uint32_t edx, xf orig, int extra) {
    uint32_t a = LD32(esp + 0x14), sv = a + 0x20, st; const char *s; size_t len;
    if (!LD32(D(0x5fc3924u))) { g_text_n[2]++; g_esp = esp + 4; return 0; }
    for (int i = 0; i < 3 + extra; i++) if (i != 2 && RV_KIND(a + 16u * i) != K_REAL) return orig(esp, ecx, edx);
    if (RV_KIND(sv) != K_STRING || !(st = LD32(sv)) || !LD32(st)) return orig(esp, ecx, edx);
    s = P(LD32(st)); len = strlen(s);
    if (len >= sizeof tab[0].k.s || nrec >= 0) return orig(esp, ecx, edx);
    tkey k; memset(&k, 0, sizeof k);
    k.f[0] = LD32(D(0x5fc79e8u)); k.f[1] = LD32(D(0x6281a94u)); k.f[2] = LD32(D(0x6281a98u));  /* fuente y alineacion */
    k.f[3] = LD32(D(0x5fc3920u)); k.f[4] = LD32(D(0x6072724u)); k.f[5] = LD8(D(0x6281a9du));   /* color, profundidad */
    for (int i = 0; i < extra; i++) { float v = argf(a + 16u * (3 + i)); memcpy(&k.f[6 + i], &v, 4); }
    if (!extra) k.f[6] = 0xFFFFFFFFu;
    memcpy(k.s, s, len);
    uint32_t h = 2166136261u; for (size_t i = 0; i < sizeof k.f + len; i++) h = (h ^ ((const uint8_t *)&k)[i]) * 16777619u;
    tent *e = &tab[(h ^ (h >> 15)) & 255]; float x = argf(a), y = argf(a + 16);
    calls++;
    if (e->nseg && calls - e->born < 2048 && !memcmp(&e->k, &k, sizeof k)) {
        float dx = x - e->x, dy = y - e->y; const uint8_t *v = e->v;
        for (int i = 0; i < e->nseg; i++) {
            uint32_t sp = esp - 16; ST32(sp, 4); ST32(sp + 4, e->tex[i]); ST32(sp + 8, 24); ST32(sp + 12, e->n[i]);
            uint32_t p = (uint32_t)f_5672630(sp - 4, ecx, edx); if (!p) break;
            uint8_t *o = P(p); memcpy(o, v, 24u * e->n[i]); v += 24u * e->n[i];
            for (uint32_t j = 0; j < e->n[i]; j++, o += 24) { float q[2]; memcpy(q, o + 12, 8); q[0] += dx; q[1] += dy; memcpy(o + 12, q, 8); }
        }
        g_text_n[0]++; g_esp = esp + 4; return 0;
    }
    nrec = 0; bad = 0; uint64_t r = orig(esp, ecx, edx); int m = nrec; nrec = -1; g_text_n[1]++;
    e->nseg = 0;
    uint32_t tot = 0; for (int i = 0; i < m; i++) tot += rec[i].n;
    if (bad || !m || tot > MAXV) return r;
    if ((int)tot > e->cap) {
        if (live + 24u * (tot - (uint32_t)e->cap) > (3u << 20)) return r;
        uint8_t *q = realloc(e->v, 24u * tot); if (!q) return r;
        live += 24u * (tot - (uint32_t)e->cap); e->v = q; e->cap = (int)tot;
    }
    int g = 0; uint8_t *o = e->v;
    for (int i = 0; i < m; i++) {
        if (!g || e->tex[g - 1] != rec[i].tex) { if (g == MAXSEG) return r; e->tex[g] = rec[i].tex; e->n[g++] = 0; }
        memcpy(o, P(rec[i].p), 24u * rec[i].n); o += 24u * rec[i].n; e->n[g - 1] += rec[i].n;
    }
    e->k = k; e->x = x; e->y = y; e->born = calls; e->nseg = g;
    return r;
}
static uint64_t t_draw(uint32_t esp, uint32_t ecx, uint32_t edx) { return text(esp, ecx, edx, f_5581cd0, 0); }
static uint64_t t_transformed(uint32_t esp, uint32_t ecx, uint32_t edx) { return text(esp, ecx, edx, f_5582200, 3); }
void rt_text_init(void) { dispatch_override(0x5581cd0u, t_draw); dispatch_override(0x5582200u, t_transformed); }
