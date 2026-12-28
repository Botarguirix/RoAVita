/* Ver datos.h. Hace en C lo de texconv.py + texpack.py, sndpack.py, shdrconv.py, datacut.py y vitabot.py.
   Cada archivo se escribe con otro nombre y se renombra al final: si esta, esta entero. Las texturas, ademas, siguen por la pagina
   en que se quedaron. El data.win de Steam se conserva como data_steam.win. */
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>
#include "convierte.h"
#include "datos.h"
#ifdef __vita__
#include <unistd.h>
#include <psp2/io/stat.h>
#define SINC(f) (fflush(f), fsync(fileno(f)))
#define DIRE(p) sceIoMkdir(p, 0777)
#else
#include <direct.h>
#define SINC(f) fflush(f)
#define DIRE(p) _mkdir(p)
#endif
static datos_c *C_; static jmp_buf J; static uint8_t *D; static uint32_t DN;  /* data.win original */
static FILE *ab[4];  /* lo abierto, para cerrarlo si se para */
static void *mem[16];
#define MAL(...) do { snprintf(C_->error, sizeof C_->error, __VA_ARGS__); longjmp(J, 1); } while (0)
static void *pide(size_t n) { for (int i = 0; i < 16; i++) if (!mem[i]) { mem[i] = malloc(n); if (!mem[i]) MAL("no hay memoria para %u KiB", (unsigned)(n >> 10)); return mem[i]; } MAL("demasiados bloques"); }
static void suelta(void *p) { for (int i = 0; i < 16; i++) if (p && mem[i] == p) { free(p); mem[i] = 0; } }
static void *crece(void *p, size_t n) { for (int i = 0; i < 16; i++) if (mem[i] == p) { void *q = realloc(p, n); if (!q) MAL("no hay memoria para %u KiB", (unsigned)(n >> 10)); return mem[i] = q; } MAL("bloque raro"); }
static FILE *abre(int k, const char *p, const char *m) { ab[k] = fopen(p, m); if (!ab[k]) MAL("no se puede abrir %s", p); return ab[k]; }
static void cierra(int k) { FILE *f = ab[k]; ab[k] = 0; if (fclose(f)) MAL("no se puede escribir en la tarjeta (sin espacio?)"); }
static void pon(FILE *f, const void *p, uint32_t n) { if (n && fwrite(p, 1, n, f) != n) MAL("no se puede escribir en la tarjeta (sin espacio?)"); }
static void lee(FILE *f, void *p, uint32_t n) { if (n && fread(p, 1, n, f) != n) MAL("no se puede leer de la tarjeta"); }
static void avisa(int f, uint32_t a, uint32_t b) { if (C_->avance && C_->avance(f, a, b)) longjmp(J, 2); }
static int hay(const char *p) { struct stat s; return !stat(p, &s) && s.st_size > 0; }
static void cambia(const char *de, const char *a) { remove(a); if (rename(de, a)) MAL("no se puede guardar %s", a); }
static char *ruta(int k, const char *d, const char *n) { static char r[6][300]; snprintf(r[k], sizeof r[k], "%s%s", d, n); return r[k]; }
static uint32_t U(uint32_t o) { uint32_t v; if (o > DN - 4) MAL("data.win: posicion fuera del archivo"); memcpy(&v, D + o, 4); return v; }
static uint32_t trozo(const char *n) { for (uint32_t p = 8; p + 8 <= DN; p += 8 + U(p + 4)) if (!memcmp(D + p, n, 4)) return p; MAL("data.win: falta %s", n); }
static uint32_t crc(const void *p, uint32_t n) { return (uint32_t)crc32(0, p, n); }

/* ---- PNG de 8 bits sin entrelazar -> RGBA ---- */
static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t *png(uint32_t q, uint32_t *w, uint32_t *h) {
    if (q + 33 > DN || memcmp(D + q, "\x89PNG\r\n\x1a\n", 8)) MAL("data.win: una pagina no es PNG");
    *w = be(D + q + 16); *h = be(D + q + 20); int bits = D[q + 24], t = D[q + 25], bp = t == 6 ? 4 : t == 2 ? 3 : t == 3 || t == 0 ? 1 : 0;
    if (!bp || bits != 8 || D[q + 28] || *w > 4096 || *h > 4096 || !*w || !*h) MAL("data.win: tipo de PNG no previsto");
    uint32_t n = *w * *h, row = *w * bp, pal[256]; for (int i = 0; i < 256; i++) pal[i] = 0xFF000000u | (t ? 0 : i * 0x10101u);
    uint32_t *px = pide(4 * n); uint8_t *a = pide(2 * (row + 1)), *ant = a, *l = a + row + 1; memset(a, 0, 2 * (row + 1));
    static z_stream z; memset(&z, 0, sizeof z); if (inflateInit(&z) != Z_OK) MAL("no hay memoria"); uint32_t y = 0, fin = 0; z.next_out = l; z.avail_out = row + 1;
    for (uint32_t p = q + 8; p + 12 <= DN && !fin;) { uint32_t k = be(D + p); const uint8_t *c = D + p + 4, *b = c + 4; if (k > DN - p - 12) break;
        if (!memcmp(c, "PLTE", 4)) for (uint32_t i = 0; i < k / 3 && i < 256; i++) pal[i] = (pal[i] & 0xFF000000u) | b[3 * i] | b[3 * i + 1] << 8 | b[3 * i + 2] << 16;
        if (!memcmp(c, "tRNS", 4)) { if (t != 3) { inflateEnd(&z); MAL("data.win: tipo de PNG no previsto"); } for (uint32_t i = 0; i < k && i < 256; i++) pal[i] = (pal[i] & 0xFFFFFFu) | (uint32_t)b[i] << 24; }
        if (!memcmp(c, "IEND", 4)) fin = 1;
        if (!memcmp(c, "IDAT", 4)) { z.next_in = (Bytef *)b; z.avail_in = k;
            while (y < *h) { int r = inflate(&z, Z_NO_FLUSH); if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) break; if (z.avail_out) break;
                uint8_t *v = l + 1; const uint8_t *u = ant + 1; uint32_t i;
                switch (l[0]) {
                case 1: for (i = bp; i < row; i++) v[i] += v[i - bp]; break;
                case 2: for (i = 0; i < row; i++) v[i] += u[i]; break;
                case 3: for (i = 0; i < row; i++) v[i] += (uint8_t)(((i >= (uint32_t)bp ? v[i - bp] : 0) + u[i]) >> 1); break;
                case 4: for (i = 0; i < row; i++) { int A = i >= (uint32_t)bp ? v[i - bp] : 0, B = u[i], E = i >= (uint32_t)bp ? u[i - bp] : 0, pa = abs(B - E), pb = abs(A - E), pc = abs(A + B - 2 * E); v[i] += (uint8_t)(pa <= pb && pa <= pc ? A : pb <= pc ? B : E); } break; }
                uint32_t *o = px + (size_t)y * *w;
                if (bp == 4) memcpy(o, v, row); else if (bp == 3) for (i = 0; i < *w; i++) o[i] = 0xFF000000u | v[3 * i] | v[3 * i + 1] << 8 | v[3 * i + 2] << 16; else for (i = 0; i < *w; i++) o[i] = pal[v[i]];
                uint8_t *s = (uint8_t *)ant; ant = l; l = s; y++; z.next_out = l; z.avail_out = row + 1; } }
        p += 12 + k; }
    inflateEnd(&z); if (y != *h) MAL("data.win: una pagina esta mal"); suelta(a); return px;
}
static uint32_t huella(const uint32_t *px, uint32_t w, uint32_t h) { uint32_t x = (2166136261u ^ w) * 16777619u; x = (x ^ h) * 16777619u; for (uint32_t i = 0; i < w * h; i += 61) x = (x ^ px[i]) * 16777619u; return x; }

/* ---- 256 colores (to_p8 de texconv.py) ---- */
typedef struct { uint32_t c, n; } color;
static int por_color(const void *a, const void *b) { uint32_t x = ((const color *)a)->c, y = ((const color *)b)->c; return x < y ? -1 : x > y; }
static const color *K_; static int por_uso(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; if (K_[x].n != K_[y].n) return K_[x].n > K_[y].n ? -1 : 1; return x < y ? -1 : x > y; }
#define HH(c) ((c) * 2654435761u >> sh)
static int32_t dist(uint32_t a, uint32_t b) { int32_t s = 0; for (int i = 0; i < 32; i += 8) { int32_t d = (int32_t)(a >> i & 255) - (int32_t)(b >> i & 255); s += d * d; } return s; }
static void paleta(uint32_t *px, uint32_t n, uint32_t *pal, uint8_t *idx) {
    uint32_t sh = 18, cap = 1u << 14, nc = 0; color *t = pide(cap * 8); memset(t, 0, cap * 8); uint32_t ult = 0, ui = ~0u;
    for (uint32_t i = 0; i < n; i++) { uint32_t c = px[i]; if (!(c >> 24)) c = px[i] = 0; if (ui != ~0u && c == ult) { t[ui].n++; continue; }
        uint32_t h = HH(c); while (t[h].n && t[h].c != c) h = (h + 1) & (cap - 1);
        if (!t[h].n) { t[h].c = c; if (++nc * 2 > cap) { t[h].n = 1; color *v = pide(cap * 16); memset(v, 0, cap * 16); sh--; for (uint32_t k = 0; k < cap; k++) if (t[k].n) { uint32_t g = HH(t[k].c); while (v[g].n) g = (g + 1) & (2 * cap - 1); v[g] = t[k]; } suelta(t); t = v; cap *= 2; h = HH(c); while (t[h].c != c || !t[h].n) h = (h + 1) & (cap - 1); t[h].n--; } }
        t[h].n++; ult = c; ui = h; }
    color *k = pide(nc * 8); uint32_t m = 0; for (uint32_t h = 0; h < cap; h++) if (t[h].n) k[m++] = t[h];
    qsort(k, nc, 8, por_color); memset(pal, 0, 1024); uint8_t *cer = pide(nc);
    if (nc <= 256) for (uint32_t i = 0; i < nc; i++) { pal[i] = k[i].c; cer[i] = (uint8_t)i; }
    else {
        uint32_t *o = pide(4 * nc); int32_t *d = pide(4 * nc); double *r = pide(8 * nc); for (uint32_t i = 0; i < nc; i++) { o[i] = i; d[i] = 0x7fffffff; r[i] = sqrt((double)k[i].n); } K_ = k; qsort(o, nc, 4, por_uso);
        /* d y cer: distancia al color elegido mas parecido y cual es (el primero, si empatan) */
        for (int e = 0; e < 256; e++) { uint32_t g = o[e < 224 ? e : 0]; if (e >= 224) { double b = -1; for (uint32_t i = 0; i < nc; i++) { double v = d[i] * r[i]; if (v > b) { b = v; g = i; } } }
            uint32_t c = pal[e] = k[g].c; for (uint32_t i = 0; i < nc; i++) { int32_t v = dist(k[i].c, c); if (v < d[i]) { d[i] = v; cer[i] = (uint8_t)e; } } }
        suelta(o); suelta(d); suelta(r); }
    for (uint32_t i = 0; i < nc; i++) { uint32_t h = HH(k[i].c); while (t[h].c != k[i].c || !t[h].n) h = (h + 1) & (cap - 1); t[h].n = 1 + cer[i]; }
    ui = ~0u; for (uint32_t i = 0; i < n; i++) { if (ui == ~0u || px[i] != ult) { ult = px[i]; ui = HH(ult); while (t[ui].c != ult || !t[ui].n) ui = (ui + 1) & (cap - 1); } idx[i] = (uint8_t)(t[ui].n - 1); }
    suelta(cer); suelta(k); suelta(t);
}

/* ---- LZ4: cadenas de posiciones con el mismo principio, mirando tambien la siguiente ---- */
static uint32_t igual(const uint8_t *a, const uint8_t *b, const uint8_t *fin) { const uint8_t *s = b; while (b + 4 <= fin) { uint32_t x, y; memcpy(&x, a, 4); memcpy(&y, b, 4); if (x != y) return (uint32_t)(b - s) + (__builtin_ctz(x ^ y) >> 3); a += 4; b += 4; } while (b < fin && *a == *b) a++, b++; return (uint32_t)(b - s); }
static uint32_t lz4(const uint8_t *s, uint32_t n, uint8_t *o) {
    int32_t *cab = pide(4 << 15); uint16_t *ant = pide(2 << 16); memset(cab, -1, 4 << 15); memset(ant, 0, 2 << 16); uint32_t p = 0, lit = 0, q = 0, met = 0; const uint8_t *fin = s + n - 5;
#define H4(i) ({ uint32_t v_; memcpy(&v_, s + (i), 4); v_ * 2654435761u >> 17; })
#define METE(hasta) while (met < (hasta)) { uint32_t h_ = H4(met); int32_t c_ = cab[h_]; ant[met & 65535] = c_ < 0 || met - (uint32_t)c_ > 65535 ? 0 : (uint16_t)(met - (uint32_t)c_); cab[h_] = (int32_t)met++; }
    uint32_t bl, bo;
#define BUSCA(i) do { uint32_t i_ = (i), c = i_, v = 96; bl = 3; bo = 0; METE(i_ + 1) while (v--) { uint32_t d = ant[c & 65535]; if (!d || i_ - (c - d) > 65535) break; c -= d; if (i_ + bl < n - 5 && s[c + bl] == s[i_ + bl]) { uint32_t l = igual(s + c, s + i_, fin); if (l > bl) { bl = l; bo = i_ - c; if (l > 256) break; } } } } while (0)
#define LARGO(x) do { uint32_t x_ = (x); while (x_ >= 255) { o[q++] = 255; x_ -= 255; } o[q++] = (uint8_t)x_; } while (0)
    while (n > 13 && p + 12 < n) {
        BUSCA(p); if (!bo) { p++; continue; }
        while (bl <= 256 && p + 13 < n) { uint32_t l = bl, d = bo; BUSCA(p + 1); if (bl > l + 1 && bo) p++; else { bl = l; bo = d; break; } }
        uint32_t L = p - lit, M = bl - 4; o[q++] = (uint8_t)((L < 15 ? L : 15) << 4 | (M < 15 ? M : 15)); if (L >= 15) LARGO(L - 15);
        memcpy(o + q, s + lit, L); q += L; o[q++] = (uint8_t)bo; o[q++] = (uint8_t)(bo >> 8); if (M >= 15) LARGO(M - 15);
        p += bl; lit = p; { uint32_t t = p < n - 4 ? p : n - 4; if (bl > 70000 && met + 66000 < t) met = t - 66000; METE(t) } }
    uint32_t L = n - lit; o[q++] = (uint8_t)((L < 15 ? L : 15) << 4); if (L >= 15) LARGO(L - 15); memcpy(o + q, s + lit, L); q += L; suelta(cab); suelta(ant); return q;
}

/* ---- texturas: tex/paginas.rvz y tex/paginas.bin ---- */
typedef struct { uint32_t f, w, h, off, n; } pag; typedef struct { pag p; uint32_t crc; } hecha;
static int por_huella(const void *a, const void *b) { uint32_t x = ((const pag *)a)->f, y = ((const pag *)b)->f; return x < y ? -1 : x > y; }
static void texturas(void) {
    char *fin = ruta(0, C_->sal, "tex/paginas.rvz"), *tmp = ruta(1, C_->sal, "tex/paginas.t"), *est = ruta(2, C_->sal, "tex/paginas.est"), *lis = ruta(3, C_->sal, "tex/paginas.bin");
    if (hay(fin) && hay(lis)) return; DIRE(ruta(4, C_->sal, "tex"));
    uint32_t t = trozo("TXTR"), n = U(t + 8), k = 0, off = 8 + 20 * n; static hecha e[256]; if (n > 128) MAL("data.win: demasiadas paginas");
    uint8_t *b = pide(6u << 20), *idx = pide(4u << 20); FILE *o = ab[0] = fopen(tmp, "r+b");
    if (o) { FILE *g = ab[1] = fopen(est, "rb"); if (g) { uint32_t m = (uint32_t)fread(e, sizeof *e, n, g); cierra(1);  /* lo apuntado, si esta entero */
            for (; k < m; k++) { uint32_t z = 1024 + e[k].p.n; if (e[k].p.off != off || z > 6u << 20 || fseek(o, (long)off, SEEK_SET) || fread(b, 1, z, o) != z || crc(b, z) != e[k].crc) break; off += (z + 63) & ~63u; } } }
    else { o = abre(0, tmp, "wb"); memset(b, 0, off); pon(o, b, off); }
    abre(1, est, "wb"); pon(ab[1], e, k * sizeof *e); SINC(ab[1]); cierra(1);
    for (; k < n; k++) { avisa(DT_TEX, k, n); uint32_t w, h, *px = png(U(U(t + 12 + 4 * k) + 8), &w, &h); if (w * h > 4u << 20 || (w & (w - 1)) || (h & (h - 1))) MAL("data.win: pagina de tamano raro");
        pag *p = &e[k].p; p->f = huella(px, w, h); p->w = w; p->h = h; p->off = off; for (uint32_t i = 0; i < k; i++) if (e[i].p.f == p->f) MAL("data.win: dos paginas iguales");
        paleta(px, w * h, (uint32_t *)b, idx); suelta(px); p->n = lz4(idx, w * h, b + 1024); uint32_t z = 1024 + p->n, y = (z + 63) & ~63u; memset(b + z, 0, y - z); e[k].crc = crc(b, z);
        if (p->n >= (5u << 20) - w * h - 1024) MAL("data.win: una pagina no se deja comprimir");
        if (fseek(o, (long)off, SEEK_SET)) MAL("no se puede escribir en la tarjeta"); pon(o, b, y); SINC(o); cierra(0); o = abre(0, tmp, "r+b");
        abre(1, est, "ab"); pon(ab[1], &e[k], sizeof *e); SINC(ab[1]); cierra(1); off += y; }  /* cerrar: un corte no pierde lo hecho */
    static pag c[128]; static uint32_t ids[128]; uint32_t hd[2] = {0x315A5652u, n}; for (k = 0; k < n; k++) { c[k] = e[k].p; ids[k] = c[k].f; } qsort(c, n, sizeof *c, por_huella);
    rewind(o); pon(o, hd, 8); pon(o, c, 20 * n); SINC(o); cierra(0); abre(0, lis, "wb"); pon(ab[0], ids, 4 * n); SINC(ab[0]); cierra(0); cambia(tmp, fin); remove(est); suelta(b); suelta(idx); avisa(DT_TEX, n, n);
}

/* ---- sonidos: sonido.pak (sndpack.py) ---- */
static const uint16_t PASO[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static uint32_t adpcm(const uint8_t *s, int bits, int ch, int cual, uint32_t n, uint8_t *o) {
    static const int8_t II[8] = {-1, -1, -1, -1, 2, 4, 6, 8}; int32_t v = 0, i = 0; uint32_t q = 0; int b = bits / 8; s += b * cual;
    for (uint32_t k = 0; k < n; k++, s += b * ch) { int32_t x = b == 1 ? (s[0] - 128) * 256 : (int16_t)(s[0] | s[1] << 8), d = x - v, g = 0, p = PASO[i], u = p >> 3; int neg = d < 0; if (neg) d = -d;
        if (d >= p) { g = 4; d -= p; u += p; } p >>= 1; if (d >= p) { g |= 2; d -= p; u += p; } p >>= 1; if (d >= p) { g |= 1; u += p; }
        v += neg ? -u : u; v = v > 32767 ? 32767 : v < -32768 ? -32768 : v; i += II[g]; i = i < 0 ? 0 : i > 88 ? 88 : i; if (neg) g |= 8; if (k & 1) o[q++] |= (uint8_t)g; else o[q] = (uint8_t)(g << 4); }
    return q + (n & 1);
}
static uint32_t L32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void sonidos(void) {
    char *fin = ruta(0, C_->sal, "sonido.pak"), *tmp = ruta(1, C_->sal, "sonido.t"); if (hay(fin)) return;
    static uint32_t *tab[5], cant[5]; uint32_t a = trozo("AUDO") + 8; cant[0] = U(a);
    for (int g = 1; g < 5; g++) { char nm[32]; snprintf(nm, sizeof nm, "audiogroup%d.dat", g); FILE *f = abre(1, ruta(2, C_->ent, nm), "rb"); uint32_t c[2], p = 8; tab[g] = 0; cant[g] = 0;
        while (!fseek(f, (long)p, SEEK_SET) && fread(c, 4, 2, f) == 2) { if (c[0] == 0x4F445541u) { lee(f, &cant[g], 4); if (cant[g] > 20000) MAL("%s esta mal", nm); tab[g] = pide(4 * cant[g] + 4); lee(f, tab[g], 4 * cant[g]); break; } p += 8 + c[1]; } cierra(1); if (!tab[g]) MAL("%s esta mal", nm); }
    uint32_t s = trozo("SOND") + 8, n = U(s), pos = 8 + 72 * n; uint8_t *cab = pide(pos), *b = pide(1 << 20), *o = pide(1 << 20); uint32_t bc = 1 << 20, oc = bc; memset(cab, 0, pos); memcpy(cab, "RVS2", 4); memcpy(cab + 4, &n, 4);
    FILE *f = abre(0, tmp, "wb"); pon(f, cab, pos); int abierto = 0;
    for (uint32_t k = 0; k < n; k++) { if (!(k & 7)) avisa(DT_SON, k, n); uint32_t q = U(s + 4 + 4 * k), nm = U(q), fi = U(q + 12), vol = U(q + 20); int32_t grp = (int32_t)U(q + 28), aid = (int32_t)U(q + 32); uint32_t z = 0;
        if (nm) strncpy((char *)cab + 8 + 32 * n + 40 * k, (char *)D + nm, 39);
#define CABE(p, c, m) do { if ((m) > c) { c = (m) + (m) / 4; p = crece(p, c); } } while (0)
        if (aid >= 0 && grp >= 0 && grp < 5 && (uint32_t)aid < cant[grp]) {
            if (!grp) { uint32_t v = U(a + 4 + 4 * aid); z = U(v); if (z > DN - v - 4) MAL("data.win: sonido fuera del archivo"); CABE(b, bc, z + 16); memcpy(b, D + v + 4, z); }
            else { if (abierto != grp) { if (abierto) cierra(1); char x[32]; snprintf(x, sizeof x, "audiogroup%d.dat", (int)grp); abre(1, ruta(2, C_->ent, x), "rb"); abierto = grp; }
                if (fseek(ab[1], (long)tab[grp][aid], SEEK_SET)) MAL("no se puede leer de la tarjeta"); lee(ab[1], &z, 4); if (z > 64u << 20) MAL("audiogroup%d.dat esta mal", (int)grp); CABE(b, bc, z + 16); lee(ab[1], b, z); }
        } else if (fi && D[fi]) { FILE *g = ab[2] = fopen(ruta(3, C_->ent, (char *)D + fi), "rb"); if (g) { fseek(g, 0, SEEK_END); z = (uint32_t)ftell(g); rewind(g); CABE(b, bc, z + 16); lee(g, b, z); cierra(2); } }
        uint32_t r[8] = {0, pos, 0, 44100, 0, 1, vol, (uint32_t)grp}; const uint8_t *sal = b;
        if (z > 60 && !memcmp(b, "OggS", 4)) { uint32_t i = 0, l = z - 14; while (i + 16 < z && memcmp(b + i, "\x01vorbis", 7)) i++; if (i + 16 >= z) MAL("un OGG esta mal"); while (l && memcmp(b + l, "OggS", 4)) l--; r[0] = 2; r[2] = z; r[3] = L32(b + i + 12); r[4] = L32(b + l + 6); r[5] = b[i + 11]; }
        else if (z > 44 && !memcmp(b, "RIFF", 4)) { uint32_t p = 12, ch = 0, bits = 0, sr = 0, l = 0;
            while (p + 8 <= z) { l = L32(b + p + 4); if (!memcmp(b + p, "fmt ", 4)) { ch = b[p + 10]; sr = L32(b + p + 12); bits = b[p + 22]; } if (!memcmp(b + p, "data", 4)) break; p += 8 + l + (l & 1); }
            if (p + 8 > z || ch < 1 || ch > 2 || (bits != 8 && bits != 16)) MAL("un WAV esta mal"); if (l > z - p - 8) l = z - p - 8;
            uint32_t m = l / (bits / 8 * ch) & ~1u, w = 0; CABE(o, oc, m * ch + 64); for (uint32_t c = 0; c < ch; c++) w += adpcm(b + p + 8, (int)bits, (int)ch, (int)c, m, o + w); r[0] = 1; r[2] = w; r[3] = sr; r[4] = m; r[5] = ch; sal = o; }
        memcpy(cab + 8 + 32 * k, r, 32); static const uint8_t cero[16]; pon(f, sal, r[2]); pon(f, cero, -r[2] & 15); pos += (r[2] + 15) & ~15u; }
    if (abierto) cierra(1); rewind(f); pon(f, cab, 8 + 72 * n); SINC(f); cierra(0); cambia(tmp, fin); for (int g = 1; g < 5; g++) suelta(tab[g]); suelta(cab); suelta(b); suelta(o); avisa(DT_SON, n, n);
}

/* ---- shaders: shdr/<huella>.txt (shdrconv.py) ---- */
#define PAL(c) (((c) | 32) >= 'a' && ((c) | 32) <= 'z' || (c) >= '0' && (c) <= '9' || (c) == '_')
#define ESP(c) ((c) == ' ' || (c) == '\n' || (c) == '\t' || (c) == '\r' || (c) == '\f' || (c) == '\v')
static void shaders(void) {
    DIRE(ruta(0, C_->sal, "shdr")); uint32_t p = trozo("SHDR"), end = p + 8 + U(p + 4), n = U(p + 8), q = p, nb = 0; static uint32_t bl[256]; if (n > 100) MAL("data.win: demasiados shaders");
    while (q + 28 < end) { if (memcmp(D + q, "DXBC", 4)) { q++; continue; } if (nb < 256) bl[nb++] = q; q += U(q + 24); }
    if (nb != 2 * n) MAL("data.win: %u bloques DXBC para %u shaders", (unsigned)nb, (unsigned)n);
    for (uint32_t i = 0; i < n; i++) { uint32_t e = U(p + 12 + 4 * i), b = bl[2 * i + 1], z = U(b + 24), x = 2166136261u; for (uint32_t k = 0; k < z; k++) x = (x ^ D[b + k]) * 16777619u;
        const char *nm = (char *)D + U(e), *src = (char *)D + U(e + 12); if ((src = strstr(src, "_YY_GLSLES_ 1")) == 0) MAL("data.win: shader sin GLSL"); src += 13;
        char h[40]; snprintf(h, sizeof h, "shdr/%08x.txt", (unsigned)x); FILE *f = abre(0, ruta(1, C_->sal, h), "wb"); fprintf(f, "n %s\n", nm);
        for (int vez = 0; vez < 2; vez++) for (uint32_t j = 0; j < U(b + 28); j++) { uint32_t c = b + U(b + 32 + 4 * j); if (memcmp(D + c, "RDEF", 4)) continue; c += 8;
            uint32_t ncb = U(c), cbo = U(c + 4), nrb = U(c + 8), rbo = U(c + 12), st = (U(c + 16) & 0xffff) >= 0x500 ? 40 : 24;
            if (vez) for (uint32_t k = 0; k < nrb; k++) { uint32_t r = c + rbo + 32 * k; if (U(r + 4) != 2) continue; const char *s = (char *)D + c + U(r), *t; fputs("s ", f); while ((t = strstr(s, "texture__"))) { fwrite(s, 1, t - s, f); s = t + 9; } fprintf(f, "%s %u\n", s, (unsigned)U(r + 20)); }
            else for (uint32_t k = 0; k < ncb; k++) { uint32_t nv = U(c + cbo + 24 * k + 4), vo = U(c + cbo + 24 * k + 8); for (uint32_t v = 0; v < nv; v++) { uint32_t r = c + vo + st * v, t = c + U(r + 16), el = U(t + 8) & 0xffff; if (U(r + 12) & 2) fprintf(f, "u %s %u %s %u %u\n", (char *)D + c + U(r) + 1, (unsigned)U(r + 4), U(t) >> 16 == 3 ? "f" : "i", (unsigned)(U(t + 4) >> 16), (unsigned)(el ? el : 1)); } } }
        if (strstr(nm, "Genesis") || strstr(nm, "_bg_")) fputs("x\n", f);
        uint32_t l = (uint32_t)strlen(src), m = 0; char *t = pide(l + 1);
        for (const char *s = src; *s;) { const char *g; if (s[0] == '/' && s[1] == '*' && (g = strstr(s + 2, "*/"))) { s = g + 2; continue; } if (s[0] == '/' && s[1] == '/') { while (*s && *s != '\n') s++; continue; } t[m++] = *s++; } t[m] = 0;
        l = m; m = 0; for (uint32_t s = 0; s < l;) { if (!memcmp(t + s, "precision ", 10)) { uint32_t g = s + 10; while (PAL(t[g])) g++; if (g > s + 10 && !strncmp(t + g, " float;", 7)) { s = g + 7; continue; } } t[m++] = t[s++]; } t[m] = 0;
        l = m; m = 0; for (uint32_t s = 0; s < l; s++) if (t[s] != '\r') t[m++] = t[s] == '\t' ? ' ' : t[s]; t[m] = 0;
        l = m; m = 0; for (uint32_t s = 0; s < l; s++) { if (t[s] == '\n') { uint32_t g = s, u = s; while (ESP(t[g])) { if (t[g] == '\n') u = g; g++; } s = u; } t[m++] = t[s]; } t[m] = 0;
        int dos = 0; for (char *s = t; (s = strstr(s, "varying")); ) { s += 7; char *a = s; while (ESP(*a)) a++; if (a == s) continue; char *ty = a; while (PAL(*a)) a++; char *te = a; while (ESP(*a)) a++; if (a == te) continue; char *v = a; while (PAL(*a)) a++; if (a - v == 11 && !memcmp(v, "v_vPosition", 11)) dos = te - ty == 4 && !memcmp(ty, "vec2", 4); }
        char *s = t; while (ESP(*s)) s++; while (m > (uint32_t)(s - t) && ESP(t[m - 1])) t[--m] = 0;
        fprintf(f, "p %d\n---\nprecision highp float;\nuniform sampler2D gm_BaseTexture;\n%s\n", dos ? 2 : 3, s); suelta(t); SINC(f); if (ferror(f)) MAL("no se puede escribir en la tarjeta (sin espacio?)"); cierra(0); }
}

/* ---- textos: LOC_*.txt con los botones de la Vita (vitabot.py). Repetirlo no cambia nada ---- */
static void textos(void) {
    static const char *const L[4][2] = {{"ES", "TRI\xC3\x81NGULO"}, {"EN", "TRIANGLE"}, {"JP", "TRIANGLE"}, {"RU", "TRIANGLE"}};
    for (int i = 0; i < 4; i++) { char nm[24], nt[24]; snprintf(nm, sizeof nm, "LOC_%s.txt", L[i][0]); snprintf(nt, sizeof nt, "LOC_%s.t", L[i][0]); FILE *f = abre(1, ruta(0, C_->ent, nm), "rb"); fseek(f, 0, SEEK_END); uint32_t n = (uint32_t)ftell(f); rewind(f); char *t = pide(n + 1); lee(f, t, n); t[n] = 0; cierra(1);
        f = abre(0, ruta(1, C_->sal, nt), "wb");
        for (char *s = t, *fin = t + n; s < fin;) { char *e = memchr(s, '\n', fin - s); e = e ? e + 1 : fin; char *a = s; int id = 0; while (*a >= '0' && *a <= '9') id = id * 10 + *a++ - '0'; char *c = 0;
            if (*s != '0' && (id == 2763 || id == 2757 || id == 2758 || id == 757)) { while (*a == ' ' || *a == '\t') a++; if (*a == '=') { a++; while (*a == ' ' || *a == '\t') a++; if (*a == '"') { c = ++a; while (c < e && *c != '"' && *c != '\r' && *c != '\n') c++; if (c >= e || *c != '"') c = 0; } } }
            if (!c) pon(f, s, (uint32_t)(e - s)); else { const char *de = id == 2757 ? "LB" : id == 2758 ? "RB" : "`1", *por = id == 2757 ? "L" : id == 2758 ? "R" : L[i][1]; pon(f, s, (uint32_t)(a - s)); if (id == 2763) pon(f, "SELECT", 6); else while (a < c) { if (c - a >= 2 && !memcmp(a, de, 2)) { pon(f, por, (uint32_t)strlen(por)); a += 2; } else pon(f, a++, 1); } pon(f, c, (uint32_t)(e - c)); }
            s = e; }
        SINC(f); cierra(0); suelta(t); cambia(ruta(1, C_->sal, nt), ruta(2, C_->sal, nm)); }
}

/* ---- data.win recortado (datacut.py) con los dibujos de los botones de la Vita (vitabot.py). Cambia D: va el ultimo ---- */
static void P(uint32_t o, uint32_t v) { memcpy(D + o, &v, 4); }
static void W(uint8_t *b, uint32_t v) { b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v; }
static uint32_t bloque(uint8_t *o, const char *k, const uint8_t *b, uint32_t n) { W(o, n); memcpy(o + 4, k, 4); if (n) memmove(o + 8, b, n); W(o + 8 + n, crc(o + 4, n + 4)); return n + 12; }
static void corta(void) {
    static const struct { const char *n; int8_t c[20]; } S[5] = {{"custom_controls_icons", {0, 46, 1, 47, 2, 45, 3, 48, 4, 109, 5, 110, 10, 109, 11, 110, 12, 57, -1}}, {"cc_LB_spr", {3, 4, -1}}, {"cc_RB_spr", {3, 4, -1}}, {"page_but_text_spr", {1, 3, 2, 4, -1}}, {"back_b_icon", {1, 0, -1}}};
    uint32_t p = trozo("SPRT"), vistos = 0;
    for (uint32_t i = 0; i < U(p + 8); i++) { uint32_t q = U(p + 12 + 4 * i); if (!q) continue; const char *nm = (char *)D + U(q);
        for (int k = 0; k < 5; k++) if (!(vistos >> k & 1) && !strcmp(nm, S[k].n)) { vistos |= 1u << k; uint32_t z = q + 56; if (U(z) == ~0u) { uint32_t v = U(z + 4); z += 20 + 4 * (v >= 2) + 4 * (v >= 3); }
            for (const int8_t *c = S[k].c; *c >= 0; c += 2) { if (U(z) <= (uint32_t)c[0] || U(z) <= (uint32_t)c[1]) MAL("data.win: %s no es el esperado", nm); P(z + 4 + 4 * c[0], U(z + 4 + 4 * c[1])); } } }
    if (vistos != 31) MAL("data.win: faltan dibujos de botones");
    uint32_t t = trozo("TXTR"), a = trozo("AUDO"), n = U(t + 8); if (t + 8 + U(t + 4) != a || a + 8 + U(a + 4) != DN) MAL("data.win: TXTR y AUDO no son los dos ultimos trozos");
    uint32_t e0 = U(U(t + 12) + 8), len = e0, ns = U(a + 8); FILE *f = abre(0, ruta(0, C_->sal, "data.t"), "wb"); uint8_t *b = pide(1 << 20), *z = pide(1 << 20); static const uint8_t cero[128];
#define PON(x, m) do { uint32_t m_ = (m); pon(f, x, m_); len += m_; } while (0)
    static uint32_t sitio[128], wh[128][2]; if (n > 128) MAL("data.win: demasiadas paginas");
    for (uint32_t i = 0; i < n; i++) { uint32_t q = U(U(t + 12 + 4 * i) + 8); wh[i][0] = be(D + q + 16); wh[i][1] = be(D + q + 20); }
    pon(f, D, e0);  /* las posiciones se corrigen al final */
    for (uint32_t i = 0; i < n; i++) { PON(cero, -len & 127); sitio[i] = len; uint32_t w = wh[i][0], h = wh[i][1], q = 8; uint8_t c[13], pal[6] = {0x5A, 0xC3, (uint8_t)i, 0x5A, 0xC3, (uint8_t)i}; memcpy(b, "\x89PNG\r\n\x1a\n", 8);
        W(c, w); W(c + 4, h); c[8] = 1; c[9] = 3; c[10] = c[11] = c[12] = 0; q += bloque(b + q, "IHDR", c, 13); q += bloque(b + q, "PLTE", pal, 6);
        uLongf zn = 1 << 18; uint32_t m = ((w + 7) / 8 + 1) * h; if (m > 600000) MAL("data.win: pagina de tamano raro"); memset(z, 0, m); if (compress2(b + q + 8, &zn, z, m, 9) != Z_OK) MAL("zlib"); q += bloque(b + q, "IDAT", b + q + 8, (uint32_t)zn); q += bloque(b + q, "IEND", 0, 0); PON(b, q); }
    PON(cero, -len & 15); uint32_t a2 = len, lt = len - t - 8; uint32_t *so = pide(4 * ns + 12); so[0] = 0x4F445541u; so[2] = ns; pon(f, so, 12 + 4 * ns); len += 12 + 4 * ns;
    for (uint32_t i = 0; i < ns; i++) { if (!(i & 63)) avisa(DT_CORTA, i, ns); PON(cero, -len & 3); so[3 + i] = len; uint32_t s = U(a + 12 + 4 * i), nb = U(s), q = 12, y = 12, al = 0; const uint8_t *w = D + s + 4; if (nb > DN - s - 4) MAL("data.win: sonido fuera del archivo"); int ok = 0;
        while (q + 8 <= nb) { uint32_t l = L32(w + q + 4); if (!memcmp(w + q, "fmt ", 4)) { if (y + 8 + l > 4096) break; memcpy(b + 4 + y, w + q, 8 + l); y += 8 + l; al = w[q + 20] | w[q + 21] << 8; }
            if (!memcmp(w + q, "data", 4)) { uint32_t m = l < 16 * al ? l : 16 * al; if (m > nb - q - 8) m = nb - q - 8; memcpy(b + 4 + y, "data", 4); memcpy(b + 8 + y, &m, 4); memcpy(b + 12 + y, w + q + 8, m); y += 8 + m; ok = 1; break; } q += 8 + l + (l & 1); }
        if (!ok) MAL("data.win: WAV sin datos"); uint32_t r = y - 8; memcpy(b, &y, 4); memcpy(b + 4, "RIFF", 4); memcpy(b + 8, &r, 4); memcpy(b + 12, "WAVE", 4); PON(b, 4 + y); }
    PON(cero, -len & 3); so[1] = len - a2 - 8; fseek(f, (long)a2, SEEK_SET); pon(f, so, 12 + 4 * ns);
    for (uint32_t i = 0; i < n; i++) P(U(t + 12 + 4 * i) + 8, sitio[i]); P(4, len - 8); P(t + 4, lt); rewind(f); pon(f, D, e0); SINC(f); cierra(0); suelta(so); suelta(b); suelta(z); avisa(DT_CORTA, 1, 1);
}

int datos(datos_c *c) {
    static const uint8_t SHA[32] = {0x2d,0x01,0xe1,0xdb,0x5d,0x27,0x3a,0xeb,0xe7,0x7d,0x50,0x67,0x39,0x9c,0x2b,0x45,0x2a,0x0b,0xfa,0xb7,0x6d,0x20,0x99,0xd9,0x23,0x61,0xc3,0xca,0xc3,0x55,0x27,0x51};
    C_ = c; c->error[0] = 0; int j = setjmp(J); if (j) { for (int i = 0; i < 4; i++) if (ab[i]) { fclose(ab[i]); ab[i] = 0; } for (int i = 0; i < 16; i++) { free(mem[i]); mem[i] = 0; } return j; }
    char orig[300], fin[300]; snprintf(orig, sizeof orig, "%sdata_steam.win", c->ent); snprintf(fin, sizeof fin, "%sdata.win", c->sal); if (!hay(orig)) snprintf(orig, sizeof orig, "%sdata.win", c->ent);
    FILE *f = abre(0, orig, "rb"); fseek(f, 0, SEEK_END); DN = (uint32_t)ftell(f); rewind(f); if (DN != 99038514) MAL("data.win no es el de la version de Steam esperada (tamano)");
    D = pide(DN); sha s; sha_ini(&s); uint8_t h[32]; for (uint32_t p = 0; p < DN;) { uint32_t n = DN - p < 1u << 20 ? DN - p : 1u << 20; lee(f, D + p, n); sha_mas(&s, D + p, n); p += n; avisa(DT_LEE, p, DN); } cierra(0); sha_fin(&s, h);
    if (memcmp(h, SHA, 32)) MAL("data.win no es el de la version de Steam esperada (contenido)");
    texturas(); sonidos(); shaders(); textos(); corta();
    if (!strcmp(orig, fin)) { char g[300]; snprintf(g, sizeof g, "%sdata_steam.win", c->ent); if (rename(orig, g)) MAL("no se puede renombrar data.win"); }
    cambia(ruta(0, c->sal, "data.t"), fin); suelta(D); D = 0; return 0;
}
#ifdef DATOS_PC
#include <time.h>
static int corte = -1; static int av(int f, uint32_t a, uint32_t b) { static int u = -1; int p = (int)(100ull * a / b); if (p / 20 + 10 * f != u) { u = p / 20 + 10 * f; printf("fase %d %d%% %.1f s\n", f, p, (double)clock() / CLOCKS_PER_SEC); fflush(stdout); } return corte >= 0 && f == DT_TEX && p >= corte; }
int main(int n, char **v) { if (n < 3) { printf("uso: datos carpeta_steam/ salida/ [cortar en %%]\n"); return 2; } datos_c c = {v[1], v[2], av, ""}; if (n > 3) corte = atoi(v[3]); int r = datos(&c); printf("%d %s\n", r, c.error); return r; }
#endif
