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
/* HUD a medio ritmo (opcion del menu MODS en la Vita; H2_HUD=1 en el PC). El Draw GUI del HUD (0x41200f0) se dibuja en una
   superficie una imagen si y otra no; en las otras solo se pinta esa superficie. Lo unico que el evento cambia es draw_time
   (variable 1475: +1 por imagen, vuelve a 0 al llegar a 40, para parpadeos): en las imagenes sin evento se lleva igual aqui.
   El HUD dibuja en pixeles de la ventana (1920x1080 en el PC), no del GUI: la superficie tiene el tamano de la ventana y se
   pinta a escala GUI/ventana. La superficie se rellena con el alfa aparte (src_alpha, inv_src_alpha | one, inv_src_alpha) y se pinta premultiplicada. */
#ifndef __vita__
#include <stdlib.h>
#endif
int rt_hud_half;
extern uint64_t f_41200f0(uint32_t, uint32_t, uint32_t), f_5549fd0(uint32_t, uint32_t, uint32_t);
uint32_t yyref(uint32_t t, uint32_t self, uint32_t id, uint32_t esp);
static double gmv(uint32_t sp, uint32_t self, uint32_t id, int argc, const double *a) {
    uint32_t av = sp + 32, rv = sp + 64, res = sp + 224;
    for (int i = 0; i < argc; i++) { STD(rv + 16u * i, a[i]); ST32(rv + 16u * i + 8, 0); ST32(rv + 16u * i + 12, 0); ST32(av + 4u * i, rv + 16u * i); }
    memset(P(res), 0, 16);
    ST32(sp, self); ST32(sp + 4, self); ST32(sp + 8, res); ST32(sp + 12, (uint32_t)argc); ST32(sp + 16, id); ST32(sp + 20, av);
    f_5549fd0(sp - 4, 0, 0);
    uint32_t k = RV_KIND(res); return k == 0 || k == 13 ? LDD(res) : k == 2 ? (double)(int32_t)LD32(res) : 0.0;
}
#define GM(id, n, ...) gmv(sp, self, id, n, (const double[8]){__VA_ARGS__})
enum { G_SURF_CREATE = 440, G_SURF_EXISTS = 444, G_SET_TARGET = 449, G_RESET_TARGET = 452, G_CLEAR_ALPHA = 353, G_DRAW_SURF = 455,
       G_BLEND = 844, G_BLEND_EXT = 845, G_BLEND_SEP = 846, G_GUI_W = 1701, G_GUI_H = 1702, G_DRAW_SURF_EXT = 456, G_WIN_W = 312 };
unsigned rt_hud_redo, rt_hud_reuse;
static uint64_t hud_gui(uint32_t esp, uint32_t ecx, uint32_t edx) {
    if (!rt_hud_half) return f_41200f0(esp, ecx, edx);
    static unsigned n; static double surf = -1, k = 1; static uint32_t last;
    uint32_t self = LD32(esp + 4), sp = (esp - 1024u) & ~15u;
    /* la primera vez con esta instancia, el evento entero: crea sus variables (draw_time entre ellas) */
    uint32_t dt = (n++ & 1) && self == last ? yyref(LD32(LD32(self) + 4), self, 1475, sp - 64) : 0;
    int redo = !dt || RV_KIND(dt) != 0 || surf < 0 || GM(G_SURF_EXISTS, 1, surf, 0, 0, 0) == 0;
    uint64_t r = 0;
    if (redo) {
        if (surf < 0 || GM(G_SURF_EXISTS, 1, surf, 0, 0, 0) == 0)
            { double w = GM(G_GUI_W, 0, 0), h = GM(G_GUI_H, 0, 0), ww = GM(G_WIN_W, 0, 0); k = w > 0 && ww > 0 ? ww / w : 1; surf = GM(G_SURF_CREATE, 2, w * k, h * k); }
        GM(G_SET_TARGET, 1, surf, 0, 0, 0);
        GM(G_CLEAR_ALPHA, 2, 0, 0, 0, 0);
        GM(G_BLEND_SEP, 4, 5, 6, 2, 6);
        r = f_41200f0(esp, ecx, edx);
        GM(G_BLEND, 1, 0, 0, 0, 0);
        GM(G_RESET_TARGET, 0, 0, 0, 0, 0);
        last = self; rt_hud_redo++;
    } else {
        double v = LDD(dt) + 1.0; if (v >= 40.0) v = 0.0; STD(dt, v); rt_hud_reuse++;
    }
    GM(G_BLEND_EXT, 2, 2, 6, 0, 0);
    GM(G_DRAW_SURF_EXT, 8, surf, 0, 0, 1 / k, 1 / k, 0, 16777215, 1);
    GM(G_BLEND, 1, 0, 0, 0, 0);
    g_esp = esp + 4; return r;
}
void rt_text_init(void) {
    dispatch_override(0x5581cd0u, t_draw); dispatch_override(0x5582200u, t_transformed); dispatch_override(0x41200f0u, hud_gui);
#ifndef __vita__
    { const char *e = getenv("H2_HUD"); rt_hud_half = e && *e == '1'; }
#endif
}
