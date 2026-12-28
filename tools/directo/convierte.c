/* Ver convierte.h. Hace lo mismo que directo.c, pero region a region: en memoria solo estan el .exe y una region (12 MiB).
   La plantilla es el ejecutable ya enlazado con nuestra capa y el hueco del codigo a cero; aqui se copia y se rellena.
   Cada region acabada queda en la tarjeta y anotada en el fichero de estado: si se corta, se sigue por la siguiente. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "emit.h"
#include "convierte.h"
#ifdef __vita__
#include <unistd.h>
#define SINC(f) (fflush(f), fsync(fileno(f)))
#else
#define SINC(f) fflush(f)
#endif

#define REG (12u << 20)
#define MAXR 32
/* fun.bin (prepara.py): cabecera y pares {inicio, fin | gml << 31} */
typedef struct { char magia[8]; uint8_t exe[32], final_[32]; uint32_t exe_n, nf, hueco, hueco_n; } cab;
typedef struct { uint32_t f0, f1, off, isl, n; uint8_t h[32]; uint32_t *e; } reg;  /* h: SHA-256 del codigo, sin los puentes */
typedef struct { uint32_t a; char kind[8]; int pop; char tail; } nat;
static cab H; static conv *C_; static jmp_buf J;
static gctx G; static uint32_t (*F)[2], *OFF; static nat N[2048]; static uint32_t nn;
static struct { uint32_t va, n, off; } SEC[16]; static uint32_t nsec;
static uint8_t *rel; static reg R[MAXR]; static uint32_t nr;
static uint32_t HK[65536]; static uint16_t HV[65536], HN[65536];  /* direccion -> funcion + 1 y nativa + 1 */

#define MAL(...) do { snprintf(C_->error, sizeof C_->error, __VA_ARGS__); longjmp(J, 1); } while (0)
static void *pide(size_t n) { void *p = calloc(1, n); if (!p) MAL("no hay memoria para %u KiB", (unsigned)(n >> 10)); return p; }
static void *mas(void *p, size_t n) { p = realloc(p, n); if (!p) MAL("no hay memoria para %u KiB", (unsigned)(n >> 10)); return p; }
static void avisa(int f, uint32_t a, uint32_t b) { if (C_->avance && C_->avance(f, a, b)) longjmp(J, 2); }
static uint32_t hueco(uint32_t a) { uint32_t h = a * 2654435761u >> 16; while (HK[h] && HK[h] != a) h = (h + 1) & 65535; HK[h] = HK[h] ? HK[h] : 0; return h; }
static int func_at(uint32_t a) { return a ? (int)HV[hueco(a)] - 1 : -1; }
static int nat_at(uint32_t a, int call) { int k = a ? (int)HN[hueco(a)] - 1 : -1; return k >= 0 && (call || N[k].tail == 't') ? k : -1; }
static int rd32(uint32_t va, uint32_t *v) { for (uint32_t k = 0; k < nsec; k++) if (va >= SEC[k].va && va + 4 <= SEC[k].va + SEC[k].n) { memcpy(v, G.file + SEC[k].off + va - SEC[k].va, 4); return 0; } return 1; }
static uint32_t thunk(uint32_t a) {
    if (a < G.text_lo || a + 5 > G.text_hi) return 0;
    const uint8_t *p = G.file + G.text_off + a - G.text_lo; int32_t k;
    if (p[0] == 0xE9) { memcpy(&k, p + 1, 4); return a + 5 + (uint32_t)k; }
    if (p[0] == 0xEB) return a + 2 + (uint32_t)(int32_t)(int8_t)p[1];
    return 0;
}
static uint32_t U32(uint32_t o) { uint32_t v; memcpy(&v, G.file + o, 4); return v; }
static uint32_t U16(uint32_t o) { return U32(o) & 0xffff; }

/* ---- SHA-256 ---- */
typedef struct { uint32_t h[8]; uint64_t n; uint8_t b[64]; } sha;
static const uint32_t K256[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define RR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static void sha_b(sha *s, const uint8_t *p) {
    uint32_t w[64], v[8]; for (int i = 0; i < 16; i++) { uint32_t x; memcpy(&x, p + 4 * i, 4); w[i] = __builtin_bswap32(x); }
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (RR(w[i - 15], 7) ^ RR(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (RR(w[i - 2], 17) ^ RR(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(v, s->h, 32);
    for (int i = 0; i < 64; i++) { uint32_t t = v[7] + (RR(v[4], 6) ^ RR(v[4], 11) ^ RR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K256[i] + w[i], u = (RR(v[0], 2) ^ RR(v[0], 13) ^ RR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 28); v[4] += t; v[0] = t + u; }
    for (int i = 0; i < 8; i++) s->h[i] += v[i];
}
static void sha_ini(sha *s) { static const uint32_t I[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; memcpy(s->h, I, 32); s->n = 0; }
static void sha_mas(sha *s, const uint8_t *p, uint32_t n) {
    while (n) { uint32_t o = s->n & 63; if (!o && n >= 64) { sha_b(s, p); s->n += 64; p += 64; n -= 64; continue; }
        uint32_t k = 64 - o < n ? 64 - o : n; memcpy(s->b + o, p, k); s->n += k; p += k; n -= k; if (!(s->n & 63)) sha_b(s, s->b); } }
static void sha_fin(sha *s, uint8_t *o) {
    uint64_t bits = s->n * 8; uint8_t z[72] = {0x80}; sha_mas(s, z, 1 + ((119 - (uint32_t)(s->n & 63)) & 63)); for (int i = 0; i < 8; i++) z[i] = (uint8_t)(bits >> (56 - 8 * i)); sha_mas(s, z, 8);
    for (int i = 0; i < 8; i++) { uint32_t x = __builtin_bswap32(s->h[i]); memcpy(o + 4 * i, &x, 4); } }

static uint32_t tam(FILE *f) { fseek(f, 0, SEEK_END); uint32_t n = (uint32_t)ftell(f); rewind(f); return n; }
static void escribe(FILE *f, uint32_t o, const void *p, uint32_t n) { if (fseek(f, (long)(H.hueco + o), SEEK_SET) || fwrite(p, 1, n, f) != n) MAL("no se puede escribir en la tarjeta (sin espacio?)"); }

static void carga(void) {
    FILE *f = fopen(C_->fun, "rb"); if (!f) MAL("falta %s", C_->fun);
    if (fread(&H, sizeof H, 1, f) != 1 || memcmp(H.magia, "RIVFUN1", 8) || H.nf > 40000) MAL("%s no vale", C_->fun);
    F = pide(8 * H.nf); OFF = pide(4 * H.nf); if (fread(F, 8, H.nf, f) != H.nf) MAL("%s esta incompleto", C_->fun); fclose(f);
    if (!C_->plantilla) H.hueco = 0;
    f = fopen(C_->exe, "rb"); if (!f) MAL("falta %s", C_->exe);
    G.size = tam(f); if (G.size != H.exe_n) MAL("RivalsofAether.exe no es la version de Steam esperada (tamano)");
    uint8_t *d = pide(G.size); G.file = d; sha s; sha_ini(&s); uint8_t h[32];
    for (uint32_t p = 0; p < G.size;) { uint32_t n = G.size - p < (1u << 20) ? G.size - p : 1u << 20; if (fread(d + p, 1, n, f) != n) MAL("no se puede leer el .exe"); sha_mas(&s, d + p, n); p += n; avisa(CV_EXE, p, G.size); }
    fclose(f); sha_fin(&s, h); if (memcmp(h, H.exe, 32)) MAL("RivalsofAether.exe no es la version de Steam esperada (contenido)");
    uint32_t pe = U32(0x3C), ns = U16(pe + 6), opt = pe + 24, st = opt + U16(pe + 20), rr = U32(opt + 96 + 40), rs = U32(opt + 96 + 44), ro = 0; G.base = U32(opt + 28); nsec = 0;
    for (uint32_t k = 0; k < ns && k < 16; k++) { uint32_t q = st + 40 * k, va = U32(q + 12), n = U32(q + 16), o = U32(q + 20); SEC[nsec].va = G.base + va; SEC[nsec].n = n; SEC[nsec++].off = o;
        if (!memcmp(d + q, ".text", 6)) { G.text_lo = G.base + va; G.text_hi = G.text_lo + U32(q + 8); G.text_off = o; } if (rr >= va && rr < va + n) ro = o + rr - va; }
    uint32_t tn = G.text_hi - G.text_lo; rel = pide(tn / 8 + 8);
    for (uint32_t p = 0; p + 8 <= rs;) { uint32_t pg = U32(ro + p), bs = U32(ro + p + 4); if (bs < 8) break; for (uint32_t k = 8; k < bs; k += 2) { uint32_t e = U16(ro + p + k); if (e >> 12 == 3) { uint32_t a = G.base + pg + (e & 4095) - G.text_lo; if (a < tn) rel[a >> 3] |= (uint8_t)(1 << (a & 7)); } } p += bs; }
    G.relbits = rel; G.func_at = func_at; G.nat_at = nat_at; G.thunk = thunk; G.rd32 = rd32;
    memset(HK, 0, sizeof HK); memset(HV, 0, sizeof HV); memset(HN, 0, sizeof HN); nn = 0;
    for (uint32_t k = 0; k < H.nf; k++) { uint32_t q = hueco(F[k][0]); HK[q] = F[k][0]; HV[q] = (uint16_t)(k + 1); }
    f = fopen(C_->nat, "r"); if (!f) MAL("falta %s", C_->nat);
    while (nn < 2047 && fscanf(f, "%x %7s %d %c", &N[nn].a, N[nn].kind, &N[nn].pop, &N[nn].tail) == 4) { uint32_t q = hueco(N[nn].a); HK[q] = N[nn].a; nn++; if (!HN[q]) HN[q] = (uint16_t)nn; }
    fclose(f);
}

/* ---- estado: cabecera de fun.bin (si cambia la version, se empieza de nuevo), regiones acabadas y donde quedo cada funcion ---- */
static void guarda(void) {
    if (!C_->estado) return; char t[256]; snprintf(t, sizeof t, "%s.t", C_->estado); FILE *f = fopen(t, "wb"); if (!f) MAL("no se puede escribir %s", t);
    int e = fwrite(&H, sizeof H, 1, f) != 1 || fwrite(&nr, 4, 1, f) != 1 || fwrite(OFF, 4, H.nf, f) != H.nf;
    for (uint32_t q = 0; q < nr; q++) e |= fwrite(&R[q], 52, 1, f) != 1 || fwrite(R[q].e, 4, R[q].n, f) != R[q].n;
    e |= fwrite("FIN1", 4, 1, f) != 1; SINC(f); if (fclose(f) || e) MAL("no se puede escribir en la tarjeta (sin espacio?)");
    remove(C_->estado); if (rename(t, C_->estado)) MAL("no se puede guardar %s", C_->estado);
}
static int recupera(void) {
    nr = 0; if (!C_->estado) return 0; FILE *f = fopen(C_->estado, "rb"); if (!f) return 0;
    cab h; uint32_t n = 0; char m[4]; int ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(&h, &H, sizeof h) && fread(&n, 4, 1, f) == 1 && n <= MAXR && fread(OFF, 4, H.nf, f) == H.nf;
    for (uint32_t q = 0; ok && q < n; q++) { ok = fread(&R[q], 52, 1, f) == 1 && R[q].n < 300000; if (!ok) break; R[q].e = pide(4 * R[q].n + 4); ok = fread(R[q].e, 4, R[q].n, f) == R[q].n; }
    ok = ok && fread(m, 4, 1, f) == 1 && !memcmp(m, "FIN1", 4); fclose(f); if (ok) nr = n; return ok;
}

#define P16(o, v) do { uint32_t v_ = (v); B[o] = (uint8_t)v_; B[(o) + 1] = (uint8_t)(v_ >> 8); } while (0)
#define BR(o, t, link) do { int32_t d_ = (int32_t)((t) - ((o) + 4)); uint32_t s_ = d_ < 0, u_ = (uint32_t)d_ >> 1, j1 = !((u_ >> 22 & 1) ^ s_), j2 = !((u_ >> 21 & 1) ^ s_); if (d_ >= 16777216 || d_ < -16777216) MAL("salto demasiado lejos"); \
    P16(o, 0xF000 | s_ << 10 | (u_ >> 11 & 0x3ff)); P16((o) + 2, ((link) ? 0xD000 : 0x9000) | j1 << 13 | j2 << 11 | (u_ & 0x7ff)); } while (0)
#define MV(o, h, im) do { uint32_t i_ = (im); P16(o, (h) | (i_ >> 11 & 1) << 10 | i_ >> 12); P16((o) + 2, (i_ >> 8 & 7) << 12 | 0xC00 | (i_ & 255)); } while (0)
static uint32_t ranura(uint32_t x) { return (x >> 31) * 0x8000 + ((X_KIND(x) >> 28) == 1 ? 0 : (X_KIND(x) >> 28) == 2 ? 0x10000 : 0x11000) + X_IDX(x); }
#define NRAN 0x12000

/* cierra la region: puentes que necesita, saltos resueltos (dentro de ella o a su puente) y a la tarjeta. Los puentes se escriben al final */
static void cierra(FILE *o, reg *q, uint8_t *B, uint32_t z, const fixup *fx, uint32_t nfx, uint32_t *slot) {
    memset(slot, 0, 4 * NRAN); q->isl = q->off + z; q->n = 0; free(q->e); q->e = 0; uint32_t cap = 0;
    for (uint32_t j = 0; j < nfx; j++) { uint32_t x = fx[j].ext, p = fx[j].off, t; int link = (B[p + 3] & 0x40) != 0;
        if (X_KIND(x) == X_FUNC && X_IDX(x) >= q->f0 && X_IDX(x) < q->f1) t = OFF[X_IDX(x)] - q->off + (x & X_SKIP ? 2 : 0);
        else { uint32_t r = ranura(x); if (!slot[r]) { if (q->n == cap) { cap = cap ? 2 * cap : 4096; q->e = realloc(q->e, 4 * cap); if (!q->e) MAL("no hay memoria"); } q->e[q->n++] = x; slot[r] = q->n; } t = z + 12 + 16 * (slot[r] - 1); }
        BR(p, t, link); }
    for (uint32_t k = q->f0; k < q->f1; k++) { uint32_t p = OFF[k] - q->off - 8; P16(p, 0xF20F); P16(p + 2, 0x0C04); BR(p + 4, z, 0); }  /* adr.w ip, cuerpo; b.w entrada */
    escribe(o, q->off, B, z); sha s; sha_ini(&s); sha_mas(&s, B, z); sha_fin(&s, q->h);
}
/* al reanudar: cuantas regiones seguidas estan enteras en la tarjeta (un corte puede perder lo ultimo que se escribio) */
static uint32_t enteras(FILE *o) {
    uint8_t *b = pide(1 << 18), h[32]; uint32_t q = 0;
    for (; q < nr; q++) { uint32_t z = R[q].isl - R[q].off; sha s; sha_ini(&s); if (z > REG || fseek(o, (long)(H.hueco + R[q].off), SEEK_SET)) break;
        while (z) { uint32_t n = z < 1u << 18 ? z : 1u << 18; if (fread(b, 1, n, o) != n) break; sha_mas(&s, b, n); z -= n; }
        sha_fin(&s, h); if (z || memcmp(h, R[q].h, 32)) break; }
    free(b); return q;
}
/* puentes de una region (ver directo.c): la palabra 8 es la direccion de h_entry, que ya esta en la plantilla */
static void puentes(FILE *f, const reg *q) {
    uint32_t n = 12 + 16 * q->n; uint8_t *B = pide(n); P16(0, 0xF8DF); P16(2, 0x3004); P16(4, 0x4718); P16(6, 0xBF00);
    for (uint32_t k = 0; k < q->n; k++) { uint32_t x = q->e[k], o = 12 + 16 * k;
        if (X_KIND(x) == X_FUNC) { uint32_t v = OFF[X_IDX(x)] + (x & X_SKIP ? 2 : 0) + 1 - (q->isl + o + 12); MV(o, 0xF240, v & 0xffff); MV(o + 4, 0xF2C0, v >> 16); P16(o + 8, 0x44FC); P16(o + 10, 0x4760); P16(o + 12, 0xBF00); P16(o + 14, 0xBF00); }
        else { int isn = X_KIND(x) == X_NAT; uint32_t h = isn ? (!strcmp(N[X_IDX(x)].kind, "fn") ? H_NAT : N[X_IDX(x)].pop ? H_RTN4 : H_RTN0) : X_IDX(x);
            P16(o, 0xF8DA); P16(o + 2, 0x9038);
            if (isn) { uint32_t w = 4 * (H_N + X_IDX(x)); if (w >= 4096) MAL("demasiadas nativas"); P16(o + 4, 0xF8D9); P16(o + 6, 0xC000 | w); o += 4; }
            P16(o + 4, 0xF8D9); P16(o + 6, 0xF000 | 4 * h); } }
    escribe(f, q->isl, B, 8); escribe(f, q->isl + 12, B + 12, n - 12); free(B);
}

void sha256(const char *path, uint8_t out[32], int (*av)(int, uint32_t, uint32_t), int fase) {
    memset(out, 0, 32); FILE *f = fopen(path, "rb"); if (!f) return; uint32_t n = tam(f), p = 0; uint8_t *b = malloc(1 << 18); sha s; sha_ini(&s);
    for (size_t k; (k = fread(b, 1, 1 << 18, f)) > 0;) { sha_mas(&s, b, (uint32_t)k); p += (uint32_t)k; if (av) av(fase, p, n); }
    fclose(f); free(b); sha_fin(&s, out);
}

int convierte(conv *c) {
    C_ = c; c->error[0] = 0; static FILE *o; o = 0; int j = setjmp(J); if (j) { if (o) fclose(o); return j; }
    x_realloc = mas; carga(); int sigue = recupera(); if (sigue) o = fopen(c->salida, "r+b"); if (o) nr = enteras(o);
    if (!o) { nr = 0; o = fopen(c->salida, "wb"); if (!o) MAL("no se puede crear %s", c->salida);
        if (c->plantilla) { FILE *t = fopen(c->plantilla, "rb"); if (!t) MAL("falta %s", c->plantilla); uint32_t n = tam(t), p = 0; uint8_t *b = pide(1 << 20);
            for (size_t k; (k = fread(b, 1, 1 << 20, t)) > 0;) { if (fwrite(b, 1, k, o) != k) MAL("no hay espacio en la tarjeta"); p += (uint32_t)k; avisa(CV_COPIA, p, n); }
            fclose(t); free(b); if (p != n) MAL("no se puede leer la plantilla"); }
        SINC(o); if (fclose(o)) MAL("no hay espacio en la tarjeta"); o = fopen(c->salida, "r+b"); if (!o) MAL("no se puede abrir %s", c->salida); guarda(); }
    uint8_t *B = pide(REG); uint32_t *slot = pide(4 * NRAN), cap = 1 << 16, nfx = 0, z = 0; fixup *fx = pide(cap * sizeof *fx); tresult r;
    uint32_t k = nr ? R[nr - 1].f1 : 0; reg *q = &R[nr]; q->f0 = k; q->off = nr ? R[nr - 1].isl + 12 + 16 * R[nr - 1].n : 0;
    if (!(nr && k == H.nf)) for (; k <= H.nf; k++) {  /* se corto con todas las regiones hechas: solo faltan los puentes */
        uint32_t s = 0; if (k < H.nf) { int e = translate(&G, F[k][0], F[k][1] & 0x7fffffffu, (int)(F[k][1] >> 31), &r); if (e) MAL("error %d al traducir %x", e, (unsigned)F[k][0]); s = 8 + ((r.len + 3) & ~3u); if (s > REG) MAL("funcion demasiado grande"); }
        if (k == H.nf || z + s > REG) { q->f1 = k; cierra(o, q, B, z, fx, nfx, slot); SINC(o); { FILE *w = o; o = 0; if (fclose(w)) MAL("no se puede escribir en la tarjeta"); } o = fopen(c->salida, "r+b"); if (!o) MAL("no se puede abrir %s", c->salida);
            uint32_t p = q->isl + 12 + 16 * q->n; nr++; guarda(); if (k == H.nf) break; if (nr == MAXR) MAL("demasiadas regiones"); q = &R[nr]; q->e = 0; q->f0 = k; q->off = p; z = nfx = 0; }
        OFF[k] = q->off + z + 8; memcpy(B + z + 8, r.code, r.len); memset(B + z + 8 + r.len, 0, s - 8 - r.len);
        if (nfx + r.nfx > cap) { cap = 2 * (nfx + r.nfx); fx = realloc(fx, cap * sizeof *fx); if (!fx) MAL("no hay memoria"); }
        for (uint32_t i = 0; i < r.nfx; i++) { fx[nfx].off = z + 8 + r.fx[i].off; fx[nfx++].ext = r.fx[i].ext; }
        z += s; if (!(k & 15)) avisa(CV_TRADUCE, F[k][0] - G.text_lo, G.text_hi - G.text_lo);
    }
    if (R[nr - 1].isl + 12 + 16 * R[nr - 1].n != H.hueco_n) { if (c->estado) remove(c->estado); MAL("el codigo mide %u y deberia medir %u", (unsigned)(R[nr - 1].isl + 12 + 16 * R[nr - 1].n), (unsigned)H.hueco_n); }
    for (uint32_t i = 0; i < nr; i++) puentes(o, &R[i]);
    SINC(o); FILE *w = o; o = 0; if (fclose(w)) MAL("no se puede escribir en la tarjeta");
    free(B); free(slot); free(fx); free((void *)G.file); free(rel); G.file = 0;
    if (c->plantilla) { uint8_t h[32]; sha256(c->salida, h, c->avance, CV_COMPRUEBA); if (memcmp(h, H.final_, 32)) { if (c->estado) remove(c->estado); MAL("el resultado no es el esperado; vuelve a intentarlo"); } }
    if (c->estado) remove(c->estado); return 0;
}
#ifdef CONVIERTE_PC
#include <time.h>
static int corta = -1; static int av(int f, uint32_t a, uint32_t b) { static int u = -1; int p = (int)(100ull * a / b); if (p / 10 != u) { u = p / 10; printf("fase %d %d%%\n", f, p); fflush(stdout); } if (corta == 100 && f == CV_COMPRUEBA) exit(9); return f == CV_TRADUCE && corta >= 0 && p >= corta; }  /* 100: como un corte de luz con todo escrito */
int main(int n, char **v) { if (n < 5) { printf("uso: convierte exe fun.bin nat.txt salida [plantilla|- [estado|- [cortar en %%]]]\n"); return 2; }
    conv c = {v[1], v[2], v[3], n > 5 && *v[5] != '-' ? v[5] : 0, v[4], n > 6 && *v[6] != '-' ? v[6] : 0, av, ""}; if (n > 7) corta = atoi(v[7]); clock_t t = clock(); int r = convierte(&c); printf("%d %s en %.1f s\n", r, c.error, (double)(clock() - t) / CLOCKS_PER_SEC); return r; }
#endif
