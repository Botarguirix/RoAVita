/* Texto del juego mas barato (Vita y arnes de PC). Rivals hace el borde de cada texto dibujandolo entero de 9 a
   26 veces, y GameMaker repite cada vez todo el trabajo: copiar la cadena, partirla en lineas, medir y buscar
   cada letra. Aqui se guardan los vertices de la primera vez y las demas solo se desplazan.
   Sustituye en la tabla de dispatch() a draw_text (0x5581cd0), draw_text_ext (0x5581e50) y draw_text_transformed (0x5582200):
   void f(RValue &res, self, other, argc, RValue *args). Los vertices los reserva 0x5672630(primitiva, textura,
   paso, n); rtn_5672630 (rt_native.h) los apunta mientras se graba.
   Con alfa global 0 no se dibuja nada. Las entradas caducan a las 2048 llamadas (fuentes con letras dinamicas). */
#include <stdlib.h>
#include <string.h>
#include "rt_native.h"

typedef uint64_t (*xf)(uint32_t, uint32_t, uint32_t);
extern uint64_t f_5581cd0(uint32_t, uint32_t, uint32_t), f_5582200(uint32_t, uint32_t, uint32_t), f_5581e50(uint32_t, uint32_t, uint32_t), f_5672630(uint32_t, uint32_t, uint32_t);
void dispatch_override(uint32_t a, xf f);

#define MAXSEG 8
#define MAXV 1200
typedef struct { uint32_t f[9]; char s[256]; } tkey;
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
/* ---- textos con borde enteros: draw_white_text_outline(x, y, borde, texto), draw_text_outline_color(x, y, texto, borde, color,
   color del borde) y draw_text_outline_color_ext (con separacion y ancho, los del tutorial) piden el mismo texto de 9 a 26 veces, y la seleccion de personaje pinta asi casi todo (290 textos por imagen).
   Se guardan los vertices de todo el conjunto, por argumentos y estado de dibujo, y las demas veces salen de una pieza. */
#define OMAXV 16384
#define OSEG 6
typedef struct { uint32_t f[9], argc; double a[8]; char s[248]; } okey;
typedef struct { okey k; float x, y; uint32_t born, cap; int nseg; uint32_t tex[OSEG], n[OSEG]; uint8_t *v; } oent;
static oent otab[256]; static uint32_t ocalls, olive; uint32_t g_outl_n[3];  /* conjuntos repetidos, hechos, no guardables */
static uint8_t *obuf; static uint32_t otot, otex[OSEG], on[OSEG]; static int orec, oseg, obad;
static void o_add(uint32_t tex, const void *v, uint32_t n) {
    if (!orec || obad) return;
    if (otot + n > OMAXV) { obad = 1; return; }
    if (!oseg || otex[oseg - 1] != tex) { if (oseg == OSEG) { obad = 1; return; } otex[oseg] = tex; on[oseg++] = 0; }
    memcpy(obuf + 24u * otot, v, 24u * n); otot += n; on[oseg - 1] += n;
}
static void put_verts(uint32_t esp, uint32_t ecx, uint32_t edx, uint32_t tex, const uint8_t *v, uint32_t n, float dx, float dy) {
    while (n) {
        uint32_t m = n > MAXV ? MAXV : n, sp = esp - 16; ST32(sp, 4); ST32(sp + 4, tex); ST32(sp + 8, 24); ST32(sp + 12, m);
        uint32_t p = (uint32_t)f_5672630(sp - 4, ecx, edx); if (!p) return;
        uint8_t *o = P(p); memcpy(o, v, 24u * m); v += 24u * m; n -= m;
        if (dx != 0 || dy != 0) for (uint32_t j = 0; j < m; j++) { float q[2]; memcpy(q, o + 24u * j + 12, 8); q[0] += dx; q[1] += dy; memcpy(o + 24u * j + 12, q, 8); }
    }
}
uint64_t text_outline(uint32_t esp, uint32_t ecx, uint32_t edx, xf orig, uint32_t which) {
    uint32_t res = LD32(esp + 12), argc = LD32(esp + 16), av = LD32(esp + 20), st = 0; okey k; float x, y;
    if (orec || nrec >= 0 || argc < 4 || argc > 8 || !LD32(D(0x5fc3924u)) || !((LD32(res + 12) - 1) & 0xFFFFFCu)) return orig(esp, ecx, edx);
    memset(&k, 0, sizeof k);
    for (uint32_t i = 0; i < argc; i++) {
        uint32_t v = LD32(av + 4 * i), kd = RV_KIND(v);
        if (kd == K_REAL) k.a[i] = LDD(v);
        else if (kd == K_STRING && !st && i > 1 && (st = LD32(v)) && LD32(st)) {
            size_t l = strlen(P(LD32(st))); if (l >= sizeof k.s) return orig(esp, ecx, edx);
            memcpy(k.s, P(LD32(st)), l); k.a[i] = -1e300;
        } else return orig(esp, ecx, edx);
    }
    x = (float)k.a[0]; y = (float)k.a[1];
    k.a[0] -= __builtin_floor(k.a[0]); k.a[1] -= __builtin_floor(k.a[1]);  /* solo la fraccion: el conjunto se desplaza en puntos enteros */
    k.argc = argc; k.f[0] = LD32(D(0x5fc79e8u)); k.f[1] = LD32(D(0x6281a94u)); k.f[2] = LD32(D(0x6281a98u)); k.f[3] = LD32(D(0x5fc3920u));
    k.f[4] = LD32(D(0x6072724u)); k.f[5] = LD8(D(0x6281a9du)); k.f[6] = which; k.f[7] = LD32(D(0x5fc3924u));
    uint32_t h = 2166136261u; for (size_t i = 0; i < sizeof k; i += 4) { uint32_t w; memcpy(&w, (const uint8_t *)&k + i, 4); h = (h ^ w) * 16777619u; }
    oent *e = &otab[(h ^ (h >> 15)) & 255]; ocalls++;
    if (e->nseg && ocalls - e->born < 1024 + (h >> 22) && !memcmp(&e->k, &k, sizeof k)) {  /* caducan escalonados, no todos en la misma imagen */
        const uint8_t *v = e->v;
        for (int i = 0; i < e->nseg; i++) { put_verts(esp, ecx, edx, e->tex[i], v, e->n[i], x - e->x, y - e->y); v += 24u * e->n[i]; }
        g_outl_n[0]++; ST32(res, 0); ST32(res + 4, 0); ST32(res + 12, 0); g_esp = esp + 4; return res;
    }
    if (!obuf && !(obuf = malloc(24u * OMAXV))) return orig(esp, ecx, edx);
    orec = 1; oseg = 0; obad = 0; otot = 0; uint64_t r = orig(esp, ecx, edx); orec = 0; e->nseg = 0;
    if (obad || !otot || LD32(D(0x5fc3920u)) != k.f[3] || LD32(D(0x5fc3924u)) != k.f[7]) { g_outl_n[2]++; return r; }  /* si cambia el color, no vale */
    if (otot > e->cap) {
        if (olive + 24u * (otot - e->cap) > (5u << 20)) { g_outl_n[2]++; return r; }
        uint8_t *q = realloc(e->v, 24u * otot); if (!q) return r;
        olive += 24u * (otot - e->cap); e->v = q; e->cap = otot;
    }
    memcpy(e->v, obuf, 24u * otot); memcpy(e->tex, otex, sizeof otex); memcpy(e->n, on, sizeof on);
    memcpy(&e->k, &k, sizeof k); e->x = x; e->y = y; e->born = ocalls; e->nseg = oseg; g_outl_n[1]++;
    return r;
}
static float argf(uint32_t a) { return (float)LDD(a); }

static uint64_t text(uint32_t esp, uint32_t ecx, uint32_t edx, xf orig, int extra) {
    uint32_t a = LD32(esp + 0x14), sv = a + 0x20, st; const char *s; size_t len;
    if (!LD32(D(0x5fc3924u))) { g_text_n[2]++; g_esp = esp + 4; return 0; }
    for (int i = 0; i < 3 + extra; i++) if (i != 2 && RV_KIND(a + 16u * i) != K_REAL) { obad = 1; return orig(esp, ecx, edx); }
    if (RV_KIND(sv) != K_STRING || !(st = LD32(sv)) || !LD32(st)) { obad = 1; return orig(esp, ecx, edx); }
    s = P(LD32(st)); len = strlen(s);
    if (len >= sizeof tab[0].k.s || nrec >= 0) { obad = 1; return orig(esp, ecx, edx); }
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
            uint32_t p = (uint32_t)f_5672630(sp - 4, ecx, edx); if (!p) { obad = 1; break; }
            uint8_t *o = P(p); memcpy(o, v, 24u * e->n[i]); v += 24u * e->n[i];
            if (dx != 0 || dy != 0) for (uint32_t j = 0; j < e->n[i]; j++) { float q[2]; memcpy(q, o + 24u * j + 12, 8); q[0] += dx; q[1] += dy; memcpy(o + 24u * j + 12, q, 8); }
            o_add(e->tex[i], o, e->n[i]);
        }
        g_text_n[0]++; g_esp = esp + 4; return 0;
    }
    nrec = 0; bad = 0; uint64_t r = orig(esp, ecx, edx); int m = nrec; nrec = -1; g_text_n[1]++;
    if (bad || !m) obad = 1; else for (int i = 0; i < m; i++) o_add(rec[i].tex, P(rec[i].p), rec[i].n);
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
static uint64_t t_ext(uint32_t esp, uint32_t ecx, uint32_t edx) { return text(esp, ecx, edx, f_5581e50, 2); }  /* draw_text_ext(x, y, texto, separacion, ancho) */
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

/* Fondos de escenario fuera (opcion FONDOS del menu MODS en la Vita; H2_FONDO=1 en el PC): no se ejecutan los eventos de dibujo
   de los objetos que pintan el fondo de cada escenario (draw_*_bgs y parecidos). Solo dibujan: la partida no cambia. */
int rt_fondo;
#define FONDO(a) extern uint64_t f_##a(uint32_t, uint32_t, uint32_t);     static uint64_t fo_##a(uint32_t esp, uint32_t ecx, uint32_t edx) { if (rt_fondo) { g_esp = esp + 4; return 0; } return f_##a(esp, ecx, edx); }
FONDO(3dce440)  /* draw_abyss_bgs_Draw_72 */
FONDO(452f810)  /* draw_boss_bgs_Draw_72 */
FONDO(3eeabb0)  /* draw_cavern_bgs_Draw_72 */
FONDO(3fc0d00)  /* draw_creatures_bgs_Draw_72 */
FONDO(3fdc060)  /* draw_dungeons_bg_Draw_72 */
FONDO(3e6ca20)  /* draw_fog_bg_Draw_72 */
FONDO(3e82e10)  /* draw_guss_bg_Draw_72 */
FONDO(3eccaa0)  /* draw_gusto_bg_Draw_72 */
FONDO(3d866d0)  /* draw_holy_bgs_Draw_72 */
FONDO(3d49c20)  /* draw_ice_bgs_Draw_72 */
FONDO(3d614c0)  /* draw_mount_bgs_Draw_72 */
FONDO(3c36c60)  /* draw_sfront_bgs_Draw_72 */
FONDO(3d2a0d0)  /* draw_smoke_bgs_Draw_72 */
FONDO(3d3ba00)  /* draw_smoke_bgs_custom_Draw_72 */
FONDO(3bb58c0)  /* draw_tether_bgs_Draw_72 */
FONDO(46ecf10)  /* draw_tut_bgs_Draw_72 */
FONDO(3c2f640)  /* draw_tut_stage_bgs_Draw_72 */
FONDO(3cef910)  /* draw_water_bg_Draw_72 */
FONDO(3f5e770)  /* draw_wsair_bgs_Draw_72 */
FONDO(3fb0fa0)  /* draw_wsearth_bgs_Draw_72 */
FONDO(3f12100)  /* draw_wsfire_bgs_Draw_72 */
FONDO(3f1e440)  /* draw_wswater_bgs_Draw_72 */
FONDO(3d26940)  /* tree_level_bgs_Draw_72 */
FONDO(3cc1a00)  /* firebg_anim_spr_Draw_72 */
FONDO(3c7ede0)  /* grass_bg_anim_Draw_72 */
FONDO(3c5a9a0)  /* plasma_bg_anim_Draw_72 */
FONDO(3c44050)  /* poison_bg_anim_Draw_72 */
FONDO(3c8f5a0)  /* steam_bg_anim_Draw_72 */
FONDO(3cc42b0)  /* draw_ships_obj_Draw_72 */
FONDO(3cfd650)  /* CEO_crowd_anim_spr_Draw_72 */
/* string_width y string_height(texto) guardados por fuente: los scripts de texto miden siempre las mismas cadenas (para saber que
   fuente hay puesta y para centrar). Solo dependen de la fuente y del texto. En el PC se calculan tambien con el motor y
   g_strm_n[2] cuenta las diferencias. */
typedef struct { uint32_t font, which, born; char s[52]; double v; } ment;
static ment mtab[512]; static uint32_t mcalls; uint32_t g_strm_n[3];
static uint64_t measure(uint32_t esp, uint32_t ecx, uint32_t edx, xf orig, uint32_t which) {
    uint32_t res = LD32(esp + 4), v = LD32(esp + 20), st; const char *t; size_t len;
    if ((int32_t)LD32(esp + 16) < 1 || RV_KIND(v) != K_STRING || !(st = LD32(v)) || !LD32(st) || (len = strlen(t = P(LD32(st)))) >= sizeof mtab[0].s) return orig(esp, ecx, edx);
    uint32_t f = LD32(D(0x5fc79e8u)), h = (f * 31 + which) ^ 2166136261u; for (size_t i = 0; i < len; i++) h = (h ^ (uint8_t)t[i]) * 16777619u;
    ment *e = &mtab[(h ^ (h >> 13)) & 511]; mcalls++;
    int hit = e->born && e->font == f && e->which == which && mcalls - e->born < 8192 && !memcmp(e->s, t, len + 1);
#ifdef __arm__
    if (hit) { g_strm_n[0]++; ST32(res + 12, 0); STD(res, e->v); g_esp = esp + 4; return 0; }
#endif
    uint64_t r = orig(esp, ecx, edx); double d = LDD(res);
    if (hit) { g_strm_n[0]++; if (d != e->v) g_strm_n[2]++; return r; }
    g_strm_n[1]++; e->font = f; e->which = which; e->born = mcalls ? mcalls : 1; memcpy(e->s, t, len + 1); e->v = d;
    return r;
}
extern uint64_t f_5584310(uint32_t, uint32_t, uint32_t), f_55843c0(uint32_t, uint32_t, uint32_t);
static uint64_t m_height(uint32_t esp, uint32_t ecx, uint32_t edx) { return measure(esp, ecx, edx, f_5584310, 1); }
static uint64_t m_width(uint32_t esp, uint32_t ecx, uint32_t edx) { return measure(esp, ecx, edx, f_55843c0, 0); }
static void fondo_init(void) { dispatch_override(0x3cfd650u, fo_3cfd650); dispatch_override(0x3cc1a00u, fo_3cc1a00); dispatch_override(0x3c7ede0u, fo_3c7ede0); dispatch_override(0x3c5a9a0u, fo_3c5a9a0); dispatch_override(0x3c44050u, fo_3c44050); dispatch_override(0x3c8f5a0u, fo_3c8f5a0); dispatch_override(0x3cc42b0u, fo_3cc42b0); dispatch_override(0x3bb58c0u, fo_3bb58c0); dispatch_override(0x3c2f640u, fo_3c2f640); dispatch_override(0x3c36c60u, fo_3c36c60); dispatch_override(0x3cef910u, fo_3cef910); dispatch_override(0x3d26940u, fo_3d26940); dispatch_override(0x3d2a0d0u, fo_3d2a0d0); dispatch_override(0x3d3ba00u, fo_3d3ba00); dispatch_override(0x3d49c20u, fo_3d49c20); dispatch_override(0x3d614c0u, fo_3d614c0); dispatch_override(0x3d866d0u, fo_3d866d0); dispatch_override(0x3dce440u, fo_3dce440); dispatch_override(0x3e6ca20u, fo_3e6ca20); dispatch_override(0x3e82e10u, fo_3e82e10); dispatch_override(0x3eccaa0u, fo_3eccaa0); dispatch_override(0x3eeabb0u, fo_3eeabb0); dispatch_override(0x3f12100u, fo_3f12100); dispatch_override(0x3f1e440u, fo_3f1e440); dispatch_override(0x3f5e770u, fo_3f5e770); dispatch_override(0x3fb0fa0u, fo_3fb0fa0); dispatch_override(0x3fc0d00u, fo_3fc0d00); dispatch_override(0x3fdc060u, fo_3fdc060); dispatch_override(0x452f810u, fo_452f810); dispatch_override(0x46ecf10u, fo_46ecf10); }
void rt_text_init(void) {
    dispatch_override(0x5584310u, m_height); dispatch_override(0x55843c0u, m_width);
    dispatch_override(0x5581cd0u, t_draw); dispatch_override(0x5582200u, t_transformed); dispatch_override(0x5581e50u, t_ext); dispatch_override(0x41200f0u, hud_gui); fondo_init();
#ifndef __vita__
    { const char *e = getenv("H2_HUD"); rt_hud_half = e && *e == '1'; e = getenv("H2_FONDO"); rt_fondo = e && *e == '1'; e = getenv("H2_IA"); { extern int rt_ai_half; rt_ai_half = e && *e == '1'; } }
#endif
}
