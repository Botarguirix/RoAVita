#include <math.h>
#include <string.h>
#include "armsim.h"
#define R A->r
#define SX(v, b) ((int32_t)((uint32_t)(v) << (32 - (b))) >> (32 - (b)))
static uint32_t ld(uint32_t a, int n) { uint32_t v = 0; memcpy(&v, (void *)a, (size_t)n); return v; }
static void nz(arm *A, uint32_t v) { A->n = v >> 31; A->z = !v; }
static uint32_t addc(arm *A, uint32_t a, uint32_t b, uint32_t c, int s) {
    uint64_t t = (uint64_t)a + b + c; uint32_t r = (uint32_t)t; if (s) { nz(A, r); A->c = (uint32_t)(t >> 32); A->v = (~(a ^ b) & (a ^ r)) >> 31; } return r;
}
static uint32_t shc(arm *A, uint32_t v, int ty, uint32_t n, uint32_t *c) {  /* desplazamiento con acarreo */
    *c = A->c; if (!n) return v;
    switch (ty) {
    case 0: *c = n <= 32 ? v >> (32 - n) & 1 : 0; return n < 32 ? v << n : 0;
    case 1: *c = n <= 32 ? v >> (n - 1) & 1 : 0; return n < 32 ? v >> n : 0;
    case 2: if (n > 31) { *c = v >> 31; return (uint32_t)((int32_t)v >> 31); } *c = v >> (n - 1) & 1; return (uint32_t)((int32_t)v >> n);
    default: n &= 31; if (n) v = v >> n | v << (32 - n); *c = v >> 31; return v;
    }
}
static int cc(arm *A, int c) {
    int r; switch (c >> 1) { case 0: r = A->z; break; case 1: r = A->c; break; case 2: r = A->n; break; case 3: r = A->v; break; case 4: r = A->c && !A->z; break;
    case 5: r = A->n == A->v; break; case 6: r = !A->z && A->n == A->v; break; default: return 1; }
    return (c & 1) ? !r : r;
}
#define MEMCHK(a, n, w) do { if (!arm_valid(a, n, w)) { A->fault = (a); return A_FAULT; } } while (0)
static int mem(arm *A, int op, uint32_t rt, uint32_t a) {  /* op: 0-2 strb strh str, 3-5 ldrb ldrh ldr, 6 ldrsb 7 ldrsh */
    static const int N[8] = {1, 2, 4, 1, 2, 4, 1, 2}; MEMCHK(a, (uint32_t)N[op], op < 3);
    if (op < 3) { uint32_t v = R[rt]; memcpy((void *)a, &v, (size_t)N[op]); return A_OK; }
    uint32_t v = ld(a, N[op]); if (op == 6) v = (uint32_t)SX(v, 8); if (op == 7) v = (uint32_t)SX(v, 16); R[rt] = v; return A_OK;
}
static uint32_t expimm(uint32_t i12, uint32_t *c) {
    uint32_t b = i12 & 255; if (!(i12 >> 10)) { switch (i12 >> 8) { case 0: return b; case 1: return b | b << 16; case 2: return b << 8 | b << 24; default: return b * 0x01010101u; } }
    uint32_t n = i12 >> 7, v = 0x80 | (i12 & 127); v = v >> n | v << (32 - n); *c = v >> 31; return v;
}
static uint32_t dp(arm *A, int op, int s, uint32_t rd, uint32_t rn, uint32_t b, uint32_t c, int *bad) {
    uint32_t a = R[rn], r; int log = 1;
    switch (op) {
    case 0: r = a & b; break; case 1: r = a & ~b; break; case 2: r = rn == 15 ? b : a | b; break; case 3: r = rn == 15 ? ~b : a | ~b; break; case 4: r = a ^ b; break;
    case 8: r = addc(A, a, b, 0, s); log = 0; break; case 10: r = addc(A, a, b, A->c, s); log = 0; break; case 11: r = addc(A, a, ~b, A->c, s); log = 0; break;
    case 13: r = addc(A, a, ~b, 1, s); log = 0; break; case 14: r = addc(A, ~a, b, 1, s); log = 0; break; default: *bad = 1; return 0;
    }
    if (log && s) { nz(A, r); A->c = c; }
    if (rd != 15) R[rd] = r; else if (!s) *bad = 1;
    return r;
}
static int vfp(arm *A, uint32_t a, uint32_t b) {
    uint32_t D = a >> 6 & 1, Vn = a & 15, Vd = b >> 12, N = b >> 7 & 1, M = b >> 5 & 1, Vm = b & 15; int dbl = b >> 8 & 1;
    uint32_t dd = D << 4 | Vd, dn = N << 4 | Vn, dm = M << 4 | Vm, sd = Vd << 1 | D, sn = Vn << 1 | N, sm = Vm << 1 | M;
    if ((a & 0xFF20) == 0xED00) {  /* vldr/vstr */
        uint32_t o = (b & 255) * 4, ad = (Vn == 15 ? (R[15] + 4) & ~3u : R[Vn]) + (a & 0x80 ? o : -o); if (!(b & 0xA00)) return A_UNDEF; int l = a >> 4 & 1; MEMCHK(ad, dbl ? 8 : 4, !l); if (ad & 3) A->bad++;  /* la Vita lo rechaza */
        if (dbl) { if (l) memcpy(&A->f.q[dd], (void *)ad, 8); else memcpy((void *)ad, &A->f.q[dd], 8); } else { if (l) memcpy(&A->f.u[sd], (void *)ad, 4); else memcpy((void *)ad, &A->f.u[sd], 4); }
        return A_OK;
    }
    if ((a & 0xFFF0) == 0xEC40 && (b & 0xFD0) == 0xB10) { A->f.u[2 * dm] = R[Vd]; A->f.u[2 * dm + 1] = R[Vn]; return A_OK; }
    if (a == 0xEEF1 && b == 0xFA10) { A->n = A->f.u[63] >> 31; return A_UNDEF; }
    if ((a & 0xFF90) == 0xEE90 && (b & 0xF1F) == 0xB10 && (b & 0x20)) { int x = (a >> 5 & 1) * 2 + (b >> 6 & 1); R[Vd] = (uint32_t)(A->f.q[N << 4 | Vn] >> (16 * x)) & 0xffff; return A_OK; }  /* vmov.u16 */
    if ((a & 0xFFE0) == 0xEE00 && (b & 0xF7F) == 0xA10) { if (a & 16) R[Vd] = A->f.u[sn]; else A->f.u[sn] = R[Vd]; return A_OK; }
    uint32_t op = a & 0xFFB0; double *x = A->f.d; float *s = A->f.s;
    if ((b & 0xE10) != 0xA00) return A_UNDEF;
    int o6 = b >> 6 & 1;
    if (op == 0xEE30) { if (dbl) x[dd] = o6 ? x[dn] - x[dm] : x[dn] + x[dm]; else s[sd] = o6 ? s[sn] - s[sm] : s[sn] + s[sm]; return A_OK; }
    if (op == 0xEE20 && !o6) { if (dbl) x[dd] = x[dn] * x[dm]; else s[sd] = s[sn] * s[sm]; return A_OK; }
    if (op == 0xEE80 && !o6) { if (dbl) x[dd] = x[dn] / x[dm]; else s[sd] = s[sn] / s[sm]; return A_OK; }
    if (op != 0xEEB0 || !o6) return A_UNDEF;
    if (Vn == 1 && !N) { if (dbl) x[dd] = -x[dm]; else s[sd] = -s[sm]; return A_OK; }  /* vneg */
    if (Vn == 0 && N) { if (dbl) x[dd] = __builtin_fabs(x[dm]); else s[sd] = __builtin_fabsf(s[sm]); return A_OK; }  /* vabs */
    if (Vn == 1 && N && !dbl) { s[sd] = __builtin_sqrtf(s[sm]); return A_OK; }
    if (Vn == 13 && !N && dbl) { double v = __builtin_nearbyint(x[dm]); A->f.u[sd] = v != v ? 0u : v >= 2147483647.0 ? 0x7fffffffu : v <= -2147483648.0 ? 0x80000000u : (uint32_t)(int32_t)v; return A_OK; }  /* vcvtr */
    if (Vn == 1 && N && dbl) { x[dd] = __builtin_sqrt(x[dm]); return A_OK; }
    if (Vn == 0 && !N) { if (dbl) A->f.q[dd] = A->f.q[dm]; else A->f.u[sd] = A->f.u[sm]; return A_OK; }
    if (Vn == 7 && N) { if (dbl) s[sd] = (float)x[dm]; else x[dd] = s[sm]; return A_OK; }
    if (Vn == 8 && N) { if (dbl) x[dd] = (int32_t)A->f.u[sm]; else s[sd] = (float)(int32_t)A->f.u[sm]; return A_OK; }
    if (Vn == 8 && !N) { if (dbl) x[dd] = (double)A->f.u[sm]; else s[sd] = (float)A->f.u[sm]; return A_OK; }
    if ((Vn == 12 || Vn == 13) && N && dbl) { double v = x[dm]; A->f.u[sd] = Vn == 13 ? (v != v ? 0u : v >= 2147483647.0 ? 0x7fffffffu : v <= -2147483648.0 ? 0x80000000u : (uint32_t)(int32_t)v) : (v != v || v <= 0 ? 0u : v >= 4294967295.0 ? ~0u : (uint32_t)v); return A_OK; }
    return A_UNDEF;
}
static int neon(arm *A, uint32_t a, uint32_t b) {
    uint32_t D = a >> 6 & 1, dd = D << 4 | b >> 12, dn = (b >> 7 & 1) << 4 | (a & 15), dm = (b >> 5 & 1) << 4 | (b & 15); int Q = b >> 6 & 1; uint64_t *q = A->f.q;
    if ((a & 0xFF90) == 0xF980 && (b & 0xF7F) == 0x80F) { int l = a >> 5 & 1; uint32_t ad = R[a & 15], *u = &A->f.u[2 * dd + (b >> 7 & 1)]; MEMCHK(ad, 4, !l); if (l) memcpy(u, (void *)ad, 4); else memcpy((void *)ad, u, 4); return A_OK; }
    if ((a & 0xFF90) == 0xF900) { int l = a >> 5 & 1; uint32_t ad = R[a & 15]; if ((a & 0xFF90) == 0xF900 && (b & 0xFFF) == 0x70F) { MEMCHK(ad, 8, !l); if (l) memcpy(&q[dd], (void *)ad, 8); else memcpy((void *)ad, &q[dd], 8); return A_OK; }
        if ((b & 0xFFF) != 0xA0F) return A_UNDEF; MEMCHK(ad, 16, !l); if (l) memcpy(&q[dd], (void *)ad, 16); else memcpy((void *)ad, &q[dd], 16); return A_OK; }
    if (a == 0xEFC4 && b == 0x0010) { q[dd] = 0x0000004000000040ull; return A_OK; }  /* vmov.i32 d, #64 */
    if ((a & 0xFFB8) == 0xEF80 && (b & 0xFBF) == 0x010) { if (a & 7 || b & 15) return A_UNDEF; q[dd] = 0; if (Q) q[dd + 1] = 0; return A_OK; }
    int n = Q ? 2 : 1;
    if ((a & 0xFFBF) == 0xFFBA && (b & 0xFD0) == 0x2C0) { uint64_t x = q[dm], y = q[dm + 1]; A->f.u[2 * dd] = x >> 32 ? ~0u : (uint32_t)x; A->f.u[2 * dd + 1] = y >> 32 ? ~0u : (uint32_t)y; return A_OK; }  /* vqmovn.u64 */
    if ((a & 0xFFB0) == 0xFF20 && (b & 0xF10) == 0x610) { for (int i = 0; i < 2 * n; i++) { uint32_t x = A->f.u[2 * dn + i], y = A->f.u[2 * dm + i]; A->f.u[2 * dd + i] = x < y ? x : y; } return A_OK; }  /* vmin.u32 */
    if ((a & 0xFFBF) == 0xFFB9 && (b & 0xF90) == 0x380) { for (int i = 0; i < 2 * n; i++) A->f.u[2 * dd + i] = 0u - A->f.u[2 * dm + i]; return A_OK; }  /* vneg.s32 */
    if ((a & 0xFFB0) == 0xFF30 && (b & 0xF10) == 0x400) { for (int i = 0; i < n; i++) { int k = (int8_t)q[dn + i]; uint64_t x = q[dm + i]; q[dd + i] = k >= 64 || k <= -64 ? 0 : k >= 0 ? x << k : x >> -k; } return A_OK; }  /* vshl.u64 */
    if ((a & 0xEF80) == 0xEF80 && (b & 0x80) && (b & 0x10) && ((b & 0xF00) == 0x000 || (b & 0xF00) == 0x500)) {  /* vshr.u64 y vshl.i64 con constante */
        int k = a & 63, right = (b & 0xF00) == 0; for (int i = 0; i < n; i++) q[dd + i] = right ? (64 - k > 63 ? 0 : q[dm + i] >> (64 - k)) : q[dm + i] << k; return A_OK; }
    if ((a & 0xFFB0) == 0xFF20 && (b & 0xF10) == 0x800) { for (int i = 0; i < 2 * n; i++) A->f.u[2 * dd + i] = A->f.u[2 * dn + i] - A->f.u[2 * dm + i]; return A_OK; }  /* vsub.i32 */
    if ((b & 0xF10) == 0x110) {
        uint64_t x[2] = {q[dn], q[dn + n - 1]}, y[2] = {q[dm], q[dm + n - 1]};
        for (int i = 0; i < n; i++) { uint64_t r; switch (a & 0xFFB0) { case 0xEF20: r = x[i] | y[i]; break; case 0xEF00: r = x[i] & y[i]; break; case 0xEF10: r = x[i] & ~y[i]; break; case 0xFF00: r = x[i] ^ y[i]; break; default: return A_UNDEF; } q[dd + i] = r; }
        return A_OK; }
    if (((a & 0xFF90) == 0xEF00 || (a & 0xFFB0) == 0xFF00) && (b & 0xF00) == 0xD00) { int k = (a & 0xFFB0) == 0xFF00 ? 2 : (a & 0x20) ? 1 : 0; if (k == 2 ? !(b & 16) : (b & 16) != 0) return A_UNDEF;
        for (int i = 0; i < 2 * n; i++) { float x = A->f.s[2 * dn + i], y = A->f.s[2 * dm + i]; A->f.s[2 * dd + i] = k == 2 ? x * y : k ? x - y : x + y; } return A_OK; }
    if ((a & 0xFFBF) == 0xFFBB && (b & 0xF90) == 0x600) { for (int i = 0; i < 2 * n; i++) A->f.s[2 * dd + i] = (float)(int32_t)A->f.u[2 * dm + i]; return A_OK; }
    if ((a & 0xFFBF) == 0xFFBA && (b & 0xFD0) == 0x080) { uint32_t t = A->f.u[2 * dd + 1]; A->f.u[2 * dd + 1] = A->f.u[2 * dm]; A->f.u[2 * dm] = t; return A_OK; }
    if ((a & 0xFFB0) == 0xFFB0 && (b & 0xF90) == 0xC00) { if ((a & 7) != 4) return A_UNDEF; uint32_t v = A->f.u[2 * dm + (a >> 3 & 1)]; for (int i = 0; i < 2 * n; i++) A->f.u[2 * dd + i] = v; return A_OK; }
    if ((a & 0xFFB0) == 0xFFB0 && (b & 0xF50) == 0x900) { uint8_t t[16], o[8]; memcpy(t, &q[dn], 16); for (int i = 0; i < 8; i++) { uint8_t k = A->f.b[8 * dm + i]; o[i] = k < 16 ? t[k] : 0; } memcpy(&q[dd], o, 8); return A_OK; }
    return A_UNDEF;
}
static int t32(arm *A, uint32_t a, uint32_t b) {
    uint32_t pc = R[15], rn = a & 15, rd = b >> 8 & 15, rm = b & 15, rt = b >> 12, i12 = (a >> 10 & 1) << 11 | (b >> 12 & 7) << 8 | (b & 255); int bad = 0, e = A_OK;
    if ((a & 0xF800) == 0xF000 && (b & 0x8000)) {
        if ((b & 0x5000) == 0x5000 || (b & 0x5000) == 0x1000) return A_BL;
        if ((a & 0x380) != 0x380) { uint32_t s = a >> 10 & 1; int32_t o = SX(s << 20 | (b >> 11 & 1) << 19 | (b >> 13 & 1) << 18 | (a & 63) << 12 | (b & 0x7ff) << 1, 21); R[15] = cc(A, a >> 6 & 15) ? pc + 4 + (uint32_t)o : pc + 4; return A_OK; }
        if (a == 0xF3AF && b == 0x8000) { R[15] += 4; return A_OK; }
        if (a == 0xF3EF && (b & 0xF0FF) == 0x8000) { R[rd] = A->n << 31 | A->z << 30 | A->c << 29 | A->v << 28; R[15] += 4; return A_OK; }
        if ((a & 0xFFF0) == 0xF380 && b == 0x8800) { uint32_t v = R[rn]; A->n = v >> 31; A->z = v >> 30 & 1; A->c = v >> 29 & 1; A->v = v >> 28 & 1; R[15] += 4; return A_OK; }
        return A_UNDEF;
    }
    if ((a & 0xFA00) == 0xF000) { uint32_t c = A->c, v = expimm(i12, &c); dp(A, a >> 5 & 15, a >> 4 & 1, rd, rn, v, c, &bad); }
    else if ((a & 0xFA00) == 0xF200) {
        switch (a >> 4 & 31) {
        case 0x00: R[rd] = (rn == 15 ? (pc + 4) & ~3u : R[rn]) + i12; break; case 0x0A: R[rd] = (rn == 15 ? (pc + 4) & ~3u : R[rn]) - i12; break;
        case 0x04: R[rd] = rn << 12 | i12; break; case 0x0C: R[rd] = (R[rd] & 0xffff) | (rn << 12 | i12) << 16; break;
        case 0x16: { uint32_t l = (b >> 12 & 7) << 2 | (b >> 6 & 3), m = b & 31, k = m - l + 1; uint32_t ms = (k == 32 ? ~0u : (1u << k) - 1) << l; if (m < l) return A_UNDEF; R[rd] = (R[rd] & ~ms) | (R[rn] << l & ms); } break;
        case 0x1C: { uint32_t l = (b >> 12 & 7) << 2 | (b >> 6 & 3), w = (b & 31) + 1; if (l + w > 32) return A_UNDEF; R[rd] = R[rn] >> l & (w == 32 ? ~0u : (1u << w) - 1); } break;
        default: return A_UNDEF;
        }
    } else if ((a & 0xFE00) == 0xEA00) { uint32_t c, n = (b >> 12 & 7) << 2 | (b >> 6 & 3); int ty = b >> 4 & 3; if (!n && (ty == 1 || ty == 2)) n = 32; if (!n && ty == 3) return A_UNDEF; uint32_t v = shc(A, R[rm], ty, n, &c); dp(A, a >> 5 & 15, a >> 4 & 1, rd, rn, v, c, &bad); }
    else if ((a & 0xFE00) == 0xF800 && (a & 0x110) != 0x100) {
        int sz = a >> 5 & 3, l = a >> 4 & 1, sg = a >> 8 & 1, op; if (sz == 3) return A_UNDEF; op = l ? (sg ? 6 + sz : 3 + sz) : sz; if (sg && (sz == 2 || !l)) return A_UNDEF; uint32_t ad;
        if (rn == 15) ad = ((pc + 4) & ~3u) + (a & 0x80 ? b & 0xfff : -(b & 0xfff));
        else if (a & 0x80) ad = R[rn] + (b & 0xfff);
        else if (!(b & 0xFC0)) ad = R[rn] + (R[rm] << (b >> 4 & 3));
        else if ((b & 0x800) && (b & 0x500)) { uint32_t o = b & 255; uint32_t x = b & 0x200 ? R[rn] + o : R[rn] - o; ad = b & 0x400 ? x : R[rn]; if (b & 0x100) { e = mem(A, op, rt, ad); if (e) return e; R[rn] = x; R[15] += 4; return A_OK; } }
        else return A_UNDEF;
        if (rt == 15) return A_UNDEF;
        e = mem(A, op, rt, ad); if (e) return e;
    } else if ((a & 0xFF80) == 0xFA00 && (b & 0xF0F0) == 0xF000) { uint32_t c, v = shc(A, R[rn], a >> 5 & 3, R[rm] & 255, &c); R[rd] = v; if (a & 16) { nz(A, v); A->c = c; } }
    else if ((a & 0xFF8F) == 0xFA0F && (b & 0xF0F0) == 0xF080) { uint32_t v = R[rm]; switch (a >> 4 & 7) { case 0: v = (uint32_t)SX(v, 16); break; case 1: v &= 0xffff; break; case 4: v = (uint32_t)SX(v, 8); break; case 5: v &= 255; break; default: return A_UNDEF; } R[rd] = v; }
    else if ((a & 0xFFF0) == 0xFB00 && (b & 0xF0F0) == 0xF000) R[rd] = R[rn] * R[rm];
    else if ((a & 0xFFF0) == 0xFB00 && (b & 0xF0) == 0x10) R[rd] = R[rt] - R[rn] * R[rm];  /* mls */
    else if ((a & 0xFFF0) == 0xFAB0 && (b & 0xF0F0) == 0xF080) R[rd] = R[rm] ? (uint32_t)__builtin_clz(R[rm]) : 32;
    else if (((a & 0xFFF0) == 0xFB80 || (a & 0xFFF0) == 0xFBA0) && !(b & 0xF0)) { uint64_t v = a & 0x20 ? (uint64_t)R[rn] * R[rm] : (uint64_t)((int64_t)(int32_t)R[rn] * (int32_t)R[rm]); R[rt] = (uint32_t)v; R[rd] = (uint32_t)(v >> 32); }
    else if (a == 0xEEF1 && b == 0xFA10) { A->n = A->f.u[0] * 0; return -1; }
    else if ((a & 0xFFBF) == 0xEEB4 && (b & 0xED0) == 0xA40) return -2;
    else if ((a & 0xFE00) == 0xEC00 || (a & 0xFF00) == 0xEE00) e = vfp(A, a, b); else if ((a & 0xEF00) == 0xEF00 || (a & 0xFF00) == 0xF900) e = neon(A, a, b);
    else return A_UNDEF;
    if (e) return e; if (bad) return A_UNDEF; R[15] += 4; return A_OK;
}
static uint32_t FPF;  /* indicadores de vcmp hasta el vmrs */
int arm_step(arm *A) {
    uint32_t pc = R[15] & ~1u, a = ld(pc, 2); int e; R[15] = pc; A->steps++;
    if (a >= 0xE800) {
        uint32_t b = ld(pc + 2, 2); e = t32(A, a, b);
        if (e == -2) { uint32_t D = a >> 6 & 1, M = b >> 5 & 1; double x, y; if (b & 0x100) { x = A->f.d[D << 4 | b >> 12]; y = A->f.d[M << 4 | (b & 15)]; } else { x = A->f.s[(b >> 12) << 1 | D]; y = A->f.s[(b & 15) << 1 | M]; }
            FPF = x != x || y != y ? 3 : x == y ? 6 : x < y ? 8 : 2; R[15] += 4; return A_OK; }
        if (e == -1) { A->n = FPF >> 3; A->z = FPF >> 2 & 1; A->c = FPF >> 1 & 1; A->v = FPF & 1; R[15] += 4; return A_OK; }
        return e;
    }
    uint32_t d = a & 7, m = a >> 3 & 7, n6 = a >> 6 & 7, c; uint32_t D = (a >> 4 & 8) | d, M = a >> 3 & 15; e = A_OK;
    switch (a >> 11) {
    case 0: case 1: case 2: { uint32_t n = a >> 6 & 31; int ty = (int)(a >> 11); if (!n && ty) n = 32; R[d] = shc(A, R[m], ty, n, &c); nz(A, R[d]); A->c = c; } break;
    case 3: { uint32_t o = a & 0x400 ? n6 : R[n6]; R[d] = a & 0x200 ? addc(A, R[m], ~o, 1, 1) : addc(A, R[m], o, 0, 1); } break;
    case 4: R[a >> 8 & 7] = a & 255; nz(A, a & 255); break; case 5: addc(A, R[a >> 8 & 7], ~(a & 255), 1, 1); break;
    case 6: R[a >> 8 & 7] = addc(A, R[a >> 8 & 7], a & 255, 0, 1); break; case 7: R[a >> 8 & 7] = addc(A, R[a >> 8 & 7], ~(a & 255), 1, 1); break;
    case 8: if (a & 0x400) { switch (a >> 8 & 3) { case 0: R[D] += R[M]; break; case 1: addc(A, R[D], ~R[M], 1, 1); break; case 2: R[D] = R[M]; break; default: R[15] = R[M]; if (!(R[M] & 1)) A->bad++; if (a & 0x80) return A_UNDEF; return A_OK; } }
        else { uint32_t v; switch (a >> 6 & 15) { case 0: nz(A, R[d] &= R[m]); break; case 1: nz(A, R[d] ^= R[m]); break; case 5: R[d] = addc(A, R[d], R[m], A->c, 1); break; case 6: R[d] = addc(A, R[d], ~R[m], A->c, 1); break;
            case 8: nz(A, R[d] & R[m]); break; case 9: R[d] = addc(A, ~R[m], 0, 1, 1); break; case 10: addc(A, R[d], ~R[m], 1, 1); break; case 12: nz(A, R[d] |= R[m]); break; case 13: v = R[d] * R[m]; R[d] = v; nz(A, v); break; case 15: nz(A, R[d] = ~R[m]); break; default: return A_UNDEF; } } break;
    case 9: e = mem(A, 5, a >> 8 & 7, ((pc + 4) & ~3u) + (a & 255) * 4); break;
    case 10: case 11: { static const int O[8] = {2, 1, 0, 6, 5, 4, 3, 7}; e = mem(A, O[a >> 9 & 7], d, R[m] + R[n6]); } break;
    case 12: e = mem(A, 2, d, R[m] + (a >> 6 & 31) * 4); break; case 13: e = mem(A, 5, d, R[m] + (a >> 6 & 31) * 4); break;
    case 14: e = mem(A, 0, d, R[m] + (a >> 6 & 31)); break; case 15: e = mem(A, 3, d, R[m] + (a >> 6 & 31)); break;
    case 16: e = mem(A, 1, d, R[m] + (a >> 6 & 31) * 2); break; case 17: e = mem(A, 4, d, R[m] + (a >> 6 & 31) * 2); break;
    case 18: e = mem(A, 2, a >> 8 & 7, R[13] + (a & 255) * 4); break; case 19: e = mem(A, 5, a >> 8 & 7, R[13] + (a & 255) * 4); break;
    case 21: R[a >> 8 & 7] = R[13] + (a & 255) * 4; break;
    case 22: case 23:
        if ((a & 0xFF00) == 0xB000) { R[13] += (a & 0x80 ? -(a & 127) : (a & 127)) * 4; break; }
        if ((a & 0xFF00) == 0xB200) { uint32_t v = R[m]; switch (a >> 6 & 3) { case 0: v = (uint32_t)SX(v, 16); break; case 1: v = (uint32_t)SX(v, 8); break; case 2: v &= 0xffff; break; default: v &= 255; } R[d] = v; break; }
        if ((a & 0xFE00) == 0xB400) { uint32_t l = (a & 255) | (a >> 8 & 1) << 14, k = (uint32_t)__builtin_popcount(l), p = R[13] - 4 * k; MEMCHK(p, 4 * k, 1); R[13] = p; for (int i = 0; i < 15; i++) if (l >> i & 1) { memcpy((void *)p, &R[i], 4); p += 4; } break; }
        if ((a & 0xFE00) == 0xBC00) { uint32_t l = (a & 255) | (a >> 8 & 1) << 15, k = (uint32_t)__builtin_popcount(l), p = R[13]; MEMCHK(p, 4 * k, 0); R[13] += 4 * k; uint32_t t = 0; for (int i = 0; i < 16; i++) if (l >> i & 1) { if (i == 15) t = ld(p, 4); else R[i] = ld(p, 4); p += 4; } if (a & 256) { R[15] = t; return A_OK; } break; }
        if (a == 0xBF00) break;
        if ((a & 0xFF00) == 0xBF00) {  /* bloque IT */
            int fc = a >> 4 & 15, mk = a & 15, k = 4 - __builtin_ctz((unsigned)mk); R[15] += 2;
            for (int i = 0; i < k; i++) { int q = i ? (fc & 14) | (mk >> (4 - i) & 1) : fc; uint32_t o = ld(R[15], 2); if (o >= 0xE800) return A_UNDEF;
                if (cc(A, q)) { if ((o & 0xF800) == 0x2000) R[o >> 8 & 7] = o & 255; else if ((o & 0xFF00) == 0x4600) R[(o >> 4 & 8) | (o & 7)] = R[o >> 3 & 15]; else return A_UNDEF; }
                R[15] += 2; }
            return A_OK; }
        return A_UNDEF;
    case 26: case 27: { if ((a >> 8 & 15) >= 14) return A_UNDEF; R[15] = cc(A, a >> 8 & 15) ? pc + 4 + (uint32_t)(SX(a & 255, 8) * 2) : pc + 2; return A_OK; }
    case 28: R[15] = pc + 4 + (uint32_t)(SX(a & 0x7ff, 11) * 2); return A_OK;
    default: return A_UNDEF;
    }
    if (e) return e; R[15] = pc + 2; return A_OK;
}
void arm_branch(arm *A) {
    uint32_t pc = R[15], a = ld(pc, 2), b = ld(pc + 2, 2), s = a >> 10 & 1, i1 = !((b >> 13 & 1) ^ s), i2 = !((b >> 11 & 1) ^ s);
    int32_t o = SX(s << 24 | i1 << 23 | i2 << 22 | (a & 0x3ff) << 12 | (b & 0x7ff) << 1, 25); if (b & 0x4000) R[14] = (pc + 4) | 1; R[15] = pc + 4 + (uint32_t)o;
}
