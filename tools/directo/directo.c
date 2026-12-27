/* Traductor directo x86 -> Thumb-2 de todo el juego (roadmap 8.2b, fase 1), en el PC.
   uso: directo roa.exe funciones.tsv nat.txt salida [inicio [fin]]
   Escribe salida.bin (codigo), salida.S (lo incrusta y nombra cada funcion) y salida.tsv (tamanos). Todo deriva del juego: a work/. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "emit.h"

static gctx G;
typedef struct { uint32_t lo, hi, off, len, nins; int gml; uint8_t *code; fixup *fx; uint32_t nfx; } fn;
static fn *F; static uint32_t nf;
typedef struct { uint32_t a; char kind[8]; int pop; char tail; } nat;
static nat N[16384]; static uint32_t nn; static int32_t *NI;  /* direccion -> indice en N + 1 */
static int32_t *FI;  /* inicio de funcion -> indice + 1 */
static struct { uint32_t va, n, off; } SEC[16]; static uint32_t nsec;
static uint8_t *rel;

static int func_at(uint32_t a) { return a >= G.text_lo && a < G.text_hi ? FI[a - G.text_lo] - 1 : -1; }
static int nat_at(uint32_t a, int call) { if (a < G.text_lo || a >= G.text_hi) return -1; int k = NI[a - G.text_lo] - 1; return k >= 0 && (call || N[k].tail == 't') ? k : -1; }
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
static void load(const char *exe, const char *tsv, const char *natf) {
    FILE *f = fopen(exe, "rb"); if (!f) exit(2); fseek(f, 0, 2); G.size = (uint32_t)ftell(f); rewind(f); uint8_t *d = malloc(G.size); if (fread(d, 1, G.size, f) != G.size) exit(2); fclose(f); G.file = d;
    uint32_t pe = U32(0x3C), ns = U16(pe + 6), opt = pe + 24, st = opt + U16(pe + 20), rr = U32(opt + 96 + 40), rs = U32(opt + 96 + 44), ro = 0; G.base = U32(opt + 28);
    for (uint32_t k = 0; k < ns; k++) { uint32_t s = st + 40 * k, va = U32(s + 12), n = U32(s + 16), o = U32(s + 20); SEC[nsec].va = G.base + va; SEC[nsec].n = n; SEC[nsec++].off = o;
        if (!memcmp(d + s, ".text", 6)) { G.text_lo = G.base + va; G.text_hi = G.text_lo + U32(s + 8); G.text_off = o; } if (rr >= va && rr < va + n) ro = o + rr - va; }
    uint32_t tn = G.text_hi - G.text_lo; rel = calloc(tn / 8 + 8, 1); FI = calloc(tn + 1, 4);
    for (uint32_t p = 0; p + 8 <= rs;) { uint32_t pg = U32(ro + p), bs = U32(ro + p + 4); if (bs < 8) break; for (uint32_t k = 8; k < bs; k += 2) { uint32_t e = U16(ro + p + k); if (e >> 12 == 3) { uint32_t a = G.base + pg + (e & 4095) - G.text_lo; if (a < tn) rel[a >> 3] |= (uint8_t)(1 << (a & 7)); } } p += bs; }
    G.relbits = rel; G.func_at = func_at; G.nat_at = nat_at; G.thunk = thunk; G.rd32 = rd32;
    F = malloc(40000 * sizeof *F); char l[4096]; f = fopen(tsv, "r"); if (!f) exit(2);
    while (fgets(l, sizeof l, f)) { char *p = l; uint32_t a = strtoul(p, &p, 16), b = strtoul(p, &p, 16), c = 0; if (*p != '\t' || !a) continue; p = strchr(p + 1, '\t'); if (!p) continue; p++;
        if (!strncmp(p, "gml", 3)) c = 1; else if (strncmp(p, "rt", 2)) continue;
        memset(&F[nf], 0, sizeof *F); F[nf].lo = a; F[nf].hi = b; F[nf].gml = (int)c; FI[a - G.text_lo] = (int32_t)++nf; }
    fclose(f); f = fopen(natf, "r"); if (!f) exit(2);
    NI = calloc(tn + 1, 4); while (nn < 16383 && fscanf(f, "%x %7s %d %c", &N[nn].a, N[nn].kind, &N[nn].pop, &N[nn].tail) == 4) { nn++; if (!NI[N[nn - 1].a - G.text_lo]) NI[N[nn - 1].a - G.text_lo] = (int32_t)nn; }
    fclose(f);
}

int main(int ac, char **av) {
    if (ac < 5) { fprintf(stderr, "uso: directo roa.exe funciones.tsv nat.txt salida [inicio [fin]]\n"); return 2; }
    load(av[1], av[2], av[3]); uint32_t lo = ac > 5 ? strtoul(av[5], 0, 16) : 0, hi = ac > 6 ? strtoul(av[6], 0, 16) : ac > 5 ? lo + 1 : ~0u;
    tresult r; clock_t t0 = clock(); static uint32_t unh_[24], sop[4][256], bo[64], no[64]; uint64_t sum[2][6] = {{0}}; char nm[512];
    snprintf(nm, sizeof nm, "%s.unh", av[4]); FILE *fu = fopen(nm, "w");
    for (uint32_t k = 0; k < nf; k++) {
        fn *f = &F[k]; if (f->lo < lo || f->lo >= hi) continue;
        int e = translate(&G, f->lo, f->hi, f->gml, &r); if (e) { fprintf(stderr, "error %d en %x\n", e, f->lo); return 1; }
        f->len = r.len; f->nins = r.nins; f->nfx = r.nfx; f->code = malloc(r.len); memcpy(f->code, r.code, r.len); f->fx = malloc(r.nfx * sizeof(fixup) + 1); memcpy(f->fx, r.fx, r.nfx * sizeof(fixup));
        uint64_t *s = sum[f->gml]; s[0]++; s[1] += r.nins; s[2] += r.len; s[3] += r.narm; s[4] += r.npool; s[5] += r.nslow;
        for (int j = 0; j < 24; j++) { unh_[j] += r.unh[j]; if (r.unh[j]) fprintf(fu, "%x %s x%u\n", f->lo, UNH[j], r.unh[j]); }
        for (int j = 0; j < 64; j++) { bo[j] += r.bytes_op[j]; no[j] += r.n_op[j]; } for (int m = 0; m < 4; m++) for (int j = 0; j < 256; j++) sop[m][j] += r.slowop[m][j];
    }
    fclose(fu); printf("traducido en %.2f s\n", (double)(clock() - t0) / CLOCKS_PER_SEC);
    for (int g = 1; g >= 0; g--) printf("%s: %u funciones, %u instr x86 -> %u ARM, %.2f MiB (constantes %.2f), por el interprete %u\n", g ? "gml" : "rt", (unsigned)sum[g][0], (unsigned)sum[g][1], (unsigned)sum[g][3], sum[g][2] / 1048576.0, sum[g][4] / 1048576.0, (unsigned)sum[g][5]);
    printf("sin tratar:"); for (int j = 0; j < 24; j++) if (unh_[j]) printf(" [%s] %u;", UNH[j], unh_[j]);
    printf("\ninterprete:"); for (int m = 0; m < 4; m++) for (int j = 0; j < 256; j++) if (sop[m][j]) printf(" %d:%02x=%u", m, j, sop[m][j]);
    printf("\nbytes por clase (tamano maximo):"); for (int j = 0; j < 64; j++) if (bo[j] > 20000) printf(" op%d %u/%u=%.1f", j, bo[j], no[j], (double)bo[j] / no[j]);
    printf("\n");

    /* colocacion: regiones de como mucho 12 MiB con una isla al final (auxiliares, nativas y saltos a otras regiones) */
    snprintf(nm, sizeof nm, "%s.bin", av[4]); FILE *fb = fopen(nm, "wb"); snprintf(nm, sizeof nm, "%s.S", av[4]); FILE *fs = fopen(nm, "w"); snprintf(nm, sizeof nm, "%s.tsv", av[4]); FILE *ft = fopen(nm, "w");
    uint32_t REG = 12u << 20, nr = 0, cap = 0; int32_t *rg = calloc(nf + 1, 4); struct { uint32_t f0, f1, off, isl, n; uint32_t *e; } R[64]; memset(R, 0, sizeof R);
    for (uint32_t k = 0, sz = 0; k < nf; k++) { fn *f = &F[k]; if (!f->code) { rg[k] = -1; continue; } uint32_t z = 8 + ((f->len + 3) & ~3u); if (!nr || sz + z > REG) { R[nr].f0 = k; nr++; sz = 0; } sz += z; rg[k] = (int32_t)nr - 1; R[nr - 1].f1 = k + 1; }
    uint32_t p = 0; uint32_t *slot = calloc(3 * 65536, 4);
    for (uint32_t q = 0; q < nr; q++) {
        R[q].off = p; for (uint32_t k = R[q].f0; k < R[q].f1; k++) if (F[k].code) { F[k].off = p + 8; p += 8 + ((F[k].len + 3) & ~3u); }
        R[q].isl = p; R[q].e = malloc(4 * 200000); (void)cap;
#define ISL(x) (slot[(X_KIND(x) >> 28) * 0 + (((x) >> 31) * 0x8000 + ((X_KIND(x) >> 28) == 1 ? 0 : (X_KIND(x) >> 28) == 2 ? 0x10000 : 0x11000) + X_IDX(x))])
        memset(slot, 0, 3 * 65536 * 4);
        for (uint32_t k = R[q].f0; k < R[q].f1; k++) for (uint32_t j = 0; j < F[k].nfx; j++) { uint32_t x = F[k].fx[j].ext; if (X_KIND(x) == X_FUNC && (rg[X_IDX(x)] == (int32_t)q)) continue; if (!ISL(x)) { ISL(x) = R[q].n + 1; R[q].e[R[q].n++] = x; } }
        p += 12 + 16 * R[q].n;
    }
    fprintf(fs, "/* generado por tools/directo: deriva del juego, no va al repo */\n.syntax unified\n.thumb\n.section .text.directo,\"ax\",%%progbits\n.p2align 4\n.global g_direct\ng_direct:\n");
    uint32_t tot = p, done = 0; uint8_t *B = calloc(tot + 16, 1);
#define P16(o, v) do { uint32_t v_ = (v); B[o] = (uint8_t)v_; B[(o) + 1] = (uint8_t)(v_ >> 8); } while (0)
#define BR(o, t, link) do { int32_t d_ = (int32_t)((t) - ((o) + 4)); uint32_t s_ = d_ < 0, u_ = (uint32_t)d_ >> 1, j1 = !((u_ >> 22 & 1) ^ s_), j2 = !((u_ >> 21 & 1) ^ s_); if (d_ >= 16777216 || d_ < -16777216) { fprintf(stderr, "salto lejos\n"); return 1; } \
        P16(o, 0xF000 | s_ << 10 | (u_ >> 11 & 0x3ff)); P16((o) + 2, ((link) ? 0xD000 : 0x9000) | j1 << 13 | j2 << 11 | (u_ & 0x7ff)); } while (0)
    uint32_t nst = 0;
    for (uint32_t q = 0; q < nr; q++) {
        memset(slot, 0, 3 * 65536 * 4); for (uint32_t k = 0; k < R[q].n; k++) ISL(R[q].e[k]) = R[q].isl + 12 + 16 * k;
        for (uint32_t k = R[q].f0; k < R[q].f1; k++) { fn *f = &F[k]; if (!f->code) continue;
            P16(f->off - 8, 0xF20F); P16(f->off - 6, 0x0C04 | 0); BR(f->off - 4, R[q].isl, 0);  /* adr.w ip, cuerpo; b.w entrada */
            memcpy(B + f->off, f->code, f->len);
            for (uint32_t j = 0; j < f->nfx; j++) { uint32_t x = f->fx[j].ext, o = f->off + f->fx[j].off, link = (B[o + 3] & 0x40) != 0, t;
                if (X_KIND(x) == X_FUNC && rg[X_IDX(x)] == (int32_t)q) t = F[X_IDX(x)].off + (x & X_SKIP ? 2 : 0); else t = ISL(x);
                BR(o, t, link); }
            fprintf(ft, "%x\t%d\t%u\t%u\t%u\n", f->lo, f->gml, f->nins, f->len, f->off);
        }
        /* isla: 0 entrada desde codigo nativo: ldr.w r3,[pc,#4]; bx r3; nop; .word h_entry */
        uint32_t o = R[q].isl; P16(o, 0xF8DF); P16(o + 2, 0x3004); P16(o + 4, 0x4718); P16(o + 6, 0xBF00);
        fprintf(fs, ".incbin DIRECTO_BIN,%u,%u\n.word h_entry\n", done, o + 8 - done); done = o + 12;
        for (uint32_t k = 0; k < R[q].n; k++) { uint32_t x = R[q].e[k]; o = R[q].isl + 12 + 16 * k; nst++;
            if (X_KIND(x) == X_FUNC) { uint32_t t = F[X_IDX(x)].off; if (rg[X_IDX(x)] < 0) t = 0; else t += x & X_SKIP ? 2 : 0;
                uint32_t v = t + 1 - (o + 12); /* movw ip; movt ip; add ip,pc; bx ip */
#define MV(o, h, im) do { uint32_t i_ = (im); P16(o, (h) | (i_ >> 11 & 1) << 10 | i_ >> 12); P16((o) + 2, (i_ >> 8 & 7) << 12 | 0xC00 | (i_ & 255)); } while (0)
                MV(o, 0xF240, v & 0xffff); MV(o + 4, 0xF2C0, v >> 16); P16(o + 8, 0x44FC); P16(o + 10, 0x4760); P16(o + 12, 0xBF00); P16(o + 14, 0xBF00); }
            else { int isn = X_KIND(x) == X_NAT; uint32_t h = isn ? (!strcmp(N[X_IDX(x)].kind, "fn") ? H_NAT : N[X_IDX(x)].pop ? H_RTN4 : H_RTN0) : X_IDX(x);
                P16(o, 0xF8DA); P16(o + 2, 0x9038); /* ldr.w r9,[r10,#56] */
                if (isn) { uint32_t w = 4 * (H_N + X_IDX(x));
                    if (w < 4096) { P16(o + 4, 0xF8D9); P16(o + 6, 0xC000 | w); o += 4; }
                    else { P16(o + 4, 0xF240 | (w >> 11 & 1) << 10 | w >> 12); P16(o + 6, (w >> 8 & 7) << 12 | 0xC00 | (w & 255)); P16(o + 8, 0xF859); P16(o + 10, 0xC00C); o += 8; } }  /* movw ip, w; ldr ip, [r9, ip] */
                P16(o + 4, 0xF8D9); P16(o + 6, 0xF000 | 4 * h); }
        }
    }
    fprintf(fs, ".incbin DIRECTO_BIN,%u,%u\n.p2align 2\n.global g_direct_n\n.set g_direct_n,%u\n", done, tot - done, tot);
    fwrite(B, 1, tot, fb); fclose(fb);
    for (uint32_t k = 0; k < nf; k++) if (F[k].code) { int o = -1; { int j = NI[F[k].lo - G.text_lo] - 1; if (j >= 0 && !strcmp(N[j].kind, "fn")) o = 1; }
        fprintf(fs, ".global %s_%x\n.type %s_%x,%%function\n.thumb_set %s_%x,g_direct+%u\n", o > 0 ? "orig" : "f", F[k].lo, o > 0 ? "orig" : "f", F[k].lo, o > 0 ? "orig" : "f", F[k].lo, F[k].off - 8); }
    fprintf(fs, ".data\n.p2align 2\n.global g_dtab\ng_dtab:\n.word h_entry,h_nat,h_rtn0,h_rtn4,h_slow,h_icall,h_cvtt,h_trap,h_fld64,h_fld32,h_fstp64,h_fstp32\n");
    for (uint32_t k = 0; k < nn; k++) fprintf(fs, ".word %s_%x%s\n", !strcmp(N[k].kind, "fn") ? "f" : "rtn", N[k].a, N[k].a == 0x401680 && strcmp(N[k].kind, "fn") ? "_c" : "");
    fclose(fs); fclose(ft);
    printf("total colocado: %.2f MiB en %u regiones, %u saltos intermedios\n", tot / 1048576.0, nr, nst);
    return 0;
}
