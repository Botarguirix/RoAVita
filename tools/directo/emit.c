/* Traductor directo x86 -> Thumb-2, funcion a funcion, sin compilador (roadmap 8.2b, fase 1).
   Registros: eax r0, edx r1, ecx r2, ebx r4, esi r5, edi r6, ebp r7, esp = sp (la pila del juego ES la pila de ARM: call = bl y la
   funcion empieza con push {lr}, que deja la vuelta donde x86 la deja; ret = pop {pc}). xmm0-7 = q0-q7. r10 = g_fs, r11 = g_delta.
   Auxiliares: r3 (con su constante recordada), r8, r9, r12, lr, d16-d31.
   Los indicadores de x86 son los de ARM; `kind` dice como leerlos en cada punto (acarreo invertido tras una resta, etc.). */
#include <stdlib.h>
#include <string.h>
#include "emit.h"

const char *const UNH[24] = {"", "acarreo mezclado", "paridad", "ja/jbe tras suma", "acarreo a traves de inc/dec", "adc de 8/16", "adc/sbb con otro acarreo", "desplaz. 8/16",
    "salto a mitad", "constante lejos", "cmovne tras ucomisd", "setcc raro", "sin decodificar", "switch", "indicadores tras imul", "cae fuera", "llamada desconocida", "fs con base", "cl con indicadores", "cvtt con indicadores", "tabla de bytes", "", "", ""};

enum { AL = 14, IP = 12, SP = 13, LR = 14, PC = 15, T = 3 };
enum { FZ = 1, FS_ = 2, FC = 4, FO = 8, FP = 16, FALL = 31 };
enum { KSUB = 1, KADD = 2, KLOG = 4, KFP = 8, KFPE = 16, KPAR = 32, KMUL = 64, KSAH = 128 /* tras sahf con jp detras: V = paridad */ };
static const uint8_t RM[8] = {0, 2, 1, 4, SP, 7, 5, 6};
static const uint8_t CCUSE[8] = {FO, FC, FZ, FC | FZ, FS_, FP, FS_ | FO, FZ | FS_ | FO};

enum { I_BCC, I_B, I_EXT, I_LIT, I_POOL, I_ADR, I_DATA, I_SWT };
typedef struct { uint32_t pos; uint8_t type, cond, reg, size8; uint32_t size, a, b; } item;
typedef struct { uint32_t item, n, cap, est; uint32_t *v; } pool;

static struct {
    const gctx *g; tresult *r; uint32_t lo, hi; int gml;
    x86ins *in; uint32_t n, cap; uint8_t *fl, *kin, *tgt, *skip; uint32_t *lpos, *litem; int32_t *map; uint32_t mapcap;
    uint16_t *c; uint32_t nc, ccap; item *it; uint32_t nit, itcap; uint32_t est;
    pool *pl; uint32_t npl, plcap; int open; uint32_t cur;
    int k3; uint32_t v3; int packed;
    struct { uint32_t a, first, n; } *sw; uint32_t nsw, swcap; uint32_t *cs; uint32_t ncs, cscap;
    uint32_t *ia; uint32_t iacap; uint8_t *out; uint32_t outcap; fixup *fx; uint32_t fxcap;
    struct { uint8_t *p; uint32_t n, item; } dt[64]; uint32_t ndt, dtout;
} S;
void *(*x_realloc)(void *, size_t) = realloc;  /* convierte.c pone una que avisa si no hay memoria */
#define GROW(p, n, cap, k) do { if ((n) + (k) > (cap)) { (cap) = ((n) + (k)) + ((n) + (k)) / 3 + 64; (p) = x_realloc((p), (size_t)(cap) * sizeof *(p)); } } while (0)

static void unh(int k) { S.r->nunh++; S.r->unh[k]++; }
static void h16(uint32_t a) { GROW(S.c, S.nc, S.ccap, 1); S.c[S.nc++] = (uint16_t)a; S.est += 2; S.r->narm++; }
static void h32(uint32_t a, uint32_t b) { h16(a); h16(b); S.r->narm--; }
static void W(int rd) { if (rd == T) S.k3 = 0; }
static item *mkitem(int type, uint32_t max) {
    GROW(S.it, S.nit, S.itcap, 1); item *i = &S.it[S.nit++]; memset(i, 0, sizeof *i); i->type = (uint8_t)type; i->pos = S.nc; i->size = 2; S.est += max;
    S.r->narm++; return i;
}

/* ---- constantes ---- */
static int modimm(uint32_t v) {
    if (v < 256) return (int)v;
    uint32_t b = v & 0xff;
    if (v == (b | b << 16)) return (int)(0x100 | b);
    if (v == b * 0x01010101u) return (int)(0x300 | b);
    b = (v >> 8) & 0xff; if (v == (b << 8 | b << 24)) return (int)(0x200 | b);
    for (int r = 8; r < 32; r++) { uint32_t x = v << r | v >> (32 - r); if (x >= 0x80 && x < 256) return (int)(r << 7 | (x & 0x7f)); }
    return -1;
}
static void lit(int rd, uint32_t v) {
    if (rd == T && S.k3 && S.v3 == v) return;
    int p = -1, s = 0;
    if (S.open >= 0) { pool *q = &S.pl[S.open]; for (uint32_t k = 0; k < q->n; k++) if (q->v[k] == v) { p = S.open; s = (int)k; } }
    for (int k = (int)S.npl - 1; p < 0 && k >= 0 && k > (int)S.npl - 4; k--) if (k != S.open && S.est - S.pl[k].est < 3500)
        for (uint32_t j = 0; j < S.pl[k].n; j++) if (S.pl[k].v[j] == v) { p = k; s = (int)j; break; }
    if (p < 0) {
        if (S.open < 0) { GROW(S.pl, S.npl, S.plcap, 1); S.open = (int)S.npl++; memset(&S.pl[S.open], 0, sizeof(pool)); S.pl[S.open].est = S.est; }
        pool *q = &S.pl[S.open]; GROW(q->v, q->n, q->cap, 1); q->v[q->n] = v; p = S.open; s = (int)q->n++;
    }
    item *i = mkitem(I_LIT, 4); i->reg = (uint8_t)rd; i->a = (uint32_t)p; i->b = (uint32_t)s; if (rd > 7) i->size = 4;
    W(rd); if (rd == T) { S.k3 = 1; S.v3 = v; }
}
static void flush_pool(int jump) {
    if (S.open < 0) return;
    pool *q = &S.pl[S.open]; q->item = S.nit; item *i = mkitem(I_POOL, 4 + 4 * q->n + 4); i->a = (uint32_t)S.open; i->b = (uint32_t)jump; S.r->narm--;
    S.r->npool += 4 * q->n; q->est = S.est; S.open = -1;
}
static void flush_data(void) {
    for (; S.dtout < S.ndt; S.dtout++) { uint32_t k = S.dtout, n = (S.dt[k].n + 1) & ~1u; S.dt[k].item = S.nit; item *i = mkitem(I_DATA, n); i->a = k; i->size = n; S.r->narm--; }
}
static void movi(int rd, uint32_t v, int safe) {  /* safe: se pueden estropear los indicadores */
    if (rd == T && S.k3 && S.v3 == v) return;
    int m;
    if (safe && v < 256 && rd < 8) h16(0x2000 | rd << 8 | v);
    else if ((m = modimm(v)) >= 0) h32(0xF04F | (m >> 11) << 10, (m >> 8 & 7) << 12 | rd << 8 | (m & 255));
    else if ((m = modimm(~v)) >= 0) h32(0xF06F | (m >> 11) << 10, (m >> 8 & 7) << 12 | rd << 8 | (m & 255));
    else if (v < 65536) h32(0xF240 | (v >> 11 & 1) << 10 | v >> 12, (v >> 8 & 7) << 12 | rd << 8 | (v & 255));
    else { lit(rd, v); return; }
    W(rd); if (rd == T) { S.k3 = 1; S.v3 = v; }
}
static void movr(int rd, int rm) { if (rd != rm) { h16(0x4600 | (rd & 8) << 4 | rm << 3 | (rd & 7)); W(rd); } }

/* ---- operaciones de datos: numeros de Thumb-2 ---- */
enum { AND = 0, BIC = 1, ORR = 2, EOR = 4, ADD = 8, ADC = 10, SBC = 11, SUB = 13, RSB = 14 };
static void dpr(int op, int s, int rd, int rn, int rm, int ty, int sh) {  /* rd: 15 = solo indicadores; rn 15 con ORR = mov */
    h32(0xEA00 | op << 5 | s << 4 | rn, (sh >> 2 & 7) << 12 | rd << 8 | (sh & 3) << 6 | ty << 4 | rm); W(rd);
}
static int dpi(int op, int s, int rd, int rn, uint32_t v) {
    int m = modimm(v); if (m < 0) return 0;
    h32(0xF000 | (m >> 11) << 10 | op << 5 | s << 4 | rn, (m >> 8 & 7) << 12 | rd << 8 | (m & 255)); W(rd); return 1;
}
static void shi(int ty, int s, int rd, int rm, int n) {  /* ty 0 lsl 1 lsr 2 asr 3 ror, 1..31 */
    if (s && rd < 8 && rm < 8 && ty < 3) { h16(ty << 11 | n << 6 | rm << 3 | rd); W(rd); } else dpr(ORR, s, rd, 15, rm, ty, n);
}
static void cmpi(int rn, uint32_t v) {
    if (rn < 8 && v < 256) h16(0x2800 | rn << 8 | v);
    else if (modimm(v) >= 0) dpi(SUB, 1, 15, rn, v);
    else if (v != 0x80000000u && modimm(-v) >= 0) dpi(ADD, 1, 15, rn, -v);
    else { int t = rn == T ? 9 : T; lit(t, v); if (rn < 8 && t < 8) h16(0x4280 | t << 3 | rn); else h16(0x4500 | (rn & 8) << 4 | t << 3 | (rn & 7)); }
}
static void cmpr(int rn, int rm) { if (rn < 8 && rm < 8) h16(0x4280 | rm << 3 | rn); else if (rn != SP) h16(0x4500 | (rn & 8) << 4 | rm << 3 | (rn & 7)); else dpr(SUB, 1, 15, rn, rm, 0, 0); }
/* rd = rn + v. s: 1 indicadores necesarios, 0 dan igual, -1 no tocarlos */
static void addi(int rd, int rn, uint32_t v, int s) {
    int32_t k = (int32_t)v; uint32_t a = k < 0 ? -v : v; int neg = k < 0;
    if (rd == SP) {
        if (rn == SP && !(a & 3) && a <= 508) { if (a) h16((neg ? 0xB080 : 0xB000) | a >> 2); return; }
        if (rn == SP) { if (dpi(neg ? SUB : ADD, 0, SP, SP, a)) return; }
        addi(IP, rn, v, s); movr(SP, IP); return;
    }
    if (s <= 0 && !v) { movr(rd, rn); return; }
    if (rn == SP && s <= 0 && !neg && !(a & 3) && a <= 1020 && rd < 8) { h16(0xA800 | rd << 8 | a >> 2); W(rd); return; }
    if (s >= 0 && rd < 8 && rn < 8 && rn != SP) {
        if (a < 8 && a) { h16((neg ? 0x1E00 : 0x1C00) | a << 6 | rn << 3 | rd); W(rd); return; }
        if (rd == rn && a < 256) { h16((neg ? 0x3800 : 0x3000) | rd << 8 | a); W(rd); return; }
    }
    if (dpi(neg ? SUB : ADD, s == 1, rd, rn, a)) return;
    if (s != 1 && a < 4096) { h32((neg ? 0xF2A0 : 0xF200) | (a >> 11) << 10 | rn, (a >> 8 & 7) << 12 | rd << 8 | (a & 255)); W(rd); return; }
    int t = rn == T ? 9 : rd < 8 && rd != rn && s != 1 ? rd : T; lit(t, v);
    if (rn == SP) { dpr(ADD, s == 1, rd, SP, t, 0, 0); return; }
    if (s >= 0 && rd < 8 && rn < 8 && t < 8) { h16(0x1800 | t << 6 | rn << 3 | rd); W(rd); } else dpr(ADD, s == 1, rd, rn, t, 0, 0);
}
static void ands(int rd, int rn, uint32_t v, int s) {  /* rd = rn & v (rd 15: tst) */
    int lo = v ? __builtin_ctz(v) : 0, hi = v ? 31 - __builtin_clz(v) : 0, cont = v && (v >> lo) == (hi - lo == 31 ? ~0u : (1u << (hi - lo + 1)) - 1);
    if (dpi(AND, s, rd, rn, v)) return;
    if (rd != 15 && dpi(BIC, s, rd, rn, ~v)) return;
    if (cont && rd == 15 && hi < 31) { shi(0, 1, T, rn, 31 - hi); shi(1, 1, T, T, 31 - hi + lo); return; }
    if (cont && !lo && !s) { h32(0xF3C0 | rn, rd << 8 | hi); W(rd); return; }
    int t = rn == T ? 9 : T; lit(t, v); dpr(AND, s, rd, rn, t, 0, 0);
}

/* ---- memoria ---- */
typedef struct { int rn, rm, sh; int32_t off; } am;
enum { M_STRB, M_STRH, M_STR, M_LDRB, M_LDRH, M_LDR, M_LDRSB, M_LDRSH };
static void mem(int m, int rt, am a) {
    static const uint16_t IMM[8] = {0xF880, 0xF8A0, 0xF8C0, 0xF890, 0xF8B0, 0xF8D0, 0xF990, 0xF9B0};
    static const uint16_t R16_[8] = {0x5400, 0x5200, 0x5000, 0x5C00, 0x5A00, 0x5800, 0x5600, 0x5E00};
    static const uint16_t I16_[6] = {0x7000, 0x8000, 0x6000, 0x7800, 0x8800, 0x6800};
    int k = m >= M_LDRSB ? m - M_LDRSB : m % 3;
    if (a.rm >= 0) {
        if (!a.sh && rt < 8 && a.rn < 8 && a.rm < 8) h16(R16_[m] | a.rm << 6 | a.rn << 3 | rt);
        else h32((IMM[m] & ~0x80) | a.rn, rt << 12 | a.sh << 4 | a.rm);
    } else if (m < M_LDRSB && rt < 8 && a.rn < 8 && a.off >= 0 && !(a.off & ((1 << k) - 1)) && (a.off >> k) < 32) h16(I16_[m] | (a.off >> k) << 6 | a.rn << 3 | rt);
    else if (k == 2 && rt < 8 && a.rn == SP && a.off >= 0 && !(a.off & 3) && a.off <= 1020) h16((m == M_LDR ? 0x9800 : 0x9000) | rt << 8 | a.off >> 2);
    else if (a.off >= 0) h32(IMM[m] | a.rn, rt << 12 | a.off);
    else h32((IMM[m] & ~0x80) | a.rn, rt << 12 | 0xC00 | -a.off);
    if (m >= M_LDRB) W(rt);
}
static void addrr(int rd, int rn, int rm, int sh) {  /* rd = rn + rm << sh, sin tocar los indicadores */
    if (!sh && rd == rn) { h16(0x4400 | (rd & 8) << 4 | rm << 3 | (rd & 7)); W(rd); } else dpr(ADD, 0, rd, rn, rm, 0, sh);
}
/* direccion del operando; s: registro auxiliar que se puede usar */
static am ea(const opnd *o, int s) {
    am a = {0, -1, 0, 0}; uint32_t v = o->v;
    if (o->fs) { if (o->base >= 0 || o->index >= 0) unh(17); a.rn = 10; a.off = (int32_t)(v & 63); return a; }
    if (o->reloc && v >= S.g->text_lo && v < S.g->text_hi && o->base >= 0 && o->index < 0) {  /* tabla de bytes dentro de .text: se copia */
        uint32_t n = 0; for (uint32_t j = S.cur; j-- > 0 && j + 8 > S.cur;) if (S.in[j].op == O_ALU && (S.in[j].sub == ACMP || S.in[j].sub == AAND) && S.in[j].s.kind == K_IMM) { n = S.in[j].s.v + 1; break; }
        if (!n || n > 4096) { unh(20); n = 4; }
        uint32_t k = S.ndt < 64 ? S.ndt++ : 63; S.dt[k].p = (uint8_t *)S.g->file + S.g->text_off + (v - S.g->text_lo); S.dt[k].n = n;
        item *i = mkitem(I_ADR, 4); i->size = 4; i->reg = (uint8_t)s; i->a = k; W(s); a.rn = s; a.rm = RM[o->base]; return a;
    }
    if (o->reloc) {
        lit(s, v);
        if (o->index >= 0) { addrr(s, s, RM[o->index], o->scale); }
        if (o->base >= 0) { if (o->base == ESP) dpr(ADD, 0, s, SP, s, 0, 0); else addrr(s, s, RM[o->base], 0); }
        a.rn = s; a.rm = 11; return a;
    }
    int b = o->base >= 0 ? RM[o->base] : -1; int32_t d = (int32_t)v;
    if (b < 0 && o->index < 0) { movi(s, v, 0); a.rn = s; return a; }
    if (o->index >= 0) {
        int x = RM[o->index];
        if (b < 0) { if (o->scale) dpr(ORR, 0, s, 15, x, 0, o->scale); else movr(s, x); b = s; }
        else if (!d) { a.rn = b; a.rm = x; a.sh = o->scale; return a; }
        else { dpr(ADD, 0, s, b, x, 0, o->scale); b = s; }
        if (d > -256 && d < 4096) { a.rn = b; a.off = d; return a; }
        addi(s, b, v, -1); a.rn = s; return a;
    }
    if (d > -256 && d < 4096) { a.rn = b; a.off = d; return a; }
    lit(s, v); a.rn = b; a.rm = s; return a;
}
static am plain(am a, int s, int32_t lim) {  /* para vldr/vstr: base + desplazamiento multiplo de 4 hasta lim */
    if (a.rm >= 0) { dpr(ADD, 0, s, a.rn, a.rm, 0, a.sh); a.rn = s; a.rm = -1; a.off = 0; }
    else if ((a.off & 3) || a.off > lim || a.off < -lim) { addi(s, a.rn, (uint32_t)a.off, -1); a.rn = s; a.off = 0; }
    return a;
}

/* ---- registros parciales ---- */
static int get(const opnd *o, int w, int s) {  /* registro con el valor, extendido con ceros si w < 32 */
    if (o->kind == K_IMM) {
        if (o->reloc) { lit(s, o->v); addrr(s, s, 11, 0); } else movi(s, w == 8 ? o->v & 255 : w == 16 ? o->v & 65535 : o->v, 0);
        return s;
    }
    if (o->kind == K_MEM) { am a = ea(o, s); mem(w == 8 ? M_LDRB : w == 16 ? M_LDRH : M_LDR, s, a); return s; }
    if (w == 32) { if (o->reg == ESP) { movr(s, SP); return s; } return RM[o->reg]; }
    if (w == 16) { int r = RM[o->reg]; if (r == SP) { movr(s, SP); r = s; } if (s < 8 && r < 8) h16(0xB280 | r << 3 | s); else h32(0xFA1F, 0xF080 | s << 8 | r); W(s); return s; }
    if (o->reg < 4) { int r = RM[o->reg]; if (s < 8) h16(0xB2C0 | r << 3 | s); else h32(0xFA5F, 0xF080 | s << 8 | r); W(s); return s; }
    h32(0xF3C0 | RM[o->reg - 4], 2 << 12 | s << 8 | 7); W(s); return s;
}
static void put(const opnd *o, int w, int r, const am *a) {  /* escribe r; en memoria, en la direccion ya calculada */
    if (o->kind == K_MEM) { mem(w == 8 ? M_STRB : w == 16 ? M_STRH : M_STR, r, *a); return; }
    if (w == 32) { movr(RM[o->reg], r); return; }
    int lsb = w == 8 && o->reg >= 4 ? 8 : 0, d = RM[w == 8 ? o->reg & 3 : o->reg];
    h32(0xF360 | r, (lsb >> 2) << 12 | d << 8 | (lsb & 3) << 6 | (lsb + w - 1));
}

/* ---- saltos ---- */
static uint32_t ext_of(uint32_t a, int call) {
    for (int k = 0; k < 4; k++) {
        int n = S.g->nat_at(a, call); if (n >= 0) return X_NAT | (uint32_t)n;
        n = S.g->func_at(a); if (n >= 0) return X_FUNC | (uint32_t)n;
        a = S.g->thunk(a); if (!a) break;
    }
    return 0;
}
static void ext(uint32_t e, int link) { item *i = mkitem(I_EXT, 4); i->size = 4; i->a = e; i->b = (uint32_t)link; }
static void trap(uint32_t a) { lit(T, a); ext(X_HELP | H_TRAP, 1); }
static void bcc(int c, uint32_t t) { item *i = mkitem(c == AL ? I_B : I_BCC, 6); i->cond = (uint8_t)c; i->a = t; }
static void poplr(void) { h32(0xF85D, 0xEB04); }
static void tail(uint32_t a, int cond) {  /* salto de cola a otra funcion (cond: codigo ARM o AL) */
    uint32_t e = ext_of(a, 0); int fn = X_KIND(e) == X_FUNC;
    if (cond != AL) { h16(0xD000 | (cond ^ 1) << 8 | (fn ? 1 : e ? 3 : 3)); }  /* salta por encima */
    if (fn) ext(e | X_SKIP, 0);
    else if (e) { poplr(); ext(e, 0); }
    else { h32(0xF3AF, 0x8000); ext(X_HELP | H_TRAP, 1); unh(16); }  /* 4 + 4 bytes, como el caso anterior */
}
static int inrange(uint32_t a) { return a >= S.lo && a < S.hi; }
static int32_t idx(uint32_t a) { return inrange(a) ? S.map[a - S.lo] - 1 : -1; }

/* condiciones: hasta dos codigos ARM unidos por O; devuelve cuantos, 0 si no se sabe */
static int cond(int cc, int k, int *c) {
    static const uint8_t SUBC[16] = {6, 7, 3, 2, 0, 1, 9, 8, 4, 5, 0, 0, 11, 10, 13, 12};
    static const uint8_t FPC[16] = {0, 0, 11, 10, 0, 1, 13, 12, 0, 0, 6, 7, 0, 0, 0, 0};
    int u = CCUSE[cc >> 1];
    if (k == KFPE || k == KPAR) { if (cc == 10) { c[0] = k == KFPE; return 1; } if (cc == 11) { c[0] = k != KFPE; return 1; }  /* KPAR: Z = par */ unh(2); return 0; }
    if (k == KFP) {
        if (cc == 4) { c[0] = 0; c[1] = 6; return 2; }
        if (cc == 5) { c[0] = 1; return -1; }  /* ne y ademas ordenado */
        if (cc < 2 || cc == 8 || cc == 9 || cc > 11) { unh(2); return 0; }
        c[0] = FPC[cc]; return 1;
    }
    if (k == KMUL) { if (cc > 3) { unh(14); return 0; } c[0] = (cc & 1) ^ 1; return 1; }
    if (k == KSAH) { if (u & FO) { unh(2); return 0; } if (u & FP) { c[0] = 6 + (cc & 1); return 1; } }
    if (u & FP) { unh(2); return 0; }
    if (k & (KFP | KFPE | KPAR | KMUL)) { unh(1); return 0; }
    if ((u & FC) && (k & KADD)) {
        if (k != KADD) { unh(1); return 0; }
        if (u & FZ) { unh(3); return 0; }
        c[0] = SUBC[cc] ^ 1; return 1;
    }
    c[0] = SUBC[cc]; return 1;
}

/* ---- coma flotante ---- */
#define DN(x) (2 * (x))
static void v3(uint32_t op, int dbl, int d, int n, int m) {  /* registros: numero de d o de s */
    int D, Vd, N, Vn, M, Vm;
    if (dbl) { D = d >> 4; Vd = d & 15; N = n >> 4; Vn = n & 15; M = m >> 4; Vm = m & 15; } else { D = d & 1; Vd = d >> 1; N = n & 1; Vn = n >> 1; M = m & 1; Vm = m >> 1; }
    h32((op >> 16) | D << 6 | Vn, (op & 0xffff) | Vd << 12 | (dbl ? 0xB00 : 0xA00) | N << 7 | M << 5 | Vm);
}
static void vcv(uint32_t op, int d, int ddbl, int m, int mdbl) {
    int D = ddbl ? d >> 4 : d & 1, Vd = ddbl ? d & 15 : d >> 1, M = mdbl ? m >> 4 : m & 1, Vm = mdbl ? m & 15 : m >> 1;
    h32((op >> 16) | D << 6, (op & 0xffff) | Vd << 12 | M << 5 | Vm);
}
#define VMOVD(d, m) vcv(0xEEB00B40, d, 1, m, 1)
#define VMOVS(d, m) vcv(0xEEB00A40, d, 0, m, 0)
static void vls(int load, int dbl, int d, am a) {
    int D = dbl ? d >> 4 : d & 1, Vd = dbl ? d & 15 : d >> 1; int o = a.off < 0 ? -a.off : a.off;
    h32((load ? 0xED10 : 0xED00) | (a.off >= 0) << 7 | D << 6 | a.rn, Vd << 12 | (dbl ? 0xB00 : 0xA00) | o >> 2);
}
static void neon(uint32_t op, int q, int d, int n, int m) { h32((op >> 16) | (d >> 4) << 6 | (n & 15), (op & 0xffff) | (d & 15) << 12 | (n >> 4) << 7 | q << 6 | (m >> 4) << 5 | (m & 15)); }
static void vzero(int d, int q) { h32(0xEF80 | (d >> 4) << 6, (d & 15) << 12 | (q ? 0x50 : 0x10)); }
static void vld1(int load, int d, const opnd *o) {
    am a = ea(o, IP); if (a.rm >= 0 || a.off) { a = plain(a, IP, 0); }
    h32((load ? 0xF920 : 0xF900) | (d >> 4) << 6 | a.rn, (d & 15) << 12 | 0xA0F);
}
/* operando en memoria de 4 u 8 octetos. El juego guarda decimales en direcciones impares (bloques de su propio gestor): vldr y vstr
   exigen multiplo de 4 y la Vita cierra el juego (30004; Vita3K no lo mira). Solo se usan con esp y variables globales; si no, vld1/vst1 */
static void vmem(int load, int dbl, int d, const opnd *o) {
    if (!(o->v & 3) && o->index < 0 && (o->fs || o->base == ESP || (o->reloc && o->base < 0))) { vls(load, dbl, d, plain(ea(o, IP), IP, 1020)); return; }
    am a = ea(o, IP); if (a.rm >= 0 || a.off) a = plain(a, IP, 0);
    if (dbl) h32((load ? 0xF920 : 0xF900) | (d >> 4) << 6 | a.rn, (d & 15) << 12 | 0x70F);
    else h32((load ? 0xF9A0 : 0xF980) | (d >> 5) << 6 | a.rn, (d >> 1 & 15) << 12 | 0x80F | (d & 1) << 7);
}
/* origen SSE en un registro d/s: el propio o cargado en d16 (dbl) / en un s bajo no hay: se usa NEON con d16 */
static int xsrcd(const opnd *o) { if (o->kind == K_XMM) return DN(o->reg); vmem(1, 1, 16, o); return 16; }
static int xsrcq(const opnd *o) { if (o->kind == K_XMM) return DN(o->reg); vld1(1, 16, o); return 16; }

/* sahf y fcomi: si detras se lee P, dslow la deja en V (KSAH) */
static int conpar(const x86ins *i) { return i->op == O_SLOW && !i->map && (i->esc[0] == 0x9E || ((i->esc[0] == 0xDB || i->esc[0] == 0xDF) && i->modrm >= 0xE8 && i->modrm < 0xF8)); }
static void slow(const x86ins *i) {
    int isx87 = !i->map && i->esc[0] >= 0xD8 && i->esc[0] <= 0xDF;
    const opnd *m = i->d.kind == K_MEM ? &i->d : i->s.kind == K_MEM ? &i->s : 0; (void)isx87;
    if (m) { am a = ea(m, T); if (a.rm >= 0) { dpr(ADD, 0, T, a.rn, a.rm, 0, a.sh); } else if (a.off || a.rn != T) addi(T, a.rn, (uint32_t)a.off, -1); }
    ext(X_HELP | H_SLOW, 1);
    uint32_t w = i->esc[0] | (uint32_t)i->modrm << 8 | (uint32_t)(i->op == O_LAHF ? S.kin[S.cur] : conpar(i) ? (S.fl[S.cur] & FP) != 0 : i->imm8) << 16 | (uint32_t)i->map << 24 | (uint32_t)(i->w == 16) << 26 | (uint32_t)((S.kin[S.cur] & KADD) != 0) << 27 | (uint32_t)(i->rep) << 28 | (uint32_t)(i->pfx) << 30;
    h16(w); h16(w >> 16); S.r->narm -= 2; S.k3 = 0; S.r->nslow++; S.r->slowop[i->map][i->esc[0]]++;
}
static int slow_flags(const x86ins *i, int *use) {  /* indicadores que define una instruccion lenta */
    int b = i->esc[0]; *use = 0;
    if (i->map >= 2) return b == 0x63 || b == 0x62 ? FALL : 0;
    if (i->map == 1) { if (b == 0xB0 || b == 0xB1 || b == 0xC0 || b == 0xC1 || b == 0xBC || b == 0xBD || b == 0xA4 || b == 0xAC || b == 0xA5 || b == 0xAD || b == 0xAB || b == 0xB3 || b == 0xBB || b == 0xBA || b == 0xA3) return FALL; return 0; }
    if (b == 0x9C || b == 0x9F) { *use = FALL; return 0; }
    if (b == 0xF5 || b == 0xF8 || b == 0xF9) { *use = FALL; return FALL; }
    if (b == 0xA6 || b == 0xA7 || b == 0xAE || b == 0xAF || b == 0x9D || b == 0x9E || b == 0xF6 || b == 0xF7 || b == 0xC0 || b == 0xC1 || (b >= 0xD0 && b < 0xD4)) return FALL;
    if ((b == 0xDB || b == 0xDF) && i->modrm >= 0xE8 && i->modrm < 0xF8) return FALL;
    return 0;
}
static int is_slow_shift(const x86ins *i) { return i->op == O_SHIFT && (i->w != 32 || i->sub == SRCL || i->sub == SRCR); }
static int is_slow(const x86ins *i) {
    if (i->op == O_SLOW || i->op == O_LAHF || is_slow_shift(i)) return 1;
    if (i->op == O_ALU && (i->sub == AADC || i->sub == ASBB) && i->w != 32) return 1;
    if ((i->op == O_IMUL2 || i->op == O_XCHG || i->op == O_SHXD || i->op == O_BT || i->op == O_CWDE || i->op == O_CDQ) && i->w != 32) return 1;
    if (i->op == O_BT && i->d.kind == K_MEM && i->s.kind != K_IMM) return 1;
    if (i->op == O_CMOV && i->w != 32) return 1;
    if (i->op == O_SHXD && (i->d.kind == K_MEM || !(i->imm8 & 31))) return 1;
    if (i->op == O_PARITH && (i->w == 64 ? 0 : i->sub == 3) ) return 1;
    if ((i->op == O_ARITH || i->op == O_PARITH) && i->sub == 4) return 1;
    if (i->op == O_XCHG && (i->d.reg == ESP || i->s.reg == ESP) && i->d.kind == K_REG) return 1;
    return 0;
}

static void flagsets(const x86ins *i, int *use, int *def) {
    *use = *def = 0;
    if (is_slow(i)) { *def = slow_flags(i, use); if (i->op == O_ALU) { *use = FC; *def = FALL; } if (i->op == O_CMOV) { *use = CCUSE[i->sub >> 1]; *def = 0; }
        if (is_slow_shift(i)) { *def = FALL; if (i->sub == SRCL || i->sub == SRCR) *use = FC; } if (i->op == O_IMUL2 || i->op == O_SHXD || i->op == O_BT) *def = FALL; return; }
    switch (i->op) {
    case O_ALU: *def = FALL; if (i->sub == AADC || i->sub == ASBB) *use = FC; break;
    case O_TEST: case O_NEG: case O_SHIFT: case O_IMUL2: case O_MUL1: case O_IMUL1: case O_UCOM: case O_SHXD: case O_BT: case O_CALL: case O_CALLI: *def = FALL; break;
    case O_INC: case O_DEC: *def = FALL & ~FC; break;
    case O_JCC: if (i->sub < 16) *use = CCUSE[i->sub >> 1]; break;
    case O_SETCC: case O_CMOV: *use = CCUSE[i->sub >> 1]; break;
    }
}

/* ALU de 32 bits: rd = a op b. Devuelve la clase de indicadores que deja */
static int alu(int op, int rd, int a, const opnd *s, int live) {
    static const uint8_t OP[8] = {ADD, ORR, ADC, SBC, AND, SUB, EOR, SUB}; static const uint16_t T16[8] = {0, 0x4300, 0x4140, 0x4180, 0x4000, 0, 0x4040, 0};
    int need = live != 0, logic = op == AOR || op == AAND || op == AXOR; uint32_t v = s->v;
    if (s->kind == K_IMM && !s->reloc) {
        if (op == ACMP) { cmpi(a, v); return KSUB; }
        if (op == AADD) { if (need && v && (int32_t)v < 0 && (live & FC)) { int t = a == T ? 9 : T; movi(t, v, 0); dpr(ADD, 1, rd, a, t, 0, 0); return KADD; } if (need && !v) { dpi(ADD, 1, rd, a, 0); return KADD; } addi(rd, a, v, need); return KADD; }
        if (op == ASUB) { if (need) { if (!v || (int32_t)v < 0) { if (!dpi(SUB, 1, rd, a, v)) { int t = a == T ? 9 : T; movi(t, v, 0); dpr(SUB, 1, rd, a, t, 0, 0); } } else if (a < 8 && rd == a && v < 256) { h16(0x3800 | rd << 8 | v); W(rd); }
                             else if (!dpi(SUB, 1, rd, a, v)) { int t = a == T ? 9 : T; movi(t, v, 0); dpr(SUB, 1, rd, a, t, 0, 0); } }
                         else addi(rd, a, -v, 0); return KSUB; }
        if (op == AAND) { if (rd == a && v == ~0u) { if (need) goto cz; return KLOG; } if (v == 0) { movi(rd, 0, 1); if (need) goto cz; return KLOG; } ands(rd, a, v, need); }
        else if (op == AOR && v == ~0u) { movi(rd, v, 0); if (need) goto cz; return KLOG; }
        else if (!dpi(OP[op], need || op == AADC || op == ASBB, rd, a, v)) { int t = a == T ? 9 : T; movi(t, v, 0); dpr(OP[op], need, rd, a, t, 0, 0); }
    } else {
        int b = get(s, 32, a == T ? 9 : T);
        if (op == ACMP) { cmpr(a, b); return KSUB; }
        if (rd < 8 && a < 8 && b < 8 && (op == AADD || op == ASUB)) { h16((op == AADD ? 0x1800 : 0x1A00) | b << 6 | a << 3 | rd); W(rd); }
        else if (rd == a && rd < 8 && b < 8 && T16[op]) { h16(T16[op] | b << 3 | rd); W(rd); }
        else dpr(OP[op], need, rd, a, b, 0, 0);
    }
    if (logic) { if (live & (FC | FO)) { cz: cmpi(rd, 0); return KSUB; } return KLOG; }
    return op == AADD || op == AADC ? KADD : KSUB;
}

/* clase de indicadores que deja la instruccion si hay que leer `live` despues (igual que en emit1) */
static int kindof(const x86ins *i, int live) {
    if (is_slow(i)) return conpar(i) && (live & FP) ? KSAH : KSUB;
    switch (i->op) {
    case O_ALU: if (i->w == 32 && i->s.kind == K_REG && i->d.kind == K_REG && i->s.reg == i->d.reg && (i->sub == AXOR || i->sub == ASUB)) return live ? KSUB : KLOG;
        if (i->sub == AADD || i->sub == AADC) return KADD; if (i->sub == ASUB || i->sub == ASBB || i->sub == ACMP) return KSUB; return live & (FC | FO) ? KSUB : KLOG;
    case O_TEST: if (live & FP) return KPAR; return live & (FC | FO) ? KSUB : KLOG;
    case O_NEG: case O_DEC: return KSUB;
    case O_INC: return KADD;
    case O_SHIFT: return live & FO ? KSUB : KADD;
    case O_BT: return KADD;
    case O_UCOM: return KFP;
    case O_IMUL2: case O_MUL1: case O_IMUL1: return KMUL;
    }
    return KSUB;
}
static void bl_help(int h) { ext(X_HELP | (uint32_t)h, 1); }
static void push1(int r) { if (r < 8) h16(0xB400 | 1 << r); else if (r == LR) h16(0xB500); else h32(0xF84D, r << 12 | 0xD04); }

/* Instrucciones que iban al interprete y se ejecutan millones de veces (contadas en Vita3K, 28-12): desplazamientos de 8 y 16 bits
   y divisiones en el arranque, vectores y bits de la biblioteca matematica en los combates. Solo cuando nadie lee los indicadores
   que dejan (las de vectores no los tocan). Devuelve 1 si ya esta hecha. */
static int x87(const x86ins *i, int live);
static int rapida(const x86ins *i, int live) {
    int b = i->esc[0], g = i->modrm >> 3 & 7, e = i->modrm & 7, reg = i->modrm >= 0xC0;
    if (i->op == O_SHIFT && i->w != 32 && !live && (i->sub == SSHL || i->sub == SSAL || i->sub == SSHR || i->sub == SSAR)) {
        int w = i->w, cl = i->s.kind != K_IMM, k = cl ? 0 : i->s.v & 31, sar = i->sub == SSAR, ty = sar ? 2 : i->sub == SSHR ? 1 : 0, v; am a = {0, -1, 0, 0};
        if (!cl && !k) return 1;
        if (cl) dpi(AND, 0, 9, RM[ECX], 31);  /* antes de tocar r3: cl puede ser tambien el destino */
        if (i->d.kind == K_MEM) { a = ea(&i->d, IP); mem(w == 8 ? (sar ? M_LDRSB : M_LDRB) : (sar ? M_LDRSH : M_LDRH), T, a); }
        else { v = get(&i->d, w, T); if (v != T) movr(T, v); if (sar) { h16((w == 8 ? 0xB240 : 0xB200) | T << 3 | T); W(T); } }
        if (cl) { h32(0xFA00 | ty << 5 | T, 0xF000 | T << 8 | 9); W(T); } else shi(ty, 0, T, T, k);
        put(&i->d, w, T, &a); return 1;
    }
    if (i->op != O_SLOW) return 0;
    if (!i->map && b == 0xF7 && (g == 6 || g == 7) && reg && e != ESP && i->w == 32 && !live) {
        /* edx:eax / r32 con edx = 0 (o el signo de eax): en coma flotante, exacto para 32 bits. El A9 no divide enteros. Lo demas, al interprete */
        int sg = g == 7, r = RM[e]; uint32_t j1, j2, j3;
        if (sg) dpr(SUB, 1, 15, 1, 0, 2, 31); else h16(0x2900);
        j1 = S.nc; h16(0xD100);
        cmpi(r, 0); j2 = S.nc; h16(0xD000);
        VMOVD(17, 0);
        h32(0xEE00, 0 << 12 | 0xA10); vcv(sg ? 0xEEB80BC0 : 0xEEB80B40, 16, 1, 0, 0);
        h32(0xEE00, r << 12 | 0xA10); vcv(sg ? 0xEEB80BC0 : 0xEEB80B40, 18, 1, 0, 0);
        v3(0xEE800000, 1, 16, 16, 18);
        vcv(sg ? 0xEEBD0BC0 : 0xEEBC0BC0, 0, 0, 16, 1);
        h32(0xEE10, 8 << 12 | 0xA10); VMOVD(0, 17);
        h32(0xFB00 | 8, 0 << 12 | 1 << 8 | 0x10 | r);  /* mls edx, r8, src, eax */
        movr(0, 8);
        j3 = S.nc; h16(0xE003);  /* por encima del interprete: bl y sus 4 octetos */
        S.c[j1] |= (uint16_t)(j3 + 1 - (j1 + 2)); S.c[j2] |= (uint16_t)(j3 + 1 - (j2 + 2));
        slow(i); return 1;
    }
    if ((!i->map && b == 0xD9 && g == 7 && !reg) || (i->map == 1 && b == 0xAE && g == 3 && !reg)) {  /* fnstcw y stmxcsr: g_fs[15] y g_fs[10] apuntan a las dos palabras de control */
        am a = ea(i->d.kind == K_MEM ? &i->d : &i->s, IP);
        h32(0xF8DA, 9 << 12 | (i->map ? 40 : 60)); mem(i->map ? M_LDR : M_LDRH, 9, (am){9, -1, 0, 0}); mem(i->map ? M_STR : M_STRH, 9, a); return 1;
    }
    if (!i->map && b == 0xD9 && g == 5 && !reg) {  /* fldcw */
        h32(0xF8DA, 9 << 12 | 60); mem(M_LDRH, 8, ea(i->d.kind == K_MEM ? &i->d : &i->s, IP)); mem(M_STR, 8, (am){9, -1, 0, 0}); return 1;
    }
    if (!i->map && b >= 0xD8 && b <= 0xDF) return x87(i, live);
    if (i->map != 1) return 0;
    if (i->pfx == 2 && b == 0x2D && g != ESP) {  /* cvtss2si: al mas cercano; lo que no cabe y NaN dan 0x80000000 */
        int r = RM[g];
        if (reg) vcv(0xEEB70AC0, 16, 1, 4 * e, 0); else { VMOVD(17, 0); vmem(1, 0, 0, i->d.kind == K_MEM ? &i->d : &i->s); vcv(0xEEB70AC0, 16, 1, 0, 0); VMOVD(0, 17); }
        if (live) h32(0xF3EF, 0x8800);
        movi(9, 0x41E00000u, 0); movi(IP, 0, 0); h32(0xEC40 | 9, IP << 12 | 0xB10 | 1 << 5 | 3);  /* d19 = 2^31 */
        VMOVD(17, 0); vcv(0xEEBD0B40, 0, 0, 16, 1); h32(0xEE10, r << 12 | 0xA10); VMOVD(0, 17);
        vcv(0xEEB40B40, 16, 1, 19, 1); h32(0xEEF1, 0xFA10); h16(0xD401); movi(r, 0x80000000u, 0); W(r);
        if (live) h32(0xF388, 0x8800);
        return 1;
    }
    if (i->pfx == 0 && b == 0x51 && reg) { for (int j = 0; j < 4; j++) vcv(0xEEB10AC0, 4 * g + j, 0, 4 * e + j, 0); return 1; }  /* sqrtps */
    if (i->pfx == 3 && (b == 0x51 || b == 0x5D || b == 0x5F)) {  /* sqrtsd; minsd y maxsd: se queda el origen salvo que el destino gane (con NaN, el origen) */
        int d = DN(g), s = reg ? DN(e) : xsrcd(i->d.kind == K_MEM ? &i->d : &i->s);
        if (b == 0x51) { vcv(0xEEB10BC0, d, 1, s, 1); return 1; }
        if (live) h32(0xF3EF, 0x8800);  /* los indicadores del juego siguen vivos: se guardan en r8 */
        vcv(0xEEB40B40, d, 1, s, 1); h32(0xEEF1, 0xFA10); h16(b == 0x5F ? 0xDC01 : 0xD401); VMOVD(d, s); if (live) h32(0xF388, 0x8800); return 1;
    }
    if (i->pfx == 2 && (b == 0x5D || b == 0x5F)) {  /* minss y maxss. En memoria, el operando pasa por la parte baja de otro xmm, guardada en d17 */
        int d = 4 * g, x = (g + 1) & 7, sm = 4 * e;
        if (!reg) { VMOVD(17, DN(x)); vmem(1, 0, 4 * x, i->d.kind == K_MEM ? &i->d : &i->s); sm = 4 * x; }
        if (live) h32(0xF3EF, 0x8800);
        vcv(0xEEB40A40, d, 0, sm, 0); h32(0xEEF1, 0xFA10); h16(b == 0x5F ? 0xDC01 : 0xD401); VMOVS(d, sm); if (live) h32(0xF388, 0x8800);
        if (!reg) VMOVD(DN(x), 17);
        return 1;
    }
    if ((b == 0xD3 || b == 0xF3) && i->pfx == 1) {  /* psrlq, psllq por registro: la cuenta son 64 bits; de 64 en adelante, cero */
        int d = DN(g), s = 16;
        if (reg) s = DN(e); else vmem(1, 1, 16, i->d.kind == K_MEM ? &i->d : &i->s);
        neon(0xFFBA02C0, 0, 17, 0, s); h32(0xEFC4, 0x0010); neon(0xFF200610, 0, 17, 17, 16); neon(0xFFB40C00, 1, 18, 0, 17);
        if (b == 0xD3) neon(0xFFB90380, 1, 18, 0, 18);
        neon(0xFF300400, 1, d, 18, d); return 1;
    }
    if (b == 0x73 && i->pfx == 1 && reg && (g == 2 || g == 6)) {  /* psrlq, psllq con constante */
        int d = DN(e), n = i->imm8;
        if (n > 63) vzero(d, 1);
        else if (n) h32((g == 2 ? 0xFF80 : 0xEF80) | (d >> 4) << 6 | (g == 2 ? 64 - n : n), (d & 15) << 12 | (g == 2 ? 0x00D0 : 0x05D0) | (d >> 4) << 5 | (d & 15));
        return 1;
    }
    if (b == 0xFA && i->pfx == 1) { int d = DN(g), s; if (i->s.kind == K_MEM || i->d.kind == K_MEM) { vld1(1, 16, i->s.kind == K_MEM ? &i->s : &i->d); s = 16; } else s = DN(e); neon(0xFF200800, 1, d, d, s); return 1; }  /* psubd */
    if (b == 0x15 && i->pfx == 1 && reg) { int d = DN(g); VMOVD(d, d + 1); VMOVD(d + 1, DN(e) + 1); return 1; }  /* unpckhpd */
    if (b == 0xC5 && i->pfx == 1 && reg && g != ESP) {  /* pextrw: vmov.u16 */
        int n = DN(e) + (i->imm8 >> 2 & 1), x = i->imm8 & 3, r = RM[g];
        h32(0xEE90 | (x >> 1) << 5 | (n & 15), r << 12 | 0xB30 | (n >> 4) << 7 | (x & 1) << 6); W(r); return 1;
    }
    if (b == 0xBA && reg && e != ESP && g >= 5 && i->w == 32 && !live) { int r = RM[e]; uint32_t m = 1u << (i->imm8 & 31); dpi(g == 5 ? ORR : g == 6 ? BIC : EOR, 0, r, r, m); return 1; }  /* bts, btr, btc */
    if (b == 0xAB && reg && e != ESP && g != ESP && i->w == 32 && !live) { int r = RM[e]; dpi(AND, 0, 9, RM[g], 31); movi(8, 1, 0); h32(0xFA00 | 8, 0xF000 | 8 << 8 | 9); dpr(ORR, 0, r, r, 8, 0, 0); return 1; }  /* bts r, r */
    if (b == 0xBD && reg && e != ESP && g != ESP && i->w == 32 && !i->rep && !live) {  /* bsr: con origen 0 el destino no cambia */
        int r = RM[g]; h32(0xFAB0 | RM[e], 0xF080 | 8 << 8 | RM[e]); cmpi(8, 32); h16(0xD001); dpi(RSB, 0, r, 8, 31); return 1;
    }
    return 0;
}
/* ---- x87 en linea: g_fs[3] apunta a g_ftop, g_fs[5] es g_fpr y g_fs[7] apunta a g_fsw (los pone h_entry). Solo r8, r9, ip y d16-d18;
   los indicadores de ARM no se tocan salvo donde se guardan en r8. Lo mismo que dslow.c, sin pasar por el ---- */
static void fsl(int rt, int off) { mem(M_LDR, rt, (am){10, -1, 0, off}); }
static void sti(int r, int i) {  /* r = &ST(i) */
    fsl(r, 12); mem(M_LDR, r, (am){r, -1, 0, 0});
    if (i) { dpi(ADD, 0, r, r, (uint32_t)i); dpi(AND, 0, r, r, 7); }
    fsl(IP, 20); dpr(ADD, 0, r, IP, r, 0, 3);
}
static void vd(int load, int d, int r) { vls(load, 1, d, (am){r, -1, 0, 0}); }
static void fpushd(int d) {  /* FPUSH(d) */
    fsl(IP, 12); mem(M_LDR, 9, (am){IP, -1, 0, 0}); dpi(SUB, 0, 9, 9, 1); dpi(AND, 0, 9, 9, 7); mem(M_STR, 9, (am){IP, -1, 0, 0});
    fsl(IP, 20); dpr(ADD, 0, 8, IP, 9, 0, 3); vd(0, d, 8);
}
static void fpop(void) { fsl(IP, 12); mem(M_LDR, 9, (am){IP, -1, 0, 0}); dpi(ADD, 0, 9, 9, 1); dpi(AND, 0, 9, 9, 7); mem(M_STR, 9, (am){IP, -1, 0, 0}); }
static void fcomd(int a, int b, int live) {  /* FCOM(d[a], d[b]) */
    if (live) h32(0xF3EF, 0x8800);
    fsl(IP, 28); mem(M_LDR, 9, (am){IP, -1, 0, 0}); dpi(BIC, 0, 9, 9, 0x4500);
    vcv(0xEEB40B40, a, 1, b, 1); h32(0xEEF1, 0xFA10);
    h16(0xD607); h16(0xD403); h16(0xD107); dpi(ORR, 0, 9, 9, 0x4000); h16(0xE004); dpi(ORR, 0, 9, 9, 0x100); h16(0xE001); dpi(ORR, 0, 9, 9, 0x4500);
    mem(M_STR, 9, (am){IP, -1, 0, 0}); if (live) h32(0xF388, 0x8800);
}
static void farit(int g, int d, int a, int b) {  /* d = fop(g, a, b) */
    static const uint32_t OP[8] = {0xEE300B00, 0xEE200B00, 0, 0, 0xEE300B40, 0xEE300B40, 0xEE800B00, 0xEE800B00};
    int inv = g == 5 || g == 7; v3(OP[g] & ~0xF00u, 1, d, inv ? b : a, inv ? a : b);
}
static void fmem(int kind, const opnd *o) {  /* d16 = operando de memoria: 0 float, 1 double, 2 entero de 32 */
    if (kind == 1) { vmem(1, 1, 16, o); return; }
    VMOVD(17, 0); vmem(1, 0, 0, o); vcv(kind ? 0xEEB80BC0 : 0xEEB70AC0, 16, 1, 0, 0); VMOVD(0, 17);
}
static void fsw_r8(void) {  /* r8 = palabra de estado con la cima */
    fsl(IP, 28); mem(M_LDR, 8, (am){IP, -1, 0, 0}); dpi(BIC, 0, 8, 8, 0x3800); fsl(IP, 12); mem(M_LDR, 9, (am){IP, -1, 0, 0}); dpr(ORR, 0, 8, 8, 9, 0, 11);
}
static int x87(const x86ins *i, int live) {
    int b = i->esc[0], mr = i->modrm, g = mr >> 3 & 7, k = mr & 7;
    const opnd *o = i->d.kind == K_MEM ? &i->d : &i->s;
    if (mr < 0xC0) {
        if (o->kind != K_MEM) return 0;
        if (b == 0xD8 || b == 0xDC) {
            fmem(b == 0xDC, o); sti(8, 0); vd(1, 18, 8);
            if (g == 2 || g == 3) { fcomd(18, 16, live); if (g == 3) fpop(); }
            else { farit(g, 18, 18, 16); vd(0, 18, 8); }
            return 1;
        }
        if (b == 0xD9 && g == 2) { sti(8, 0); vd(1, 16, 8); VMOVD(17, 0); vcv(0xEEB70BC0, 0, 0, 16, 1); vmem(0, 0, 0, o); VMOVD(0, 17); return 1; }  /* fst m32 */
        if (b == 0xDD && g == 2) { sti(8, 0); vd(1, 16, 8); vmem(0, 1, 16, o); return 1; }  /* fst m64 */
        if (b == 0xDB && g == 0) { fmem(2, o); fpushd(16); return 1; }  /* fild m32 */
        if (b == 0xDD && g == 7) { fsw_r8(); mem(M_STRH, 8, ea(o, IP)); return 1; }  /* fnstsw m16 */
        return 0;
    }
    if (b == 0xD8) {
        sti(8, k); vd(1, 16, 8); sti(8, 0); vd(1, 18, 8);
        if (g == 2 || g == 3) { fcomd(18, 16, live); if (g == 3) fpop(); }
        else { farit(g, 18, 18, 16); vd(0, 18, 8); }
        return 1;
    }
    if (b == 0xDC || b == 0xDE) {
        if (b == 0xDE && mr == 0xD9) { sti(8, 1); vd(1, 16, 8); sti(8, 0); vd(1, 18, 8); fcomd(18, 16, live); fpop(); fpop(); return 1; }  /* fcompp */
        if (g == 2 || g == 3) return 0;
        static const uint8_t G[8] = {0, 1, 0, 0, 5, 4, 7, 6};  /* aqui el destino es ST(i) y resta y division van al reves */
        sti(8, 0); vd(1, 18, 8); sti(8, k); vd(1, 16, 8); farit(G[g], 16, 16, 18); vd(0, 16, 8); if (b == 0xDE) fpop(); return 1;
    }
    if (b == 0xDD) {
        if (g == 0) return 1;
        if (g == 2 || g == 3) { sti(8, 0); vd(1, 16, 8); sti(8, k); vd(0, 16, 8); if (g == 3) fpop(); return 1; }  /* fst, fstp st(i) */
        if (g == 4 || g == 5) { sti(8, k); vd(1, 16, 8); sti(8, 0); vd(1, 18, 8); fcomd(18, 16, live); if (g == 5) fpop(); return 1; }
        return 0;
    }
    if (b == 0xDA && mr == 0xE9) { sti(8, 1); vd(1, 16, 8); sti(8, 0); vd(1, 18, 8); fcomd(18, 16, live); fpop(); fpop(); return 1; }
    if (b == 0xDF && mr == 0xE0) { opnd ax = *o; ax.kind = K_REG; ax.reg = 0; fsw_r8(); put(&ax, 16, 8, 0); return 1; }  /* fnstsw ax */
    if (b != 0xD9) return 0;
    if (mr < 0xC8) { sti(8, k); vd(1, 16, 8); fpushd(16); return 1; }  /* fld st(i) */
    if (mr < 0xD0) { sti(8, 0); sti(9, k); vd(1, 16, 8); vd(1, 18, 9); vd(0, 18, 8); vd(0, 16, 9); return 1; }  /* fxch */
    if (mr == 0xE0 || mr == 0xE1) { sti(8, 0); vd(1, 16, 8); vcv(mr == 0xE0 ? 0xEEB10B40 : 0xEEB00BC0, 16, 1, 16, 1); vd(0, 16, 8); return 1; }  /* fchs, fabs */
    if (mr == 0xE8 || mr == 0xEE) { movi(8, 0, 0); movi(9, mr == 0xE8 ? 0x3FF00000u : 0, 0); h32(0xEC40 | 9, 8 << 12 | 0xB10 | 1 << 5 | 0); fpushd(16); return 1; }  /* fld1, fldz */
    return 0;
}
static void emit1(uint32_t n) {
    const x86ins *i = &S.in[n]; int live = S.fl[n], w = i->w, safe = !live, c[2]; am a = {0, -1, 0, 0};
    if (rapida(i, live)) return;
    if (is_slow(i)) { slow(i); return; }
    switch (i->op) {
    case O_NOP: break;
    case O_ALU: {
        int op = i->sub;
        if (op == AADC || op == ASBB) {  /* el acarreo tiene que venir en el sentido de ARM */
            int k = S.kin[n], want = op == AADC ? KADD : KSUB;
            if (k & (KLOG | KFP | KFPE | KPAR | KMUL)) unh(6);
            if (k != want) { if (k != (KADD ^ KSUB ^ want)) unh(6); h32(0xF3EF, 0x8900); dpi(EOR, 0, 9, 9, 1u << 29); h32(0xF389, 0x8800); }
        }
        if (i->d.kind == K_REG && w == 32) {
            int d = RM[i->d.reg];
            if (i->s.kind == K_REG && i->s.reg == i->d.reg && (op == AXOR || op == ASUB)) { movi(d, 0, 1); if (live) cmpi(d, 0); break; }
            if (d == SP) {
                if (i->s.kind == K_IMM && (op == AADD || op == ASUB) && safe) { addi(SP, SP, op == AADD ? i->s.v : -i->s.v, 0); break; }
                movr(IP, SP); alu(op, IP, IP, &i->s, live); if (op != ACMP) movr(SP, IP); break;
            }
            alu(op, d, d, &i->s, live); break;
        }
        if (w == 32) {  /* destino en memoria */
            a = ea(&i->d, IP); int v = T; mem(M_LDR, v, a);
            if (i->s.kind == K_IMM && i->s.reloc) { lit(9, i->s.v); addrr(9, 9, 11, 0); opnd x = {K_REG}; (void)x; if (op == ACMP) cmpr(v, 9); else { static const uint8_t OP[8] = {ADD, ORR, ADC, SBC, AND, SUB, EOR, SUB}; dpr(OP[op], 1, v, v, 9, 0, 0); if (live & (FC | FO) && (op == AOR || op == AAND || op == AXOR)) cmpi(v, 0); } }
            else alu(op, v, v, &i->s, live);
            if (op != ACMP) mem(M_STR, v, a); break;
        }
        {   /* 8 y 16 bits: sin signo ni desbordamiento basta con extender; si no, en la parte alta del registro */
            int mm = i->d.kind == K_MEM; if (mm) a = ea(&i->d, IP);
            int sh = 32 - w, v; uint32_t msk = w == 8 ? 255 : 65535;
            if (mm) { mem(w == 8 ? M_LDRB : M_LDRH, T, a); v = T; } else v = get(&i->d, w, T);
            if (op == ACMP && !(live & (FS_ | FO))) {
                if (i->s.kind == K_IMM) cmpi(v, i->s.v & msk); else { int b = get(&i->s, w, 9); cmpr(v, b); }
                break;
            }
            if (i->s.kind == K_IMM) movi(9, (i->s.v & msk) << sh, 0); else { int b = get(&i->s, w, 9); dpr(ORR, 0, 9, 15, b, 0, sh); }
            shi(0, 0, T, v, sh);
            static const uint8_t OP[8] = {ADD, ORR, 0, 0, AND, SUB, EOR, SUB};
            dpr(OP[op], 1, op == ACMP ? 15 : T, T, 9, 0, 0);
            if ((live & (FC | FO)) && (op == AOR || op == AAND || op == AXOR)) cmpi(T, 0);
            if (op != ACMP) { shi(1, 0, T, T, sh); put(&i->d, w, T, &a); }
        } } break;
    case O_TEST: {
        if (safe) { if (i->d.kind == K_MEM) get(&i->d, w, T); break; }
        if (live & FP) {  /* paridad del byte bajo: Z = par */
            if (live & ~FP) unh(2);
            int d = get(&i->d, w, T); if (i->s.kind == K_IMM) ands(T, d, i->s.v & 255, 0); else { int b = get(&i->s, w, 9); dpr(AND, 0, T, d, b, 0, 0); ands(T, T, 255, 0); }
            dpr(EOR, 0, T, T, T, 1, 4); dpr(EOR, 0, T, T, T, 1, 2); dpr(EOR, 0, T, T, T, 1, 1); shi(0, 1, T, T, 31); break;
        }
        int cz = live & (FC | FO), same = i->d.kind == K_REG && i->s.kind == K_REG && i->d.reg == i->s.reg;
        if (w == 32) {
            int d = get(&i->d, 32, T); if (d == SP) d = T;
            if (same) { cmpi(d, 0); break; }
            if (i->s.kind == K_IMM && !i->s.reloc) { if (cz) { ands(T, d, i->s.v, 0); cmpi(T, 0); } else ands(15, d, i->s.v, 1); break; }
            int b = get(&i->s, 32, 9); if (cz) { dpr(AND, 0, T, d, b, 0, 0); cmpi(T, 0); } else if (d < 8 && b < 8) h16(0x4200 | b << 3 | d); else dpr(AND, 1, 15, d, b, 0, 0);
            break;
        }
        if (i->s.kind == K_IMM && !cz && !(live & FS_) && i->d.kind == K_REG) {
            uint32_t m = i->s.v & (w == 8 ? 255 : 65535); int r = w == 8 ? RM[i->d.reg & 3] : RM[i->d.reg]; if (w == 8 && i->d.reg >= 4) m <<= 8; ands(15, r, m, 1); break;
        }
        int d = get(&i->d, w, T);
        if (same) { if (live & (FS_ | FO)) shi(0, 1, T, d, 32 - w); if (cz || !(live & (FS_ | FO))) cmpi(live & (FS_ | FO) ? T : d, 0); break; }
        if (i->s.kind == K_IMM) ands(T, d, i->s.v & (w == 8 ? 255 : 65535), 0); else { int b = get(&i->s, w, 9); dpr(AND, 0, T, d, b, 0, 0); }
        shi(0, 1, T, T, 32 - w); if (cz) cmpi(T, 0);
        } break;
    case O_MOV:
        if (i->d.kind == K_REG) {
            int d = RM[w == 8 ? i->d.reg & 3 : i->d.reg];
            if (w == 32) {
                if (i->s.kind == K_REG) { movr(d, RM[i->s.reg]); break; }
                if (d == SP) { get(&i->s, 32, IP); movr(SP, IP); break; }
                if (i->s.kind == K_IMM) { if (i->s.reloc) { lit(d, i->s.v); addrr(d, d, 11, 0); } else movi(d, i->s.v, safe); break; }
                mem(M_LDR, d, ea(&i->s, d == RM[i->s.base < 0 ? 0 : i->s.base] || (i->s.index >= 0 && d == RM[i->s.index]) || d > 7 ? T : d)); break;
            }
            int v = get(&i->s, w, T); put(&i->d, w, v, 0); break;
        }
        if (i->s.kind == K_REG && i->s.reg != ESP && !(w == 8 && i->s.reg >= 4)) { a = ea(&i->d, T); put(&i->d, w, RM[i->s.reg], &a); break; }
        a = ea(&i->d, IP);
        if (i->s.kind == K_IMM && !i->s.reloc) { movi(T, w == 8 ? i->s.v & 255 : w == 16 ? i->s.v & 65535 : i->s.v, safe); put(&i->d, w, T, &a); }
        else put(&i->d, w, get(&i->s, w, T), &a);
        break;
    case O_MOVZX: case O_MOVSX: {
        int d = RM[i->d.reg], sx = i->op == O_MOVSX, sw = i->srcw, t = w == 32 ? d : T;
        if (i->s.kind == K_MEM) mem(sx ? (sw == 8 ? M_LDRSB : M_LDRSH) : (sw == 8 ? M_LDRB : M_LDRH), t, ea(&i->s, T == t ? IP : T));
        else { int v; if (sw == 8 && i->s.reg >= 4) v = get(&i->s, 8, t); else v = RM[i->s.reg]; if (v == SP) { movr(T, SP); v = T; }
            if (t < 8 && v < 8) { h16((sx ? 0xB200 : 0xB280) | (sw == 8 ? 0x40 : 0) | v << 3 | t); W(t); } }
        if (w == 16) put(&i->d, 16, T, 0);
        } break;
    case O_LEA: {
        int d = RM[i->d.reg]; const opnd *s = &i->s;
        if (s->base == i->d.reg && s->index < 0 && !s->v) break;
        if (!s->reloc && s->base >= 0 && s->index < 0) { addi(d, RM[s->base], s->v, safe ? 0 : -1); break; }
        a = ea(s, d == SP || (s->base >= 0 && d == RM[s->base]) || (s->index >= 0 && d == RM[s->index]) ? T : d);
        int q = d == SP ? IP : d;
        if (a.rm >= 0) { if (!a.sh && safe && q < 8 && a.rn < 8 && a.rm < 8) { h16(0x1800 | a.rm << 6 | a.rn << 3 | q); W(q); } else if (a.rn == SP || a.rm != q || a.sh) addrr(q, a.rn, a.rm, a.sh); else addrr(q, q, a.rn, 0); }
        else addi(q, a.rn, (uint32_t)a.off, safe ? 0 : -1);
        if (d == SP) movr(SP, IP);
        } break;
    case O_PUSH: {
        if (i->d.kind == K_IMM && !i->d.reloc) { movi(T, i->d.v, safe); push1(T); break; }
        push1(get(&i->d, 32, i->d.kind == K_REG ? IP : T)); } break;
    case O_POP:
        if (i->d.kind == K_REG) { if (i->d.reg == ESP) { mem(M_LDR, IP, (am){SP, -1, 0, 0}); movr(SP, IP); } else h16(0xBC00 | 1 << RM[i->d.reg]); }
        else { h16(0xBC00 | 1 << T); W(T); a = ea(&i->d, IP); mem(M_STR, T, a); }
        break;
    case O_INC: case O_DEC: {
        uint32_t k = i->op == O_INC ? 1 : ~0u; if (live & FC) unh(4);
        if (i->d.kind == K_REG && w == 32) { int d = RM[i->d.reg]; addi(d, d, k, live ? 1 : 0); break; }
        if (i->d.kind == K_MEM) a = ea(&i->d, IP);
        int v = T; if (i->d.kind == K_MEM) mem(w == 8 ? M_LDRB : w == 16 ? M_LDRH : M_LDR, T, a); else v = get(&i->d, w, T);
        if (w == 32) addi(T, v, k, live ? 1 : 0);
        else if (live) { shi(0, 0, T, v, 32 - w); dpi(k == 1 ? ADD : SUB, 1, T, T, 1u << (32 - w)); shi(1, 0, T, T, 32 - w); } else addi(T, v, k, 0);
        put(&i->d, w, T, &a);
        } break;
    case O_NEG: case O_NOT: {
        if (i->d.kind == K_REG && w == 32) { int d = RM[i->d.reg];
            if (i->op == O_NEG) { h16(0x4240 | d << 3 | d); W(d); } else if (safe) { h16(0x43C0 | d << 3 | d); W(d); } else dpr(3, 0, d, 15, d, 0, 0);
            break; }
        int v = T; if (i->d.kind == K_MEM) { a = ea(&i->d, IP); mem(w == 8 ? M_LDRB : w == 16 ? M_LDRH : M_LDR, T, a); } else v = get(&i->d, w, T);
        if (i->op == O_NOT) dpr(3, 0, T, 15, v, 0, 0); else if (w == 32) { h16(0x4240 | T << 3 | T); W(T); } else { shi(0, 0, T, v, 32 - w); h16(0x4240 | T << 3 | T); W(T); shi(1, 0, T, T, 32 - w); }
        put(&i->d, w, T, &a);
        } break;
    case O_SHIFT: {
        static const uint8_t TY[8] = {3, 3, 0, 0, 0, 1, 0, 2}; int ty = TY[i->sub], rol = i->sub == SROL, v, d;
        if (i->d.kind == K_MEM) { a = ea(&i->d, IP); mem(M_LDR, T, a); v = d = T; } else v = d = RM[i->d.reg];
        if (i->s.kind == K_IMM) { int k = i->s.v & 31; if (rol) k = (32 - k) & 31; if (!k) break; shi(ty, live || safe, d, v, k); }
        else { int k = d == T ? 9 : T; if (live) unh(18);
            if (rol) dpi(RSB, 0, k, RM[ECX], 0); 
            dpi(AND, 0, k, rol ? k : RM[ECX], 31); h32(0xFA00 | ty << 5 | (live ? 16 : 0) | v, 0xF000 | d << 8 | k); W(d); }
        if (live & FO) { if (live & FC) unh(1); cmpi(d, 0); }
        if (i->d.kind == K_MEM) mem(M_STR, T, a);
        } break;
    case O_IMUL2: {
        int d = RM[i->d.reg], v, k;
        if (live) {  /* desbordamiento: el producto de 64 bits no cabe en 32 */
            v = get(i->t.kind == K_IMM ? &i->s : &i->d, 32, 9); if (i->t.kind == K_IMM) { movi(T, i->t.v, 0); k = T; } else k = get(&i->s, 32, T);
            h32(0xFB80 | v, 8 << 12 | 9 << 8 | k); dpr(SUB, 1, 15, 9, 8, 2, 31); movr(d, 8); break;
        }
        if (i->t.kind == K_IMM) {
            uint32_t m = i->t.v; v = get(&i->s, 32, 9);
            if (m && !(m & (m - 1))) { int z = __builtin_ctz(m); if (z) shi(0, safe, d, v, z); else movr(d, v); break; }
            if (m > 1 && !((m - 1) & (m - 2)) ) { dpr(ADD, 0, d, v, v, 0, __builtin_ctz(m - 1)); break; }
            movi(T, m, safe); k = T;
        } else { v = d; k = get(&i->s, 32, T); }
        if (safe && d < 8 && k < 8 && v == d) h16(0x4340 | k << 3 | d); else h32(0xFB00 | v, 0xF000 | d << 8 | k);
        W(d);
        } break;
    case O_MUL1: case O_IMUL1: { int v = get(&i->d, 32, T); h32((i->op == O_MUL1 ? 0xFBA0 : 0xFB80) | 0, 0 << 12 | 1 << 8 | v); if (live) { if (i->op == O_MUL1) cmpi(1, 0); else dpr(SUB, 1, 15, 1, 0, 2, 31); } } break;
    case O_CDQ: shi(2, safe, 1, 0, 31); break;
    case O_CWDE: h16(0xB200); break;
    case O_XCHG: {
        if (i->d.kind == K_MEM) { a = ea(&i->d, IP); int r = RM[i->s.reg]; mem(M_LDR, T, a); mem(M_STR, r, a); movr(r, T); break; }
        movr(T, RM[i->d.reg]); movr(RM[i->d.reg], RM[i->s.reg]); movr(RM[i->s.reg], T); } break;
    case O_LEAVE: movr(SP, 7); h16(0xBC80); break;
    case O_CALL: {
        if (i->target == 0x552db58u) break;  /* __security_check_cookie: solo compara */
        uint32_t e = ext_of(i->target, 1); if (e) ext(e, 1); else { unh(16); trap(i->target); } S.k3 = 0; } break;
    case O_CALLI: { int v = get(&i->d, 32, T); movr(T, v); bl_help(H_ICALL); S.k3 = 0; } break;
    case O_JMP: { int32_t t = idx(i->target); if (t >= 0) bcc(AL, (uint32_t)t); else if (inrange(i->target)) { unh(8); trap(i->target); } else tail(i->target, AL); } break;
    case O_JMPI: {
        for (uint32_t k = 0; k < S.nsw; k++) if (S.sw[k].a == i->a) {
            if (S.sw[k].n > 60) flush_pool(1);
            item *q = mkitem(I_ADR, 4); q->size = 4; q->reg = IP; q->a = 0x10000 | k;
            mem(M_LDR, T, (am){IP, RM[i->d.index], 2, 0}); addrr(T, T, IP, 0); h16(0x4718);
            q = mkitem(I_SWT, 4 * S.sw[k].n + 2); q->a = k; q->size = 4 * S.sw[k].n; S.r->narm--; goto swend;
        }
        { int v = get(&i->d, 32, T); movr(T, v); poplr(); ext(X_HELP | H_ICALL, 0); }
        swend:; } break;
    case O_JCC: {
        int32_t t = idx(i->target);
        if (i->sub == 16) { if (t < 0) { unh(8); break; } if (safe) { cmpi(RM[ECX], 0); bcc(0, (uint32_t)t); } else { h16(0xB90A); bcc(AL, (uint32_t)t); S.it[S.nit - 1].cond = 15; } break; }  /* con indicadores vivos: cbnz r2 por encima de un b.w */
        int k = cond(i->sub, S.kin[n], c); if (!k) { trap(i->a); break; }
        if (t < 0) { if (inrange(i->target) || k != 1) { unh(8); trap(i->target); } else tail(i->target, c[0]); break; }
        if (k == -1) { bcc(6, n + 1); bcc(1, (uint32_t)t); }
        else for (int j = 0; j < k; j++) bcc(c[j], (uint32_t)t);
        } break;
    case O_RET: { uint32_t k = i->s.v; if (!k) h16(0xBD00); else if (k + 4 < 256) { h32(0xF85D, 0xEB00 | (k + 4)); h16(0x4770); } else { poplr(); addi(SP, SP, k, 0); h16(0x4770); } } break;
    case O_SETCC: {
        int k = cond(i->sub, S.kin[n], c); if (!k) { trap(i->a); break; }
        if (i->d.kind == K_MEM) a = ea(&i->d, IP);
        if (k == 1) { h16(0xBF00 | c[0] << 4 | ((c[0] & 1) ? 4 : 12)); h16(0x2301); h16(0x2300); }  /* ite c; mov r3,#1; mov r3,#0 */
        else { int e = k == -1; movi(T, (uint32_t)e, 0); h16(0xBF08); h16(0x2300 | !e); h16(0xBF68); h16(0x2300 | !e); }  /* it eq / it vs */
        S.k3 = 0; put(&i->d, 8, T, &a);
        } break;
    case O_CMOV: {
        int k = cond(i->sub, S.kin[n], c); if (!k) { trap(i->a); break; }
        if (k == -1) { unh(10); break; }
        int v = get(&i->s, 32, T); for (int j = 0; j < k; j++) { h16(0xBF08 | c[j] << 4); movr(RM[i->d.reg], v); }
        } break;
    case O_SHXD: {
        int d = RM[i->d.reg], s = RM[i->s.reg], k = i->imm8 & 31;
        if (!i->sub) { shi(0, safe, d, d, k); dpr(ORR, live != 0, d, d, s, 1, 32 - k); } else { shi(1, safe, d, d, k); dpr(ORR, live != 0, d, d, s, 0, 32 - k); }
        if (live) unh(18);
        } break;
    case O_BT: {
        if (i->s.kind == K_IMM) { int v = get(&i->d, 32, T), k = i->s.v & 31; if (k < 31) shi(1, 1, T, v, k + 1); else shi(0, 1, T, v, 1); }
        else { int v = RM[i->d.reg]; dpi(AND, 0, T, RM[i->s.reg], 31); addi(T, T, 1, -1); h32(0xFA30 | v, 0xF000 | T << 8 | T); W(T); }
        } break;
    case O_INT3: trap(i->a); break;

    case O_MOVSD: case O_MOVSS: {
        int dbl = i->op == O_MOVSD, x = i->d.reg, q = dbl ? DN(x) : 4 * x;
        if (i->s.kind == K_XMM) { int d = x, s = i->s.reg; if (i->store) { d = s; s = x; } if (dbl) VMOVD(DN(d), DN(s)); else VMOVS(4 * d, 4 * s); break; }
        if (!i->store && S.packed && !dbl) vzero(DN(x), 1);
        vmem(!i->store, dbl, q, &i->s); if (!i->store && S.packed && dbl) vzero(DN(x) + 1, 0);
        } break;
    case O_MOVAPS: {
        int d = DN(i->d.reg); if (i->s.kind == K_MEM) { vld1(!i->store, d, &i->s); break; }
        int s = DN(i->s.reg); if (i->store) { int t = s; s = d; d = t; } if (s != d) neon(0xEF200110, 1, d, s, s);
        } break;
    case O_MOVLP: case O_MOVHP: vmem(!i->store, 1, DN(i->d.reg) + (i->op == O_MOVHP), &i->s); break;
    case O_MOVQ:
        if (i->s.kind == K_XMM) { int d = i->d.reg, s = i->s.reg; if (i->store) { d = i->s.reg; s = i->d.reg; } if (d != s) VMOVD(DN(d), DN(s)); if (S.packed) vzero(DN(d) + 1, 0); break; }
        vmem(!i->store, 1, DN(i->d.reg), &i->s); if (!i->store && S.packed) vzero(DN(i->d.reg) + 1, 0); break;
    case O_MOVD: {
        int s = 4 * i->d.reg;
        if (i->s.kind == K_MEM) { if (!i->store) vzero(DN(i->d.reg), S.packed); vmem(!i->store, 0, s, &i->s); break; }  /* los bits 32-63 siempre a cero: movd + movq + fild (entero sin signo a double) */
        int r = get(&i->s, 32, T); if (!i->store) vzero(DN(i->d.reg), S.packed);
        h32((i->store ? 0xEE10 : 0xEE00) | s >> 1, r << 12 | 0xA10); if (i->store) W(r);
        } break;
    case O_ARITH: {
        static const uint32_t OP[4] = {0xEE300000, 0xEE300040, 0xEE200000, 0xEE800000}; static const uint32_t NS[3] = {0xEF000D00, 0xEF200D00, 0xFF000D10};
        int x = i->d.reg;
        if (w == 64) { int s = xsrcd(&i->s); v3(OP[i->sub], 1, DN(x), DN(x), s); break; }
        if (i->s.kind == K_XMM) { v3(OP[i->sub], 0, 4 * x, 4 * x, 4 * i->s.reg); break; }
        /* sin registros s libres: el operando de memoria se suma en d17 y vuelve al carril bajo */
        (void)NS; 
        { int y = (x + 1) & 7; VMOVD(17, DN(y)); vmem(1, 0, 4 * y, &i->s); v3(OP[i->sub], 0, 4 * x, 4 * x, 4 * y); VMOVD(DN(y), 17); }
        } break;
    case O_PARITH: {
        static const uint32_t OP[4] = {0xEE300000, 0xEE300040, 0xEE200000, 0xEE800000}; static const uint32_t NS[3] = {0xEF000D00, 0xEF200D00, 0xFF000D10};
        int d = DN(i->d.reg), s = xsrcq(&i->s);
        if (w == 32) neon(NS[i->sub], 1, d, d, s); else { if (s == d) { v3(OP[i->sub], 1, d, d, d); v3(OP[i->sub], 1, d + 1, d + 1, d + 1); } else { v3(OP[i->sub], 1, d, d, s); v3(OP[i->sub], 1, d + 1, d + 1, s + 1); } }
        } break;
    case O_UCOM: {
        int x = i->d.reg;
        if (w == 64) { int s = xsrcd(&i->s); vcv(0xEEB40B40, DN(x), 1, s, 1); }
        else if (i->s.kind == K_XMM) vcv(0xEEB40A40, 4 * x, 0, 4 * i->s.reg, 0);
        else { int y = (x + 1) & 7; VMOVD(17, DN(y)); vmem(1, 0, 4 * y, &i->s); vcv(0xEEB40A40, 4 * x, 0, 4 * y, 0); VMOVD(DN(y), 17); }
        h32(0xEEF1, 0xFA10);
        } break;
    case O_LOGIC: {
        int d = DN(i->d.reg);
        if (i->s.kind == K_XMM && i->s.reg == i->d.reg) { if (i->sub == 0 || i->sub == 2) vzero(d, 1); break; }
        int s = xsrcq(&i->s);
        if (i->sub == 2) neon(0xEF100110, 1, d, s, d); else neon(i->sub == 0 ? 0xFF000110 : i->sub == 1 ? 0xEF000110 : 0xEF200110, 1, d, d, s);
        } break;
    case O_CVTSI: { int x = i->d.reg, r = get(&i->s, 32, T); h32(0xEE00 | (4 * x) >> 1, r << 12 | 0xA10); if (w == 64) vcv(0xEEB80BC0, DN(x), 1, 4 * x, 0); else vcv(0xEEB80AC0, 4 * x, 0, 4 * x, 0); } break;
    case O_CVTTS: {
        if (live) h32(0xF3EF, 0x8800);  /* mrs r8; en r9 no: lo pisa el salto intermedio a la rutina de ayuda */
        if (w == 64) { int s = xsrcd(&i->s); if (s != 16) VMOVD(16, s); }
        else { if (i->s.kind == K_XMM) vcv(0xEEB70AC0, 16, 1, 4 * i->s.reg, 0); else { VMOVD(17, 0); vmem(1, 0, 0, &i->s); vcv(0xEEB70AC0, 16, 1, 0, 0); VMOVD(0, 17); } }
        bl_help(H_CVTT); S.k3 = 0; if (live) h32(0xF388, 0x8800); movr(RM[i->d.reg], T);
        } break;
    case O_CVTFF: {
        int x = i->d.reg;
        if (w == 64) { int s = xsrcd(&i->s); vcv(0xEEB70BC0, 4 * x, 0, s, 1); }
        else if (i->s.kind == K_XMM) vcv(0xEEB70AC0, DN(x), 1, 4 * i->s.reg, 0); else { vmem(1, 0, 4 * x, &i->s); vcv(0xEEB70AC0, DN(x), 1, 4 * x, 0); }
        } break;
    case O_CVTPP: {
        int x = i->d.reg;
        if (w == 32) { int s; if (i->s.kind == K_XMM) s = 4 * i->s.reg; else { vmem(1, 1, DN(x), &i->s); s = 4 * x; } vcv(0xEEB70AC0, DN(x) + 1, 1, s + 1, 0); vcv(0xEEB70AC0, DN(x), 1, s, 0); }
        else { int s = xsrcq(&i->s); vcv(0xEEB70BC0, 4 * x, 0, s, 1); vcv(0xEEB70BC0, 4 * x + 1, 0, s + 1, 1); vzero(DN(x) + 1, 0); }
        } break;
    case O_CVTDQ2PS: { int s = xsrcq(&i->s), d = DN(i->d.reg); h32(0xFFBB | (d >> 4) << 6, (d & 15) << 12 | 0x0640 | (s >> 4) << 5 | (s & 15)); } break;
    case O_CVTDQ2PD: {
        int x = i->d.reg, s; if (i->s.kind == K_XMM) s = 4 * i->s.reg; else { vmem(1, 1, DN(x), &i->s); s = 4 * x; }
        vcv(0xEEB80BC0, DN(x) + 1, 1, s + 1, 0); vcv(0xEEB80BC0, DN(x), 1, s, 0); } break;
    case O_UNPLDQ: {  /* {a0, b0, a1, b1}: vtrn.32 d, d16 */
        int d = DN(i->d.reg); if (i->s.kind == K_XMM) VMOVD(16, DN(i->s.reg)); else xsrcd(&i->s);
        h32(0xFFBA, (d & 15) << 12 | 0x0080 | 1 << 5 | 0); VMOVD(d + 1, 16); } break;
    case O_UNPLQDQ: { int d = DN(i->d.reg); if (i->s.kind == K_XMM) VMOVD(d + 1, DN(i->s.reg)); else vmem(1, 1, d + 1, &i->s); } break;
    case O_PSHUFD: {
        int d = DN(i->d.reg), s = xsrcq(&i->s), k = i->imm8;
        if (k == 0) { h32(0xFFB4 | (d >> 4) << 6, (d & 15) << 12 | 0x0C40 | (s >> 4) << 5 | (s & 15)); break; }
        if (k == 0xE4) { neon(0xEF200110, 1, d, s, s); break; }
        /* con vtbl: los indices en d18, d19 */
        if (s != 16) neon(0xEF200110, 1, 16, s, s);
        for (int h = 0; h < 2; h++) { uint32_t v[2]; for (int j = 0; j < 2; j++) { uint32_t z = 4 * (k >> (4 * h + 2 * j) & 3); v[j] = z * 0x01010101u + 0x03020100u; }
            movi(T, v[0], 0); movi(9, v[1], 0); h32(0xEC40 | 9, T << 12 | 0xB10 | 1 << 5 | 2); h32(0xFFB0 | 0, (d + h) << 12 | 0x0900 | 1 << 7 | 1 << 5 | 2); }
        } break;
    case O_FLD: case O_FSTP: { int st = i->op == O_FSTP;
        if (st) { a = ea(&i->d, T); if (a.rm >= 0) dpr(ADD, 0, T, a.rn, a.rm, 0, a.sh); else if (a.rn != T || a.off) addi(T, a.rn, (uint32_t)a.off, -1); bl_help(w == 64 ? H_FSTP64 : H_FSTP32); }
        else { a = ea(&i->d, T); if (a.rm >= 0) dpr(ADD, 0, T, a.rn, a.rm, 0, a.sh); else if (a.rn != T || a.off) addi(T, a.rn, (uint32_t)a.off, -1); bl_help(w == 64 ? H_FLD64 : H_FLD32); }
        S.k3 = 0; } break;
    default: unh(12); trap(i->a);
    }
}

uint32_t x86_of(uint32_t off) {  /* para el banco: instruccion x86 a la que pertenece el codigo ARM de `off` */
    uint32_t a = 0, b = S.n; while (b - a > 1) { uint32_t m = (a + b) / 2; if (2 * S.lpos[m] + S.ia[S.litem[m]] <= off) a = m; else b = m; }
    return a;
}
const x86ins *x86_ins(uint32_t k) { return k < S.n ? &S.in[k] : 0; }

/* ---- recorrido de la funcion ---- */
static int isrel(void *ctx, uint32_t va) { const gctx *g = ctx; uint32_t o = va - g->text_lo; return va < g->text_hi && (g->relbits[o >> 3] >> (o & 7) & 1); }
static void swtable(const x86ins *i, const x86ins *prev, int np) {
    uint32_t n = 0, k = 0, t = i->d.v; int known = 0;
    for (int j = np - 1; j >= 0 && j >= np - 5; j--) if (prev[j].op == O_ALU && prev[j].d.kind == K_REG && prev[j].d.reg == i->d.index && prev[j].s.kind == K_IMM && (prev[j].sub == ACMP || prev[j].sub == AAND)) { n = prev[j].s.v + 1; known = 1; break; }
    GROW(S.sw, S.nsw, S.swcap, 1); S.sw[S.nsw].a = i->a; S.sw[S.nsw].first = S.ncs;
    while ((!known || k < n) && k < 4096) {
        uint32_t v; if (S.g->rd32(t + 4 * k, &v)) break;
        if (!inrange(v)) { if (!(known && v >= S.g->text_lo && v < S.g->text_hi && S.g->func_at(v) >= 0)) break; }
        GROW(S.cs, S.ncs, S.cscap, 1); S.cs[S.ncs++] = v; k++;
    }
    S.sw[S.nsw].n = k; if (!k) unh(13); S.nsw++;
}
static int cmpins(const void *a, const void *b) { uint32_t x = ((const x86ins *)a)->a, y = ((const x86ins *)b)->a; return x < y ? -1 : x > y; }
static uint32_t *WL; static uint32_t nwl, wlcap;

static void decode_all(void) {
    uint32_t sz = S.hi - S.lo; if (sz + 1 > S.mapcap) { S.mapcap = (sz + 1) * 2; S.map = x_realloc(S.map, 4 * (size_t)S.mapcap); }
    memset(S.map, 0, 4 * (size_t)(sz + 1)); S.n = S.nsw = S.ncs = S.ndt = S.dtout = 0; nwl = 0;
#define PUSHW(x) do { if (inrange(x) && !S.map[(x) - S.lo]) { GROW(WL, nwl, wlcap, 1); WL[nwl++] = (x); } } while (0)
    PUSHW(S.lo);
    while (nwl) {
        uint32_t a = WL[--nwl]; uint32_t r0 = S.n;
        while (inrange(a) && !S.map[a - S.lo]) {
            GROW(S.in, S.n, S.cap, 1); x86ins *i = &S.in[S.n];
            uint32_t o = S.g->text_off + (a - S.g->text_lo);
            if (!x86_decode(S.g->file + o, a, S.g->text_hi - a, isrel, (void *)S.g, i)) { memset(i, 0, sizeof *i); i->a = a; i->len = 1; i->op = O_INT3; unh(12); }
            S.map[a - S.lo] = 1; S.n++; a += i->len;
            if (i->op == O_JCC) PUSHW(i->target);
            if (i->op == O_JMP) { PUSHW(i->target); break; }
            if (i->op == O_JMPI) { if (i->d.kind == K_MEM && i->d.base < 0 && i->d.index >= 0 && i->d.scale == 2 && i->d.reloc) { uint32_t f = S.ncs; swtable(i, S.in + r0, (int)(S.n - 1 - r0)); for (uint32_t k = f; k < S.ncs; k++) PUSHW(S.cs[k]); } break; }
            if (i->op == O_RET || i->op == O_INT3) break;
        }
    }
    qsort(S.in, S.n, sizeof *S.in, cmpins);
    for (uint32_t k = 0; k < S.n; k++) S.map[S.in[k].a - S.lo] = (int32_t)k + 1;
}
static int falls(uint32_t k) { int o = S.in[k].op; return !(o == O_JMP || o == O_JMPI || o == O_RET || o == O_INT3); }
int x86_todo;  /* banco: no quitar las escrituras muertas (numeros de linea) */
static uint8_t *S_vivos;  /* indicadores que cada instruccion espera al entrar (analyze) */
static int nextof(uint32_t k) { return falls(k) && k + 1 < S.n && S.in[k + 1].a == S.in[k].a + S.in[k].len ? (int)k + 1 : -1; }

static void analyze(void) {
    static uint32_t cap; if (S.n + 1 > cap) { cap = (S.n + 1) * 2; S.fl = x_realloc(S.fl, cap); S.kin = x_realloc(S.kin, cap); S.tgt = x_realloc(S.tgt, cap); S.skip = x_realloc(S.skip, cap);
        S.lpos = x_realloc(S.lpos, 4 * (size_t)cap); S.litem = x_realloc(S.litem, 4 * (size_t)cap); }
    memset(S.tgt, 0, S.n + 1); memset(S.skip, 0, S.n + 1); memset(S.fl, 0, S.n + 1); memset(S.kin, 0, S.n + 1); S.packed = 0;
    for (uint32_t k = 0; k < S.n; k++) {
        x86ins *i = &S.in[k]; int32_t t;
        if ((i->op == O_JCC || i->op == O_JMP) && (t = idx(i->target)) >= 0) S.tgt[t] = 1;
        if (k && nextof(k - 1) < 0) S.tgt[k] = 1;
        if (i->op == O_MOVAPS && i->store) S.packed = 1;
        if (i->op == O_PARITH || i->op == O_MOVHP || i->op == O_CVTPP || i->op == O_CVTDQ2PS || i->op == O_PSHUFD || (i->op == O_SLOW && i->map)) S.packed = 1;
        /* ucomisd...; lahf; test ah, 0x44; jp/jnp: igualdad de clang */
        if (i->op == O_LAHF && k + 1 < S.n && S.in[k + 1].op == O_TEST && S.in[k + 1].w == 8 && S.in[k + 1].d.kind == K_REG && S.in[k + 1].d.reg == 4 &&
            S.in[k + 1].s.kind == K_IMM && S.in[k + 1].s.v == 0x44) { S.skip[k] = 1; S.skip[k + 1] = 2; }
    }
    for (uint32_t k = 0; k < S.ncs; k++) { int32_t t = idx(S.cs[k]); if (t >= 0) S.tgt[t] = 1; }
    /* escrituras que nadie lee: estado de excepciones y numero de linea (como deadslots() de x86c.py) */
    struct { int base; uint32_t off; int ln, ok; } ds[8]; int nds = 0; int lb[8]; uint32_t lo[8]; for (int k = 0; k < 8; k++) lb[k] = -1;
    for (uint32_t k = 0; k < S.n && k < 400; k++) {
        x86ins *i = &S.in[k];
        if (i->op == O_LEA && (i->s.base == EBP || i->s.base == ESI || i->s.base == ESP) && i->s.index < 0 && !i->s.reloc && i->s.v) { lb[i->d.reg] = i->s.base; lo[i->d.reg] = i->s.v; continue; }
        if (i->op == O_MOV && i->w == 32 && i->d.kind == K_MEM && i->d.base < 0 && i->d.index < 0 && i->s.kind == K_REG && ((i->d.fs && !i->d.v) || (i->d.reloc && i->d.v == 0x604a560u))) {
            if (lb[i->s.reg] >= 0 && lb[i->s.reg] != ESP && nds < 8) { ds[nds].base = lb[i->s.reg]; ds[nds].off = lo[i->s.reg] + 8; ds[nds].ln = !i->d.fs; ds[nds].ok = 1; nds++; }
            continue;
        }
        if (i->d.kind == K_REG && i->w == 32 && i->op != O_TEST && !(i->op == O_ALU && i->sub == ACMP) && i->op != O_PUSH) lb[i->d.reg] = -1;
        if (i->op == O_CALL || i->op == O_CALLI) lb[EAX] = lb[ECX] = lb[EDX] = -1;
    }
    if (x86_todo) nds = 0;
    for (int z = 0; z < nds; z++) {
        for (uint32_t k = 0; k < S.n; k++) { x86ins *i = &S.in[k]; const opnd *o[2] = {&i->d, &i->s};
            for (int j = 0; j < 2; j++) if (o[j]->kind == K_MEM && o[j]->base == ds[z].base && o[j]->v == ds[z].off && !o[j]->fs && !(j == 0 && i->op == O_MOV && i->s.kind == K_IMM && o[j]->index < 0)) ds[z].ok = 0; }
        int first = ds[z].ln; if (!ds[z].ok) continue;
        for (uint32_t k = 0; k < S.n; k++) { x86ins *i = &S.in[k]; if (i->op == O_MOV && i->d.kind == K_MEM && i->d.base == ds[z].base && i->d.v == ds[z].off) { if (first) first = 0; else S.skip[k] = 1; } }
    }
    /* indicadores vivos (hacia atras) y su clase (hacia delante) */
    uint8_t *in = x_realloc(0, S.n + 1); memset(in, 0, S.n + 1); int ch = 1;
    while (ch) { ch = 0;
        for (uint32_t k = S.n; k-- > 0;) {
            x86ins *i = &S.in[k]; int o = 0, u = 0, d = 0, nx = nextof(k); if (nx >= 0) o |= in[nx];
            if (i->op == O_JCC || i->op == O_JMP) { int32_t t = idx(i->target); if (t >= 0) o |= in[t]; }
            if (S.skip[k] != 1) flagsets(i, &u, &d);
            if (S.skip[k] == 2) { u = FALL; d = FALL; }
            S.fl[k] = (uint8_t)o; int v = u | (o & ~d); if (v != in[k]) { in[k] = (uint8_t)v; ch = 1; }
        } }
    ch = 1;
    while (ch) { ch = 0;
        for (uint32_t k = 0; k < S.n; k++) {
            x86ins *i = &S.in[k]; int u = 0, d = 0; if (S.skip[k] != 1) flagsets(i, &u, &d);
            int o = d ? kindof(i, S.fl[k]) : S.kin[k]; if (S.skip[k] == 2) o = KFPE;
            if ((i->op == O_INC || i->op == O_DEC) && (S.fl[k] & FC)) o = S.kin[k];
            int nx = nextof(k); if (nx >= 0 && (in[nx] && (S.kin[nx] | o) != S.kin[nx])) { S.kin[nx] |= (uint8_t)o; ch = 1; }
            if (i->op == O_JCC || i->op == O_JMP) { int32_t t = idx(i->target); if (t >= 0 && in[t] && (S.kin[t] | o) != S.kin[t]) { S.kin[t] |= (uint8_t)o; ch = 1; } }
        } }
    free(S_vivos); S_vivos = in;
}

/* para el banco: desplazamiento de la instruccion k si es principio de bloque y no espera indicadores; si no, 0 */
static uint32_t lab(uint32_t k);
uint32_t x86_bloque(uint32_t k) { return k && S.tgt[k] && !S_vivos[k] && !S.skip[k] ? lab(k) : 0; }
static uint32_t lab(uint32_t k) { return 2 * S.lpos[k] + S.ia[S.litem[k]]; }  /* direccion de la instruccion x86 k */
static uint32_t ipos(uint32_t j) { return 2 * S.it[j].pos + S.ia[j]; }

int translate(const gctx *g, uint32_t lo, uint32_t hi, int gml, tresult *r) {
    memset(r, 0, sizeof *r); S.g = g; S.r = r; S.lo = lo; S.hi = hi; S.gml = gml;
    for (uint32_t k = 0; k < S.npl; k++) { free(S.pl[k].v); S.pl[k].v = 0; }
    for (uint32_t k = 0; k < S.npl; k++) S.pl[k].cap = 0;
    S.nc = S.nit = S.npl = 0; S.est = 0; S.open = -1; S.k3 = 0; S.cur = 0;
    decode_all(); analyze(); r->nins = S.n;
    h16(0xB500);
    for (uint32_t k = 0; k < S.n; k++) {
        S.cur = k; if (S.tgt[k]) S.k3 = 0;
        S.lpos[k] = S.nc; S.litem[k] = S.nit;
        uint32_t e0 = S.est;
        if (!S.skip[k]) emit1(k);
        r->bytes_op[S.in[k].op & 63] += S.est - e0; r->n_op[S.in[k].op & 63]++;
        if (falls(k) && nextof(k) < 0) { uint32_t nx = S.in[k].a + S.in[k].len; int32_t t = idx(nx); if (t >= 0) bcc(AL, (uint32_t)t); else if (ext_of(nx, 0)) tail(nx, AL); else { unh(15); trap(nx); } }
        if (nextof(k) < 0) flush_data();
        if (S.open >= 0) { uint32_t d = S.est - S.pl[S.open].est; if (nextof(k) < 0 && d > 500) flush_pool(0); else if (d > 3300) flush_pool(1); }
    }
    S.lpos[S.n] = S.nc; S.litem[S.n] = S.nit; flush_pool(0);
    flush_data();
    if (S.nit + 1 > S.iacap) { S.iacap = (S.nit + 1) * 2; S.ia = x_realloc(S.ia, 4 * (size_t)S.iacap); }
    /* tamanos: se empieza por lo corto y se alarga hasta que cuadra */
    for (int ch = 1; ch;) {
        ch = 0; uint32_t s = 0;
        for (uint32_t j = 0; j < S.nit; j++) { item *i = &S.it[j]; S.ia[j] = s;
            if (i->type == I_POOL) { uint32_t n = 4 * S.pl[i->a].n, a = 2 * i->pos + s, b = i->b ? (n + 4 < 2000 ? 2 : 4) : 0; i->size = b + ((a + b) & 2) + n; }
            if (i->type == I_SWT) i->size = 4 * S.sw[i->a].n + ((2 * i->pos + s) & 2);
            s += i->size; }
        S.ia[S.nit] = s;
        for (uint32_t j = 0; j < S.nit; j++) { item *i = &S.it[j]; uint32_t a = ipos(j), z = i->size;
            if (i->type == I_BCC) { int32_t d = (int32_t)(lab(i->a) - (a + 4)); if (z < 4 && (d < -256 || d > 254)) z = 4; if (z < 6 && (d < -1048576 || d > 1048574)) z = 6; }
            else if (i->type == I_B && i->cond == 15) z = 4;
            else if (i->type == I_B) { int32_t d = (int32_t)(lab(i->a) - (a + 4)); if (z < 4 && (d < -2048 || d > 2046)) z = 4; }
            else if (i->type == I_LIT && z < 4) { pool *q = &S.pl[i->a]; uint32_t e = ipos(q->item) + S.it[q->item].size - 4 * q->n + 4 * i->b; int32_t d = (int32_t)(e - ((a + 4) & ~3u)); if (d < 0 || d > 1020) z = 4; }
            if (z != i->size) { i->size = z; ch = 1; } }
    }
    uint32_t len = 2 * S.nc + S.ia[S.nit]; if (len + 8 > S.outcap) { S.outcap = (len + 8) * 2; S.out = x_realloc(S.out, S.outcap); }
    uint8_t *o = S.out; uint32_t p = 0, c = 0; r->nfx = 0;
#define O16(x) do { uint32_t x_ = (x); o[p] = (uint8_t)x_; o[p + 1] = (uint8_t)(x_ >> 8); p += 2; } while (0)
#define O32(x) do { uint32_t y_ = (x); O16(y_); O16(y_ >> 16); } while (0)
    for (uint32_t j = 0; j <= S.nit; j++) {
        uint32_t e = j < S.nit ? S.it[j].pos : S.nc; memcpy(o + p, S.c + c, 2 * (size_t)(e - c)); p += 2 * (e - c); c = e; if (j == S.nit) break;
        item *i = &S.it[j]; uint32_t a = p;
        switch (i->type) {
        case I_BCC: { int32_t d = (int32_t)(lab(i->a) - (a + 4)); uint32_t u = (uint32_t)d >> 1;
            if (i->size == 2) O16(0xD000 | i->cond << 8 | (u & 255));
            else if (i->size == 4) { O16(0xF000 | (d < 0) << 10 | i->cond << 6 | (u >> 11 & 63)); O16(0x8000 | (u >> 17 & 1) << 13 | (u >> 18 & 1) << 11 | (u & 0x7ff)); }
            else { O16(0xD000 | (i->cond ^ 1) << 8 | 1); d -= 2; goto bw; }
            } break;
        case I_B: { int32_t d = (int32_t)(lab(i->a) - (a + 4)); if (i->size == 2) { O16(0xE000 | ((uint32_t)d >> 1 & 0x7ff)); break; } 
            { bw:; uint32_t s = d < 0, u = (uint32_t)d >> 1, j1 = !((u >> 22 & 1) ^ s), j2 = !((u >> 21 & 1) ^ s); O16(0xF000 | s << 10 | (u >> 11 & 0x3ff)); O16(0x9000 | j1 << 13 | j2 << 11 | (u & 0x7ff)); } } break;
        case I_EXT: GROW(S.fx, r->nfx, S.fxcap, 1); S.fx[r->nfx].off = p; S.fx[r->nfx++].ext = i->a; O16(0xF000); O16(i->b ? 0xD000 : 0x9000); break;
        case I_LIT: { pool *q = &S.pl[i->a]; uint32_t t = ipos(q->item) + S.it[q->item].size - 4 * q->n + 4 * i->b; int32_t d = (int32_t)(t - ((a + 4) & ~3u)); if (d > 4095 || d < -4095) unh(9);
            if (i->size == 2) O16(0x4800 | i->reg << 8 | d >> 2); else { O16(d >= 0 ? 0xF8DF : 0xF85F); O16(i->reg << 12 | (d < 0 ? -d : d)); } } break;
        case I_POOL: { pool *q = &S.pl[i->a]; uint32_t n = 4 * q->n; if (i->b) { int32_t d = (int32_t)(i->size - 4) >> 1; if (n + 4 < 2000) O16(0xE000 | (d & 0x7ff)); else { O16(0xF000 | d >> 11); O16(0xB800 | (d & 0x7ff)); } }
            if (p & 2) O16(0xBF00);
            for (uint32_t k = 0; k < q->n; k++) O32(q->v[k]); } break;
        case I_ADR: { uint32_t t; if (i->a & 0x10000) { uint32_t k = j + 1; while (S.it[k].type != I_SWT) k++; t = ipos(k) + S.it[k].size - 4 * S.sw[S.it[k].a].n; } else t = ipos(S.dt[i->a].item);
            uint32_t d = t - ((a + 4) & ~3u);
            if (d < 4096) { O16(0xF20F | (d >> 11) << 10); O16((d >> 8 & 7) << 12 | i->reg << 8 | (d & 255)); } else { unh(9); O32(0); } } break;
        case I_SWT: { uint32_t k0 = S.sw[i->a].first; if (p & 2) O16(0xBF00); uint32_t t = p;
            for (uint32_t k = 0; k < S.sw[i->a].n; k++) { int32_t x = idx(S.cs[k0 + k]); if (x < 0) { unh(13); O32(0); } else O32(lab((uint32_t)x) - t + 1); } } break;
        case I_DATA: { uint32_t n = S.dt[i->a].n; memcpy(o + p, S.dt[i->a].p, n); if (n & 1) o[p + n] = 0; p += (n + 1) & ~1u; } break;
        }
        if (p != a + i->size) return -2;
    }
    if (p != len) return -3;
    r->code = o; r->len = len; r->fx = S.fx; return 0;
}
int emit_packed(void) { return S.packed; }  /* para el banco: la funcion usa las mitades altas de xmm */
int emit_lahf(void) { for (uint32_t k = 0; k < S.n; k++) if (S.in[k].op == O_LAHF && S.skip[k]) return 1; return 0; }
