/* Fuente del juego (menu MODS, _VitaComun 14). Las 6 fuentes de data.win (FONT) son letras blancas sin suavizar en una pagina
   de textura (la 35). Con otra fuente elegida, al cargar esa pagina (gfx.c, page_load) se borra el hueco de cada letra y se
   dibuja dentro la misma letra con la fuente nueva: ancho, avance y alto de linea siguen siendo los del juego, asi que nada se
   mueve. Tamano: el alto de las mayusculas igual al de la "H" original, y que la "n" no sea mas ancha que la original. Las letras
   que la fuente nueva no tiene se quedan como estaban. Las paginas estan en 8 bits: se escribe el indice del blanco o del
   transparente de su paleta.
   Lista: Original, las 15 del VPK (app0:fuentes) y las .ttf de ux0:data/rivals/fuentes (por nombre, hasta 2 MB).
   No depende de la Vita: con -DPRUEBA_FM se compila en el PC (data.win, pagina .rvt, fuente -> .ppm). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <dirent.h>
#include <strings.h>
#include "fontmod.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "third_party/stb_truetype.h"
#pragma GCC diagnostic pop

typedef struct { uint16_t c, x, y, w, h; int16_t shift; } fglyph;
typedef struct { int page, met, capt, capb, nshift; int dx, dy; int n; fglyph *g; } ffont;
static ffont fonts[16]; static int nfonts;
static char names[FM_MAX][40], paths[FM_MAX][96]; static int nnames;
static uint8_t *ttf, *ttf_old; static stbtt_fontinfo fi; static int cur;
volatile int vr_font_ver;

static const char *const OWN[][2] = {{"audiowide", "Audiowide"}, {"bitcountdouble", "Bitcount Double"}, {"handjet", "Handjet"}, {"jersey10", "Jersey 10"},
    {"jersey15", "Jersey 15"}, {"micro5", "Micro 5"}, {"orbitron", "Orbitron"}, {"pixelifysans", "Pixelify Sans"}, {"pressstart2p", "Press Start 2P"},
    {"quantico", "Quantico"}, {"sharetechmono", "Share Tech Mono"}, {"silkscreen", "Silkscreen"}, {"tiny5", "Tiny5"}, {"vt323", "VT323"}, {"workbench", "Workbench"}};

static int rd(FILE *f, long off, void *p, size_t n) { return fseek(f, off, SEEK_SET) == 0 && fread(p, 1, n, f) == n; }
static int cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int fm_init(const char *datawin, const char *own_dir, const char *user_dir) {
    nnames = 1; strcpy(names[0], "Original");
    for (unsigned i = 0; i < sizeof OWN / sizeof OWN[0] && nnames < FM_MAX; i++) {
        snprintf(paths[nnames], sizeof paths[0], "%s/%s.ttf", own_dir, OWN[i][0]);
        FILE *t = fopen(paths[nnames], "rb"); if (!t) continue; fclose(t);
        snprintf(names[nnames], sizeof names[0], "%s", OWN[i][1]); nnames++;
    }
    DIR *d = user_dir ? opendir(user_dir) : NULL;
    if (d) {
        static char l[32][40]; int n = 0; struct dirent *e;
        while ((e = readdir(d)) && n < 32) { size_t k = strlen(e->d_name); if (k > 4 && k < 40 && !strcasecmp(e->d_name + k - 4, ".ttf")) strcpy(l[n++], e->d_name); }
        closedir(d); qsort(l, (size_t)n, sizeof l[0], cmp);
        for (int i = 0; i < n && nnames < FM_MAX; i++) {
            snprintf(paths[nnames], sizeof paths[0], "%s/%s", user_dir, l[i]);
            snprintf(names[nnames], sizeof names[0], "%.*s", (int)strlen(l[i]) - 4, l[i]); nnames++;
        }
    }
    FILE *f = fopen(datawin, "rb"); if (!f) return 0;
    uint32_t h[2], o = 8, end; if (!rd(f, 0, h, 8)) { fclose(f); return 0; } end = 8 + h[1];
    while (o + 8 <= end && rd(f, o, h, 8)) {
        if (!memcmp(h, "FONT", 4)) {
            uint32_t n; if (!rd(f, o + 8, &n, 4) || n > 16) break;
            for (uint32_t i = 0; i < n; i++) {
                uint32_t fo, r[12], tp[6]; uint16_t t[11];
                if (!rd(f, o + 12 + 4 * i, &fo, 4) || !rd(f, fo, r, sizeof r)) continue;
                uint32_t cnt = r[11]; if (cnt == 0 || cnt > 4096 || !rd(f, r[7], t, sizeof t)) continue;  /* +28 TPAG, +44 cuantas letras */
                ffont *F = &fonts[nfonts]; F->page = t[10]; F->dx = (int)t[0] - (int)t[4]; F->dy = (int)t[1] - (int)t[5];
                uint32_t *pp = malloc(4 * cnt); F->g = malloc(sizeof(fglyph) * cnt); if (!pp || !F->g) { free(pp); break; }
                if (rd(f, fo + 48, pp, 4 * cnt)) {
                    for (uint32_t j = 0; j < cnt; j++) { uint16_t g[7]; if (rd(f, pp[j], g, sizeof g)) { fglyph *G = &F->g[F->n++]; G->c = g[0]; G->x = g[1]; G->y = g[2]; G->w = g[3]; G->h = g[4]; G->shift = (int16_t)g[5]; } }
                    (void)tp; nfonts++;
                }
                free(pp);
            }
            break;
        }
        o += 8 + h[1];
    }
    fclose(f); return nfonts;
}
int fm_count(void) { return nnames; }
const char *fm_name(int i) { return i >= 0 && i < nnames ? names[i] : "?"; }
int fm_page_used(int page) { for (int i = 0; i < nfonts; i++) if (fonts[i].page == page) return 1; return 0; }
int fm_select(int i) {
    if (i < 0 || i >= nnames) i = 0;
    if (i == cur) return 1;
    uint8_t *b = NULL; stbtt_fontinfo n;
    if (i > 0) {
        FILE *f = fopen(paths[i], "rb"); if (!f) return 0;
        fseek(f, 0, SEEK_END); long z = ftell(f); fseek(f, 0, SEEK_SET);
        int ok = z > 0 && z < (2 << 20) && (b = malloc((size_t)z)) && fread(b, 1, (size_t)z, f) == (size_t)z && stbtt_InitFont(&n, b, stbtt_GetFontOffsetForIndex(b, 0));
        fclose(f); if (!ok) { free(b); return 0; }
    }
    free(ttf_old); ttf_old = ttf; ttf = b; if (b) fi = n;  /* la anterior se suelta en el cambio siguiente: el hilo de dibujo pudo estar leyendola */
    cur = i; __sync_synchronize(); vr_font_ver++;
    return 1;
}
int fm_current(void) { return cur; }

static int box_on(const uint8_t *idx, uint32_t pw, int x, int y, int w, int h, uint8_t white, int *t, int *b) {
    *t = h; *b = -1;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) if (idx[(uint32_t)(y + j) * pw + (uint32_t)(x + i)] == white) { if (j < *t) *t = j; if (j > *b) *b = j; }
    return *b >= 0;
}
void fm_patch(int page, uint8_t *idx, uint32_t pw, uint32_t ph, const uint32_t *pal) {
    if (cur <= 0 || !ttf) return;
    int zero = -1, white = -1;
    for (int i = 0; i < 256; i++) { if (pal[i] == 0 && zero < 0) zero = i; if (pal[i] == 0xFFFFFFFFu && white < 0) white = i; }
    if (zero < 0 || white < 0) return;
    static uint8_t bm[128 * 128];
    for (int k = 0; k < nfonts; k++) {
        ffont *F = &fonts[k]; if (F->page != page) continue;
        if (!F->met) {  /* medidas de la original: de la pagina sin tocar (se acaba de leer) */
            F->met = 1; F->capt = -1;
            for (int j = 0; j < F->n; j++) {
                fglyph *G = &F->g[j]; int x = F->dx + G->x, y = F->dy + G->y, t, b;
                if (x < 0 || y < 0 || x + G->w > (int)pw || y + G->h > (int)ph) { G->w = 0; continue; }
                if (G->c == 'H' && box_on(idx, pw, x, y, G->w, G->h, (uint8_t)white, &t, &b)) { F->capt = t; F->capb = b; }
                if (G->c == 'n') F->nshift = G->shift;
            }
        }
        if (F->capt < 0) continue;
        int x0, y0, x1, y1, adv, lsb; float s = (float)(F->capb - F->capt + 1) / (float)(stbtt_GetCodepointBox(&fi, 'H', &x0, &y0, &x1, &y1) ? y1 : 1);
        stbtt_GetCodepointHMetrics(&fi, 'n', &adv, &lsb); if (F->nshift > 0 && adv > 0 && adv * s > F->nshift) s = (float)F->nshift / (float)adv;
        int base = F->capb + 1;
        for (int j = 0; j < F->n; j++) {
            fglyph *G = &F->g[j]; if (!G->w || !G->h) continue;
            int gi = stbtt_FindGlyphIndex(&fi, G->c); if (!gi && G->c != ' ') continue;
            int x = F->dx + G->x, y = F->dy + G->y;
            for (int r = 0; r < G->h; r++) memset(idx + (uint32_t)(y + r) * pw + (uint32_t)x, zero, G->w);
            if (!gi) continue;
            stbtt_GetGlyphBitmapBox(&fi, gi, s, s, &x0, &y0, &x1, &y1);
            int bw = x1 - x0, bh = y1 - y0; if (bw <= 0 || bh <= 0 || bw > 128 || bh > 128) continue;
            stbtt_MakeGlyphBitmap(&fi, bm, bw, bh, 128, s, s, gi);
            int ox = (G->w - bw) / 2; if (ox < 0) ox = 0;
            for (int r = 0; r < bh; r++) for (int c = 0; c < bw; c++) {
                int X = ox + c, Y = base + y0 + r; if (X < 0 || Y < 0 || X >= G->w || Y >= G->h || bm[r * 128 + c] < 128) continue;
                idx[(uint32_t)(y + Y) * pw + (uint32_t)(x + X)] = (uint8_t)white;
            }
        }
    }
}

#ifdef PRUEBA_FM
/* fontmod data.win pagina.rvt n_pagina indice_fuente salida.ppm */
int main(int argc, char **argv) {
    if (argc < 6) return 1;
    printf("%d fuentes del juego, %d en la lista\n", fm_init(argv[1], "tools/vita_run/fuentes", NULL), fm_count());
    for (int i = 0; i < nfonts; i++) printf("  fuente %d: pagina %d, %d letras\n", i, fonts[i].page, fonts[i].n);
    if (!fm_select(atoi(argv[4]))) return 2;
    printf("elegida: %s\n", fm_name(fm_current()));
    FILE *f = fopen(argv[2], "rb"); uint32_t h[3], pal[256]; if (!f || fread(h, 4, 3, f) != 3 || fread(pal, 4, 256, f) != 256) return 3;
    uint8_t *idx = malloc(h[1] * h[2]); if (fread(idx, 1, h[1] * h[2], f) != h[1] * h[2]) return 4; fclose(f);
    fm_patch(atoi(argv[3]), idx, h[1], h[2], pal);
    FILE *o = fopen(argv[5], "wb"); uint32_t W = 1100, H = 800; fprintf(o, "P6 %u %u 255\n", W, H);
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) { uint32_t c = pal[idx[y * h[1] + x]]; uint8_t p[3] = {(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16)}; if (!(c >> 24)) p[0] = p[1] = p[2] = 40; fwrite(p, 1, 3, o); }
    fclose(o); return 0;
}
#endif
