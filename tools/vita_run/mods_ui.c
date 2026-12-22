/* Aspecto del menu MODS, igual que el de Valdis Story: juego en pausa y oscurecido detras, panel de 640x400 en el centro con
   raya amarilla, titulo "MODS", una linea por opcion ("Espanol / English: < valor >"), la elegida resaltada y la ayuda abajo.
   Se pinta en memoria (RGBA) solo cuando cambia algo; gfx.c lo sube y lo dibuja. Letra: Jersey 15 (OFL), en el VPK.
   No depende de la Vita: con -DPRUEBA_UI se compila en el PC y deja el panel en un .ppm. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "mods_ui.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "third_party/stb_truetype.h"
#pragma GCC diagnostic pop

static uint8_t *ttf; static stbtt_fontinfo fi; static int font_ok;
int mui_font(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 0 && n < (2 << 20) && (ttf = malloc((size_t)n)) && fread(ttf, 1, (size_t)n, f) == (size_t)n) font_ok = stbtt_InitFont(&fi, ttf, stbtt_GetFontOffsetForIndex(ttf, 0));
    fclose(f); return font_ok;
}
#define C(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)
static void rect(uint32_t *px, int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) px[y * MUI_W + x] = c; }
static uint32_t utf8(const char **s) {
    const uint8_t *p = (const uint8_t *)*s; uint32_t c = *p++;
    if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (uint32_t)(p[0] & 63) << 6 | (p[1] & 63); p += 2; } else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p++; }
    *s = (const char *)p; return c;
}
/* texto con el borde superior de las mayusculas en y; devuelve la x final. Se mezcla sobre lo que haya */
static float text(uint32_t *px, float x, int y, const char *s, float h, uint32_t col) {
    if (!font_ok) return x;
    static uint8_t gb[64 * 64]; int asc, desc, gap; stbtt_GetFontVMetrics(&fi, &asc, &desc, &gap); float k = stbtt_ScaleForPixelHeight(&fi, h);
    int base = y + (int)(asc * k + 0.5f);
    while (*s) {
        int g = stbtt_FindGlyphIndex(&fi, (int)utf8(&s)), adv, lsb, x0, y0, x1, y1; stbtt_GetGlyphHMetrics(&fi, g, &adv, &lsb);
        int ix = (int)floorf(x); float fx = x - (float)ix; stbtt_GetGlyphBitmapBoxSubpixel(&fi, g, k, k, fx, 0, &x0, &y0, &x1, &y1);
        int w = x1 - x0, hh = y1 - y0;
        if (w > 0 && hh > 0 && w <= 64 && hh <= 64) {
            stbtt_MakeGlyphBitmapSubpixel(&fi, gb, w, hh, 64, k, k, fx, 0, g);
            for (int j = 0; j < hh; j++) for (int i = 0; i < w; i++) {
                int X = ix + x0 + i, Y = base + y0 + j; uint32_t a = gb[j * 64 + i]; if (!a || X < 0 || Y < 0 || X >= MUI_W || Y >= MUI_H) continue;
                uint32_t d = px[Y * MUI_W + X], o = 0;
                for (int b = 0; b < 24; b += 8) o |= (((d >> b & 255) * (255 - a) + (col >> b & 255) * a) / 255) << b;
                uint32_t da = d >> 24; px[Y * MUI_W + X] = o | (da + (255 - da) * a / 255) << 24;
            }
        }
        x += adv * k;
    }
    return x;
}
void mui_draw(uint32_t *px, const char *title, const char (*row)[MUI_ROW], int n, int sel, const char *help) {
    rect(px, 0, 0, MUI_W, MUI_H, C(16, 16, 32, 235)); rect(px, 0, 0, MUI_W, 3, C(255, 204, 0, 255));
    text(px, 20, 12, title, 34, C(255, 204, 0, 255));
    for (int k = 0; k < n; k++) {
        int y = 54 + k * 31; if (k == sel) rect(px, 10, y - 4, MUI_W - 10, y + 28, C(32, 64, 96, 242));
        text(px, 24, y, row[k], 24, k == sel ? C(255, 224, 0, 255) : C(255, 255, 255, 255));
    }
    for (int y = MUI_H - 52; *help; y += 22) {  /* una o dos lineas */
        char l[128]; int k = 0; while (*help && *help != '\n') { if (k < 127) l[k++] = *help; help++; } l[k] = 0; if (*help) help++;
        text(px, 20, y, l, 20, C(176, 176, 176, 255));
    }
}
#ifdef PRUEBA_UI
int main(void) {
    static uint32_t px[MUI_W * MUI_H]; char r[8][MUI_ROW] = {"Imágenes / Frame rate: < Automático 60-30 / Automatic 60-30 >", "Efectos / Effects: < Automático / Automatic >", "Marcador / HUD: < A medio ritmo / Half rate >",
        "Fondo / Background: < Sin fondo lejano / No far layers >", "IA / CPU players: < A medio ritmo / Half rate >", "Rendimiento / Performance: < SÍ / ON >", "Cerrar / Close", ""};
    if (!mui_font("tools/vita_run/fuentes/jersey15.ttf")) return 1;
    mui_draw(px, "MODS", (const char (*)[MUI_ROW])r, 7, 0, "Cruceta: elegir y cambiar - Círculo o L+R+SELECT: cerrar\nD-pad: choose and change - Circle or L+R+SELECT: close");
    printf("P6 %d %d 255\n", MUI_W, MUI_H); for (int i = 0; i < MUI_W * MUI_H; i++) fwrite(&px[i], 1, 3, stdout);
    return 0;
}
#endif
