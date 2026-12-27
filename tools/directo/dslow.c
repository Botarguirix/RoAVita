/* Interprete de una instruccion x86 poco frecuente para el traductor directo: el codigo ARM llama a h_slow con la direccion del
   operando de memoria ya calculada y una palabra con el codigo (ver slow() en emit.c). x87, cadenas, divisiones, SSE raro. */
#include <math.h>
#include "x86rt.h"
#include "dslow.h"

static const uint8_t RM[8] = {0, 2, 1, 4, 13, 7, 5, 6};
#define R(i) s->r[RM[i]]
#define F_N 0x80000000u
#define F_Z 0x40000000u
#define F_C 0x20000000u
#define F_V 0x10000000u
static uint32_t rdr(dstate *s, int w, int i) { return w == 32 ? R(i) : w == 16 ? R(i) & 0xffff : (i < 4 ? R(i) : R(i - 4) >> 8) & 0xff; }
static void wrr(dstate *s, int w, int i, uint32_t v) {
    if (w == 32) R(i) = v; else if (w == 16) R(i) = (R(i) & 0xffff0000u) | (v & 0xffff);
    else if (i < 4) R(i) = (R(i) & ~0xffu) | (v & 0xff); else R(i - 4) = (R(i - 4) & ~0xff00u) | (v & 0xff) << 8;
}
static uint32_t rdm(int w, uint32_t a) { return w == 32 ? LD32(a) : w == 16 ? LD16(a) : LD8(a); }
static void wrm(int w, uint32_t a, uint32_t v) { if (w == 32) ST32(a, v); else if (w == 16) ST16(a, v); else ST8(a, v); }
/* indicadores a la manera de una resta de ARM: C = no acarreo */
static void setf(dstate *s, int w, uint32_t r, int cf, int of) {
    uint32_t m = w == 32 ? ~0u : (1u << w) - 1; s->cpsr = ((r >> (w - 1) & 1) ? F_N : 0) | ((r & m) ? 0 : F_Z) | (cf ? 0 : F_C) | (of ? F_V : 0);
}
static void subf(dstate *s, int w, uint32_t a, uint32_t b, uint32_t cin) {
    uint32_t m = w == 32 ? ~0u : (1u << w) - 1; a &= m; b &= m; uint32_t r = (a - b - cin) & m; setf(s, w, r, (uint64_t)a < (uint64_t)b + cin, ((a ^ b) & (a ^ r)) >> (w - 1) & 1);
}
static double fm(int b, uint32_t a) { return b == 0xD8 ? LDF(a) : b == 0xDC ? LDD(a) : b == 0xDA ? (double)(int32_t)LD32(a) : (double)(int16_t)LD16(a); }
static double fop(int g, double a, double b) { return g == 0 ? a + b : g == 1 ? a * b : g == 4 ? a - b : g == 5 ? b - a : g == 6 ? a / b : b / a; }

static int x87(dstate *s, int b, int mr, uint32_t ea, int par) {
    int g = mr >> 3 & 7, i = mr & 7;
    if (mr < 0xC0) {
        if (b == 0xD8 || b == 0xDC || b == 0xDA || b == 0xDE) { double m = fm(b, ea); if (g == 2 || g == 3) { FCOM(ST(0), m); if (g == 3) FPOP(); } else ST(0) = fop(g, ST(0), m); return 0; }
        switch ((b & 7) << 3 | g) {
        case 010: FPUSH(LDF(ea)); break; case 012: STF(ea, (float)ST(0)); break; case 013: STF(ea, (float)ST(0)); FPOP(); break;
        case 014: g_fpucw = LD16(ea); break;                                   /* fldenv */
        case 016: memset(P(ea), 0, 28); ST32(ea, g_fpucw | 0xffff0000u); ST32(ea + 4, 0xffff0000u | (g_fsw & ~0x3800u) | g_ftop << 11); if (0) ST16(ea + 4, (g_fsw & ~0x3800u) | g_ftop << 11); ST16(ea + 8, 0xffff); break;  /* fnstenv */
        case 015: g_fpucw = LD16(ea); break; case 017: ST16(ea, g_fpucw); break;
        case 030: FPUSH((double)(int32_t)LD32(ea)); break;
        case 031: ST32(ea, (uint32_t)FIST(ST(0), 32, FTRUNC)); FPOP(); break; case 032: ST32(ea, (uint32_t)FIST(ST(0), 32, FROUND)); break; case 033: ST32(ea, (uint32_t)FIST(ST(0), 32, FROUND)); FPOP(); break;
        case 035: FPUSH(LD80(ea)); break; case 037: ST80(ea, ST(0)); FPOP(); break;
        case 050: FPUSH(LDD(ea)); break; case 051: ST64(ea, (uint64_t)FIST(ST(0), 64, FTRUNC)); FPOP(); break; case 052: STD(ea, ST(0)); break; case 053: STD(ea, ST(0)); FPOP(); break;
        case 057: ST16(ea, (g_fsw & ~0x3800u) | g_ftop << 11); break;
        case 070: FPUSH((double)(int16_t)LD16(ea)); break; case 071: ST16(ea, (uint32_t)FIST(ST(0), 16, FTRUNC)); FPOP(); break;
        case 072: ST16(ea, (uint32_t)FIST(ST(0), 16, FROUND)); break; case 073: ST16(ea, (uint32_t)FIST(ST(0), 16, FROUND)); FPOP(); break;
        case 075: FPUSH((double)(int64_t)LD64(ea)); break; case 077: ST64(ea, (uint64_t)FIST(ST(0), 64, FROUND)); FPOP(); break;
        default: return 1;
        }
        return 0;
    }
    if (b == 0xD8) { if (g == 2 || g == 3) { FCOM(ST(0), ST(i)); if (g == 3) FPOP(); } else ST(0) = fop(g, ST(0), ST(i)); return 0; }
    if (b == 0xDC || b == 0xDE) {
        if (b == 0xDE && mr == 0xD9) { FCOM(ST(0), ST(1)); FPOP(); FPOP(); return 0; }
        if (g == 2 || g == 3) return 1;
        /* DC E0+i: st(i) = st(0) - st(i); DC E8+i: st(i) - st(0) */
        double a = ST(i), c = ST(0); ST(i) = g == 0 ? a + c : g == 1 ? a * c : g == 4 ? c - a : g == 5 ? a - c : g == 6 ? c / a : a / c; if (b == 0xDE) FPOP(); return 0;
    }
    if (b == 0xDD) {
        if (g == 0) return 0;
        if (g == 2 || g == 3) { ST(i) = ST(0); if (g == 3) FPOP(); return 0; }
        if (g == 4 || g == 5) { FCOM(ST(0), ST(i)); if (g == 5) FPOP(); return 0; }
        return 1;
    }
    if (b == 0xDA && mr == 0xE9) { FCOM(ST(0), ST(1)); FPOP(); FPOP(); return 0; }
    if (b == 0xDB && (mr == 0xE2)) { g_fsw &= 0x7f00u; return 0; }
    if (b == 0xDB && mr == 0xE3) { g_fsw = 0; g_ftop = 0; g_fpucw = 0x37F; return 0; }
    if (b == 0xDF && mr == 0xE0) { wrr(s, 16, 0, (g_fsw & ~0x3800u) | g_ftop << 11); return 0; }
    if ((b == 0xDB || b == 0xDF) && (g == 5 || g == 6)) {  /* fcomi: Z P C como ucomisd; aqui solo como resta sin signo */
        double x = ST(0), y = ST(i); int un = x != x || y != y; s->cpsr = (un || x == y ? F_Z : 0) | (un || x < y ? 0 : F_C) | (par && un ? F_V : 0); if (b == 0xDF) FPOP(); return 0; }
    if (b != 0xD9) return 1;
    double a = ST(0), t;
    if (mr < 0xC8) { a = ST(i); FPUSH(a); return 0; }
    if (mr < 0xD0) { t = ST(0); ST(0) = ST(i); ST(i) = t; return 0; }
    switch (mr) {
    case 0xD0: break;
    case 0xE0: ST(0) = -a; break; case 0xE1: ST(0) = __builtin_fabs(a); break; case 0xE4: FCOM(a, 0.0); break;
    case 0xE5: { uint64_t q; memcpy(&q, &a, 8); uint32_t c = a != a ? 0x100u : a == 0 ? 0x4000u : (q >> 52 & 0x7ff) == 0x7ff ? 0x500u : (q >> 52 & 0x7ff) ? 0x400u : 0x4400u; if (q >> 63) c |= 0x200u; g_fsw = (g_fsw & ~0x4700u) | c; } break;
    case 0xE8: FPUSH(1.0); break; case 0xE9: FPUSH(3.32192809488736234787); break; case 0xEA: FPUSH(1.44269504088896340736); break; case 0xEB: FPUSH(3.14159265358979323846); break;
    case 0xEC: FPUSH(0.30102999566398119521); break; case 0xED: FPUSH(0.69314718055994530942); break; case 0xEE: FPUSH(0.0); break;
    case 0xF0: ST(0) = pow(2.0, a) - 1.0; break;
    case 0xF1: { double y = ST(1); FPOP(); ST(0) = y * (log(a) * 1.44269504088896340736); } break;
    case 0xF2: ST(0) = tan(a); FPUSH(1.0); g_fsw &= ~0x400u; break;
    case 0xF3: { double y = ST(1); FPOP(); ST(0) = atan2(y, a); } break;
    case 0xF5: ST(0) = remainder(a, ST(1)); g_fsw &= ~0x400u; break; case 0xF8: ST(0) = fmod(a, ST(1)); g_fsw &= ~0x400u; break;
    case 0xF9: { double y = ST(1); FPOP(); ST(0) = y * (log1p(a) * 1.44269504088896340736); } break;
    case 0xFA: ST(0) = __builtin_sqrt(a); break; case 0xFB: ST(0) = sin(a); FPUSH(cos(a)); g_fsw &= ~0x400u; break;
    case 0xFC: ST(0) = FRND(a); break; case 0xFD: ST(0) = ldexp(a, (int)__builtin_trunc(ST(1))); break;
    case 0xFE: ST(0) = sin(a); g_fsw &= ~0x400u; break; case 0xFF: ST(0) = cos(a); g_fsw &= ~0x400u; break;
    default: return 1;
    }
    return 0;
}

static int sse(dstate *s, int c, int P_, int mr, int imm, uint32_t ea) {
    int g = mr >> 3 & 7, e = mr & 7, m = mr < 0xC0; X128 *d = &s->x[g], a, b, o; a = *d;
    if (c == 0x14 || c == 0x15 || (c >= 0x60 && c <= 0x6D) || (c >= 0x74 && c <= 0x76) || c >= 0xD0 || c == 0x70 || c == 0xC6 || c == 0x5B || c == 0x5E || ((c == 0x5D || c == 0x5F || c == 0xC2 || c == 0x51) && P_ < 2)) {
        if (P_ == 0 && (c >= 0xD0 || (c >= 0x60 && c < 0x78))) return 1;  /* MMX */
        if (m && c != 0xC4) b = LDX(ea); else b = s->x[e];
    } else if (m) { memset(&b, 0, sizeof b); if (P_ == 3) b.q[0] = LD64(ea); else b.u[0] = LD32(ea); } else b = s->x[e];
    o = a;
#define EACH(n, t, x) do { for (int i = 0; i < (n); i++) o.t[i] = (x); } while (0)
#define SW(i) ((int16_t)a.w[i])
#define TW(i) ((int16_t)b.w[i])
    switch (c) {
    case 0x14: if (P_ == 1) o.q[1] = b.q[0]; else { o.u[1] = b.u[0]; o.u[2] = a.u[1]; o.u[3] = b.u[1]; } break;
    case 0x15: if (P_ == 1) { o.q[0] = a.q[1]; o.q[1] = b.q[1]; } else { o.u[0] = a.u[2]; o.u[1] = b.u[2]; o.u[2] = a.u[3]; o.u[3] = b.u[3]; } break;
    case 0x16: o.q[1] = b.q[0]; break; case 0x12: o.q[0] = b.q[1]; break;
    case 0x2D: R(g) = P_ == 3 ? CVTR(b.d[0]) : CVTR(b.f[0]); return 0;
    case 0x50: if (P_ == 1) R(g) = (uint32_t)(b.q[0] >> 63 | (b.q[1] >> 63) << 1); else R(g) = b.u[0] >> 31 | (b.u[1] >> 31) << 1 | (b.u[2] >> 31) << 2 | (b.u[3] >> 31) << 3; return 0;
    case 0x51: if (P_ == 3) o.d[0] = __builtin_sqrt(b.d[0]); else if (P_ == 2) o.f[0] = __builtin_sqrtf(b.f[0]); else if (P_ == 1) EACH(2, d, __builtin_sqrt(b.d[i])); else EACH(4, f, __builtin_sqrtf(b.f[i])); break;
    case 0x5D: if (P_ == 3) o.d[0] = a.d[0] < b.d[0] ? a.d[0] : b.d[0]; else if (P_ == 2) o.u[0] = a.f[0] < b.f[0] ? a.u[0] : b.u[0]; else if (P_ == 1) EACH(2, q, a.d[i] < b.d[i] ? a.q[i] : b.q[i]); else EACH(4, u, a.f[i] < b.f[i] ? a.u[i] : b.u[i]); break;
    case 0x5F: if (P_ == 3) o.q[0] = a.d[0] > b.d[0] ? a.q[0] : b.q[0]; else if (P_ == 2) o.u[0] = a.f[0] > b.f[0] ? a.u[0] : b.u[0]; else if (P_ == 1) EACH(2, q, a.d[i] > b.d[i] ? a.q[i] : b.q[i]); else EACH(4, u, a.f[i] > b.f[i] ? a.u[i] : b.u[i]); break;
    case 0x5E: if (P_ == 1) EACH(2, d, a.d[i] / b.d[i]); else EACH(4, f, a.f[i] / b.f[i]); break;
    case 0x5B: if (P_ == 1) EACH(4, u, CVTR(b.f[i])); else if (P_ == 2) EACH(4, u, CVTT(b.f[i])); else return 1; break;
    case 0x60: for (int i = 0; i < 8; i++) { o.b[2 * i] = a.b[i]; o.b[2 * i + 1] = b.b[i]; } break;
    case 0x61: for (int i = 0; i < 4; i++) { o.w[2 * i] = a.w[i]; o.w[2 * i + 1] = b.w[i]; } break;
    case 0x66: EACH(4, u, (int32_t)a.u[i] > (int32_t)b.u[i] ? ~0u : 0); break; case 0x65: EACH(8, w, SW(i) > TW(i) ? 0xffff : 0); break; case 0x64: EACH(16, b, (int8_t)a.b[i] > (int8_t)b.b[i] ? 0xff : 0); break;
    case 0x6D: o.q[0] = a.q[1]; o.q[1] = b.q[1]; break; case 0x6A: o.u[0] = a.u[2]; o.u[1] = b.u[2]; o.u[2] = a.u[3]; o.u[3] = b.u[3]; break;
    case 0x70: if (P_ == 3) { o = b; for (int i = 0; i < 4; i++) o.w[i] = b.w[imm >> (2 * i) & 3]; } else if (P_ == 2) { o = b; for (int i = 0; i < 4; i++) o.w[4 + i] = b.w[4 + (imm >> (2 * i) & 3)]; } else EACH(4, u, b.u[imm >> (2 * i) & 3]); break;
    case 0x74: EACH(16, b, a.b[i] == b.b[i] ? 0xff : 0); break; case 0x75: EACH(8, w, a.w[i] == b.w[i] ? 0xffff : 0); break; case 0x76: EACH(4, u, a.u[i] == b.u[i] ? ~0u : 0); break;
    case 0xC2: { int n = P_ == 3 || P_ == 1 ? 2 : 4; if (P_ >= 2) n = 1;
        for (int i = 0; i < n; i++) { double x = P_ == 3 || P_ == 1 ? a.d[i] : a.f[i], y = P_ == 3 || P_ == 1 ? b.d[i] : b.f[i]; int un = x != x || y != y, r;
            switch (imm & 3) { case 0: r = x == y; break; case 1: r = x < y; break; case 2: r = x <= y; break; default: r = un; } if (imm & 4) r = !r;
            if (P_ == 3 || P_ == 1) o.q[i] = r ? ~0ull : 0; else o.u[i] = r ? ~0u : 0; } } break;
    case 0xC4: o.w[imm & 7] = (uint16_t)(m ? LD16(ea) : R(e)); break; case 0xC5: R(g) = b.w[imm & 7]; return 0;
    case 0xC6: if (P_ == 1) { o.q[0] = a.q[imm & 1]; o.q[1] = b.q[imm >> 1 & 1]; } else { o.u[0] = a.u[imm & 3]; o.u[1] = a.u[imm >> 2 & 3]; o.u[2] = b.u[imm >> 4 & 3]; o.u[3] = b.u[imm >> 6 & 3]; } break;
    case 0xD2: EACH(4, u, b.q[0] > 31 ? 0 : a.u[i] >> b.u[0]); break; case 0xD3: EACH(2, q, b.q[0] > 63 ? 0 : a.q[i] >> b.q[0]); break; case 0xD4: EACH(2, q, a.q[i] + b.q[i]); break;
    case 0xD7: { uint32_t r = 0; for (int i = 0; i < 16; i++) r |= (uint32_t)(b.b[i] >> 7) << i; R(g) = r; } return 0;
    case 0xDA: EACH(16, b, a.b[i] < b.b[i] ? a.b[i] : b.b[i]); break; case 0xDE: EACH(16, b, a.b[i] > b.b[i] ? a.b[i] : b.b[i]); break;
    case 0xE2: EACH(4, u, (uint32_t)((int32_t)a.u[i] >> (b.q[0] > 31 ? 31 : b.u[0]))); break;
    case 0xE6: if (P_ == 3) { o.u[0] = CVTR(b.d[0]); o.u[1] = CVTR(b.d[1]); } else if (P_ == 1) { o.u[0] = CVTT(b.d[0]); o.u[1] = CVTT(b.d[1]); } else return 1; o.q[1] = 0; break;
    case 0xEA: EACH(8, w, (uint16_t)(SW(i) < TW(i) ? SW(i) : TW(i))); break; case 0xEE: EACH(8, w, (uint16_t)(SW(i) > TW(i) ? SW(i) : TW(i))); break;
    case 0xF2: EACH(4, u, b.q[0] > 31 ? 0 : a.u[i] << b.u[0]); break; case 0xF3: EACH(2, q, b.q[0] > 63 ? 0 : a.q[i] << b.q[0]); break;
    case 0xF4: EACH(2, q, (uint64_t)a.u[2 * i] * b.u[2 * i]); break;
    case 0xF8: EACH(16, b, (uint8_t)(a.b[i] - b.b[i])); break; case 0xF9: EACH(8, w, (uint16_t)(a.w[i] - b.w[i])); break; case 0xFA: EACH(4, u, a.u[i] - b.u[i]); break; case 0xFB: EACH(2, q, a.q[i] - b.q[i]); break;
    case 0xFC: EACH(16, b, (uint8_t)(a.b[i] + b.b[i])); break; case 0xFD: EACH(8, w, (uint16_t)(a.w[i] + b.w[i])); break; case 0xFE: EACH(4, u, a.u[i] + b.u[i]); break;
    default: return 1;
    }
    *d = o; return 0;
}

#ifdef DSLOW_CUENTA  /* para medir: que instrucciones raras se usan mas (cada millon de usos) */
void vr_log(const char *, ...); unsigned dslow_n[1 << 13];
static void cuenta(uint32_t w) {
    static unsigned n; int b = w & 255, m = w >> 8 & 255, k = (w >> 24 & 3) << 11 | b << 3 | (m >> 3 & 7); dslow_n[k]++;
    if (++n & 0xfffff) return;
    vr_log("raras:"); for (int j = 0; j < 16; j++) { int x = 0; for (int i = 1; i < 8192; i++) if (dslow_n[i] > dslow_n[x]) x = i; vr_log(" %x:%02x/%d=%u", x >> 11, x >> 3 & 255, x & 7, dslow_n[x]); dslow_n[x] = 0; }
    vr_log("%c", 10); memset(dslow_n, 0, sizeof dslow_n);
}
#else
#define cuenta(w)
#endif
int dslow(dstate *s, uint32_t w0, uint32_t ea) {
    cuenta(w0);
    int b = w0 & 255, mr = w0 >> 8 & 255, imm = w0 >> 16 & 255, map = w0 >> 24 & 3, w = b & 1 ? (w0 >> 26 & 1 ? 16 : 32) : 8, rep = w0 >> 28 & 3, pfx = w0 >> 30 & 3;
    int g = mr >> 3 & 7, e = mr & 7, m = mr < 0xC0; uint32_t cin = (s->cpsr >> 29 & 1) ^ !(w0 >> 27 & 1), msk = w == 32 ? ~0u : (1u << w) - 1;
#define RE() (m ? rdm(w, ea) : rdr(s, w, e))
#define WE(v) do { uint32_t v_ = (v); if (m) wrm(w, ea, v_); else wrr(s, w, e, v_); } while (0)
    if (map == 1) {
        int ww = w0 >> 26 & 1 ? 16 : 32;
        switch (b) {
        case 0xA2: CPUID(&s->r[0], &s->r[4], &s->r[2], &s->r[1]); return 0;
        case 0x40 ... 0x4F: return 1;
        case 0xA3: case 0xAB: case 0xB3: case 0xBB: case 0xBA: {
            uint32_t n = b == 0xBA ? (uint32_t)imm & (ww - 1) : rdr(s, ww, g); int op = b == 0xBA ? g & 3 : b >> 3 & 3; w = ww; uint32_t a = ea;
            if (m && b != 0xBA) a += (uint32_t)((ww == 32 ? (int32_t)n : (int16_t)n) >> (ww == 32 ? 5 : 4)) * (ww / 8);
            n &= ww - 1; uint32_t v = m ? rdm(ww, a) : rdr(s, ww, e), r = op == 1 ? v | 1u << n : op == 2 ? v & ~(1u << n) : op == 3 ? v ^ 1u << n : v;
            if (op) { if (m) wrm(ww, a, r); else wrr(s, ww, e, r); } s->cpsr = (s->cpsr & ~F_C) | (v >> n & 1 ? 0 : F_C); return 0; }
        case 0xA4: case 0xA5: case 0xAC: case 0xAD: { w = ww; int n = (b & 1 ? R(1) : (uint32_t)imm) & 31; uint32_t v = m ? rdm(w, ea) : rdr(s, w, e), q = rdr(s, w, g), r; if (!n) return 0; if (w != 32) return 1;
            int cf; if (b < 0xA8) { r = v << n | q >> (32 - n); cf = v >> (32 - n) & 1; } else { r = v >> n | q << (32 - n); cf = v >> (n - 1) & 1; } if (m) wrm(w, ea, r); else wrr(s, w, e, r); setf(s, w, r, cf, 0); return 0; }
        case 0xBC: case 0xBD: { w = ww; uint32_t v = m ? rdm(w, ea) : rdr(s, w, e); if (v) wrr(s, w, g, b == 0xBC ? (uint32_t)__builtin_ctz(v) : 31u - (uint32_t)__builtin_clz(v)); setf(s, w, v ? 1 : 0, 0, 0); return 0; }
        case 0xB0: case 0xB1: { uint32_t v = RE(), a = rdr(s, w, 0); subf(s, w, a, v, 0); if (a == v) WE(rdr(s, w, g)); else wrr(s, w, 0, v); return 0; }
        case 0xC0: case 0xC1: { uint32_t v = RE(), q = rdr(s, w, g), r = (v + q) & msk; wrr(s, w, g, v); WE(r); setf(s, w, r, r < v, (~(v ^ q) & (v ^ r)) >> (w - 1) & 1); return 0; }
        case 0xC8 ... 0xCF: R(b & 7) = __builtin_bswap32(R(b & 7)); return 0;
        case 0xAE: if (g == 3) { ST32(ea, g_mxcsr); return 0; } if (g == 2) { g_mxcsr = LD32(ea); return 0; } return 1;
        case 0x71: case 0x72: case 0x73: { X128 *x = &s->x[e], o = *x; if (m || pfx != 1) return 1; int op = b << 4 | g; unsigned n = (unsigned)imm;
            switch (op) { case 0x732: for (int i = 0; i < 2; i++) x->q[i] = n > 63 ? 0 : o.q[i] >> n; return 0; case 0x736: for (int i = 0; i < 2; i++) x->q[i] = n > 63 ? 0 : o.q[i] << n; return 0;
            case 0x733: memset(x, 0, 16); if (n < 16) memcpy(x, (char *)&o + n, 16 - n); return 0; case 0x737: memset(x, 0, 16); if (n < 16) memcpy((char *)x + n, &o, 16 - n); return 0;
            case 0x722: for (int i = 0; i < 4; i++) x->u[i] = n > 31 ? 0 : o.u[i] >> n; return 0; case 0x726: for (int i = 0; i < 4; i++) x->u[i] = n > 31 ? 0 : o.u[i] << n; return 0;
            case 0x724: for (int i = 0; i < 4; i++) x->u[i] = (uint32_t)((int32_t)o.u[i] >> (n > 31 ? 31 : n)); return 0; }
            return 1; }
        }
        return sse(s, b, pfx, mr, imm, ea);
    }
    if (map) return 1;
    if (b >= 0xD8 && b <= 0xDF) return x87(s, b, mr, ea, imm & 1);
    if (b < 0x40) {  /* adc, sbb de 8 y 16 bits */
        int op = b >> 3; uint32_t a, q, r; int k = b & 7;
        if (k < 2) { a = RE(); q = rdr(s, w, g); } else if (k < 4) { a = rdr(s, w, g); q = RE(); } else { a = rdr(s, w, 0); q = (uint32_t)imm; if (w == 16) return 1; }
        if (op == 2) { uint64_t t = (uint64_t)a + q + cin; r = (uint32_t)t & msk; setf(s, w, r, (int)(t >> w & 1), (~(a ^ q) & (a ^ r)) >> (w - 1) & 1); } else if (op == 3) { r = (a - q - cin) & msk; subf(s, w, a, q, cin); } else return 1;
        if (k < 2) WE(r); else if (k < 4) wrr(s, w, g, r); else wrr(s, w, 0, r); return 0;
    }
    switch (b) {
    case 0x80: case 0x81: case 0x83: { uint32_t a = RE(), q = b == 0x80 ? (uint32_t)imm : (uint32_t)(int32_t)(int8_t)imm & msk, r; if (b == 0x81) return 1;
        if (g == 2) { uint64_t t = (uint64_t)a + q + cin; r = (uint32_t)t & msk; setf(s, w, r, (int)(t >> w & 1), (~(a ^ q) & (a ^ r)) >> (w - 1) & 1); } else if (g == 3) { r = (a - q - cin) & msk; subf(s, w, a, q, cin); } else return 1;
        WE(r); return 0; }
    case 0x69: case 0x6B: return 1;
    case 0x86: case 0x87: { uint32_t a = RE(), q = rdr(s, w, g); WE(q); wrr(s, w, g, a); return 0; }
    case 0x91 ... 0x97: { w = w0 >> 26 & 1 ? 16 : 32; uint32_t a = rdr(s, w, 0); wrr(s, w, 0, rdr(s, w, b & 7)); wrr(s, w, b & 7, a); return 0; }
    case 0x98: wrr(s, 16, 0, (uint32_t)(int32_t)(int8_t)s->r[0]); return 0;
    case 0x99: wrr(s, 16, 2, (s->r[0] >> 15 & 1) ? 0xffff : 0); return 0;
    case 0x9E: { uint32_t h = s->r[0] >> 8; s->cpsr = (h & 0x80 ? F_N : 0) | (h & 0x40 ? F_Z : 0) | (h & 1 ? 0 : F_C) | (imm & 1 ? (h & 4 ? F_V : 0) : s->cpsr & F_V); return 0; }
    case 0x9F: if (imm & 8) { wrr(s, 8, 4, 2 | (s->cpsr & F_V ? 0x45 : s->cpsr & F_Z ? 0x40 : s->cpsr & F_N ? 1 : 0)); return 0; }  /* tras ucomisd (KFP) */
        wrr(s, 8, 4, 2 | (s->cpsr & F_N ? 0x80 : 0) | (s->cpsr & F_Z ? 0x40 : 0) | cin); return 0;
    case 0xD7: wrr(s, 8, 0, LD8(R(3) + (R(0) & 0xff))); return 0;  /* xlat */
    case 0xF5: s->cpsr ^= F_C; return 0; case 0xF8: s->cpsr |= F_C; return 0; case 0xF9: s->cpsr &= ~F_C; return 0;
    case 0xFC: s->df = 0; return 0; case 0xFD: s->df = 1; return 0;
    case 0xA4: case 0xA5: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF: case 0xA6: case 0xA7: {
        uint32_t n = rep ? R(1) : 1, st = s->df ? -(uint32_t)(w / 8) : (uint32_t)(w / 8); int cmp = b == 0xA6 || b == 0xA7 || b == 0xAE || b == 0xAF;
        while (n) {
            if (b < 0xA6) { wrm(w, R(7), rdm(w, R(6))); R(6) += st; R(7) += st; } else if (b < 0xA8) { uint32_t x = rdm(w, R(6)), y = rdm(w, R(7)); subf(s, w, x, y, 0); R(6) += st; R(7) += st; }
            else if (b < 0xAC) { wrm(w, R(7), R(0)); R(7) += st; } else if (b < 0xAE) { wrr(s, w, 0, rdm(w, R(6))); R(6) += st; } else { subf(s, w, rdr(s, w, 0), rdm(w, R(7)), 0); R(7) += st; }
            n--; if (rep) R(1) = n; if (cmp && rep && ((s->cpsr & F_Z) != 0) != (rep == 1)) break;
        }
        return 0; }
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        int n = (b < 0xD0 ? imm : b < 0xD2 ? 1 : (int)R(1)) & 31; uint32_t v = RE(), r = v; int cf = (int)cin; if (!n) return 0;
        for (int i = 0; i < n; i++) switch (g) {
            case 0: cf = r >> (w - 1) & 1; r = (r << 1 | (uint32_t)cf) & msk; break; case 1: cf = r & 1; r = r >> 1 | (uint32_t)cf << (w - 1); break;
            case 2: { int c = r >> (w - 1) & 1; r = (r << 1 | (uint32_t)cf) & msk; cf = c; } break; case 3: { int c = r & 1; r = r >> 1 | (uint32_t)cf << (w - 1); cf = c; } break;
            case 4: case 6: cf = r >> (w - 1) & 1; r = r << 1 & msk; break; case 5: cf = r & 1; r >>= 1; break; case 7: cf = r & 1; r = (r >> 1 | (r & 1u << (w - 1))) & msk; break; }
        WE(r); if (g > 3) setf(s, w, r, cf, (v ^ r) >> (w - 1) & 1); else s->cpsr = (s->cpsr & ~F_C) | (cf ? 0 : F_C); return 0; }
    case 0xF6: case 0xF7: { uint32_t v = RE(); uint32_t *ax = &s->r[0], *dx = &s->r[1];
        if (g == 2) { WE(~v); return 0; }
        if (g == 6 || g == 7) {
            if (!v) return 2;
            if (w == 32) { if (g == 6) { uint64_t n = (uint64_t)*dx << 32 | *ax; *ax = (uint32_t)(n / v); *dx = (uint32_t)(n % v); } else { int64_t n = (int64_t)((uint64_t)*dx << 32 | *ax); if ((int32_t)v == -1) { *ax = (uint32_t)-n; *dx = 0; } else { *ax = (uint32_t)(n / (int32_t)v); *dx = (uint32_t)(n % (int32_t)v); } } return 0; }
            if (w == 8) { if (g == 6) { uint32_t n = *ax & 0xffff; wrr(s, 16, 0, (n / v & 255) | (n % v) << 8); } else { int32_t n = (int16_t)*ax, q = (int8_t)v; wrr(s, 16, 0, ((uint32_t)(n / q) & 255) | (uint32_t)(n % q & 255) << 8); } return 0; }
            if (g == 6) { uint32_t n = (*dx & 0xffff) << 16 | (*ax & 0xffff); wrr(s, 16, 0, n / v); wrr(s, 16, 2, n % v); } else { int32_t n = (int32_t)((*dx & 0xffff) << 16 | (*ax & 0xffff)), q = (int16_t)v; wrr(s, 16, 0, (uint32_t)(n / q)); wrr(s, 16, 2, (uint32_t)(n % q)); }
            return 0; }
        if (w == 8) { uint32_t r = g == 4 ? (*ax & 255) * v : (uint32_t)((int8_t)*ax * (int8_t)v); wrr(s, 16, 0, r); return 0; }
        if (w == 16) { uint32_t r = g == 4 ? (*ax & 0xffff) * v : (uint32_t)((int16_t)*ax * (int16_t)v); wrr(s, 16, 0, r); wrr(s, 16, 2, r >> 16); return 0; }
        return 1; }
    }
    return 1;
}
