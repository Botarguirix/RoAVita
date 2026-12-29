/* Banco del traductor directo (roadmap 8.2b, fase 1): ejecuta cada funcion del juego dos veces con los mismos datos, la original x86
   en este PC y la traducida a ARM en armsim.c, y compara los 8 registros, xmm y argumentos en cada llamada y toda la memoria al final.
   Las llamadas a otras funciones no se ejecutan: devuelven lo mismo en los dos lados. Los datos son punteros a una zona de pruebas,
   numeros pequenos y doubles al azar. Un acceso no valido tiene que ocurrir en la misma instruccion en los dos lados.
   uso: banco roa.exe funciones.tsv nat.txt abi.txt parte partes semillas [inicio] */
#include <windows.h>
#include <setjmp.h>
#define main directo_main
#include "directo.c"
#undef main
#include "armsim.h"
#include "dslow.h"
#include "imgload.h"

uint32_t g_esp, g_fs[16], g_fpucw = 0x27F, g_ftop, g_fsw, g_mxcsr = 0x1F80; double g_fpr[8]; volatile int g_x86_lock;
struct cpu { uint32_t r[8], eip, hesp, pushfp, tgt; double fpv; uint32_t pad[2]; X128 x[8]; } C __attribute__((aligned(16)));
extern int x86_run(void); extern void x86_done(void), x86_abort(void), h_stub(void), h_common(void);

enum { SBN = 1 << 16, STN = 1 << 18, MAXLOG = 3000 };
static uint8_t *SB, *SBm, *ST_, *STm, *DATA, *DATAm, *SBa, *DATAa; static uint32_t DATAn; static img_info img;
typedef struct { uint32_t tgt, r[8], narg, arg[8], k; X128 x[8]; } logent;
static logent LA[MAXLOG + 1], LX[MAXLOG + 1]; static uint32_t na, nx; static logent *L; static uint32_t *nl;
static uint32_t seed, cur_lo, ESP0; static int32_t *POP; static uint8_t *SH; extern int g_paso; static int faulted; static uint32_t fault_ip; static jmp_buf JB; static volatile int in_arm; static volatile DWORD x_t0;
static uint32_t rs; static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static uint32_t PTR = 240;
static uint32_t val(void) { uint32_t q = rnd(), k = q >> 24; if (k < PTR) return (uint32_t)SB + 0x4000 + (q & 0x7ff0); if (k < 251) return q % 7; return q & 1 ? ~0u : q & 0x7fff; }
static double dval(void) { uint32_t q = rnd(); switch (q & 7) { case 0: return 0; case 1: return 1; case 2: return (double)(q >> 8 & 255); case 3: return -(double)(q >> 8 & 255) / 4; default: return (double)(int32_t)q / 65536.0; } }
static void fillmem(uint8_t *p, uint32_t n) { for (uint32_t i = 0; i + 8 <= n; i += 8) { if ((rnd() >> 20 & 7) == 0) { double d = dval(); memcpy(p + i, &d, 8); } else { uint32_t v[2] = {val(), val()}; memcpy(p + i, v, 8); } } }

static int in_(uint32_t a, const uint8_t *b, uint32_t m) { return a >= (uint32_t)b + 0x40 && a + 0x40 <= (uint32_t)b + m; }
/* efecto de una llamada: igual en los dos lados porque solo depende de la semilla y del numero de orden */
static int guardia(const x86ins *c) { return c && c->op == O_CALLI && (c->d.kind == K_MEM ? c->d.v : c->s.kind == K_MEM ? c->s.v : 0) == 0x57bd41cu; }
static int popof(uint32_t tgt, int direct, uint32_t k) {
    if (direct) { int p = POP[tgt - G.text_lo]; return p < 0 ? 0 : p; }
    if (guardia(x86_ins(k))) return 0;  /* _guard_check_icall */
    int np = 0; for (uint32_t j = k; j-- > 0 && j + 30 > k;) { const x86ins *i = x86_ins(j); if (guardia(i)) continue; if (i->op == O_CALL || i->op == O_CALLI || i->op == O_JCC || i->op == O_JMP || i->op == O_RET) break; np += i->op == O_PUSH; }
    for (uint32_t j = k + 1; j < k + 12; j++) { const x86ins *i = x86_ins(j); if (!i) break; if (i->op == O_ALU && i->sub == AADD && i->d.kind == K_REG && i->d.reg == ESP && i->s.kind == K_IMM && (uint32_t)i->s.v <= 4u * (uint32_t)np) return 0; if (i->op == O_CALL || i->op == O_CALLI || i->op == O_PUSH || i->op == O_POP || i->op == O_RET || i->op == O_JCC || i->op == O_JMP) break; }
    int n = 0; for (uint32_t j = k; j-- > 0 && j + 30 > k;) { const x86ins *i = x86_ins(j); if (guardia(i)) continue; if (i->op == O_CALL || i->op == O_CALLI || i->op == O_JCC || i->op == O_JMP || i->op == O_RET) break; n += i->op == O_PUSH; }
    return 4 * n;
}
static int nargs(uint32_t k) { int n = 0; for (uint32_t j = k; j-- > 0 && j + 30 > k;) { const x86ins *i = x86_ins(j); if (guardia(i)) continue; if (i->op == O_CALL || i->op == O_CALLI || i->op == O_JCC || i->op == O_JMP || i->op == O_RET || (i->d.kind == K_REG && i->d.reg == ESP)) break; n += i->op == O_PUSH; } return n > 8 ? 8 : n; }
static int wantfp(uint32_t k) { for (uint32_t j = k + 1; j < k + 48; j++) { const x86ins *i = x86_ins(j); if (!i) return 0; if (i->op == O_FSTP || (i->op == O_SLOW && !i->map && i->esc[0] >= 0xD8 && i->esc[0] <= 0xDF && !(i->esc[0] == 0xD9 && i->modrm < 0xC0))) return 1; if (i->op == O_CALL || i->op == O_JMP || i->op == O_RET) return 0; } return 0; }
static uint32_t norm(uint32_t t) { uint32_t a = t - g_delta; for (int n = 0; n < 4 && a >= G.text_lo && a < G.text_hi && func_at(a) < 0; n++) { uint32_t b = thunk(a); if (!b) break; a = b; } return a + g_delta; }
/* registra la llamada y deja en r (orden x86) lo que devuelve; *fp: double en st(0) */
static int callfx(uint32_t tgt, int direct, uint32_t k, uint32_t *r, X128 *x, int *fp, double *fv, int tail) {
    if (*nl >= MAXLOG || (r[ESP] & 3) || !(in_(r[ESP], ST_, STN) || in_(r[ESP], SB, SBN))) return 1;
    logent *e = &L[(*nl)++]; e->tgt = tgt; e->k = k; memcpy(e->r, r, 32); memcpy(e->x, x, 128); e->narg = tail ? 0 : (uint32_t)nargs(k); for (uint32_t j = 0; j < e->narg; j++) e->arg[j] = LD32(r[ESP] + 4 + 4 * j);
    if (tgt - g_delta == 0x57af810u || tgt - g_delta == 0x57af826u) { uint32_t al = tgt - g_delta == 0x57af810u ? 15 : 7; if (r[EAX] > 0x38000 || r[ESP] - (uint32_t)ST_ < r[EAX] + 0x4000) return 1; r[ESP] = (r[ESP] + 4 - r[EAX]) & ~al; r[EAX] = 0; *fp = 0; return 0; }
    if (tgt - g_delta == 0x552d030u) { if (r[EAX] > 0x38000 || r[ESP] - (uint32_t)ST_ < r[EAX] + 0x4000) return 1; r[ESP] += 4 - r[EAX]; r[EAX] = 0; *fp = 0; return 0; }  /* __chkstk: reserva la pila */
    rs = seed * 7919 + *nl * 104729 + 1; rnd(); rnd(); r[EAX] = val(); r[ECX] = val(); r[EDX] = val(); *fp = wantfp(k) && !tail; *fv = dval();
    uint32_t lo = r[ESP] - 0x4000, b = in_(r[ESP], ST_, STN) ? (uint32_t)ST_ : (uint32_t)SB; if (lo < b) lo = b; for (uint32_t a = lo & ~3u; a < r[ESP]; a += 4) { ST32(a, a * 2654435761u >> 12); if (g_paso && b == (uint32_t)ST_) ST32((uint32_t)SH + a - b, a * 2654435761u >> 12); }
    r[ESP] += 4 + (tail ? 0 : (uint32_t)popof(direct ? tgt - g_delta : tgt, direct, k)); return 0;
}

static uint32_t FLO, FHI; int g_paso;  /* PASO=1: estado de cada instruccion en los dos lados (ver work/directo/paso.py) */
static void pinta(char c, uint32_t a, const uint32_t *r, const uint32_t *x) { printf("%c %x", c, a); for (int i = 0; i < 8; i++) printf(" %x", r[i]); for (int i = 0; i < 16; i++) printf(" %x", x[(i >> 1) * 4 + (i & 1)]); printf("\n"); }
static uint32_t exip, exad; static LONG WINAPI muere(EXCEPTION_POINTERS *e) { printf("BANCO CAE en %x s%u (base %x) codigo %x en_arm %d: eip %x dir %x\n", cur_lo, seed, (unsigned)GetModuleHandle(0), (unsigned)e->ExceptionRecord->ExceptionCode, in_arm, (unsigned)e->ContextRecord->Eip, (unsigned)e->ExceptionRecord->ExceptionInformation[1]); fflush(stdout); ExitProcess(3); return 0; }
/* ---- lado x86 ---- */
static int inrange_(uint32_t a, uint32_t lo, uint32_t hi) { return a >= lo && a < hi; }
static uint32_t k_of_ret(uint32_t ret) { uint32_t a = ret - g_delta; for (uint32_t k = 0;; k++) { const x86ins *i = x86_ins(k); if (!i) return ~0u; if (i->a + i->len == a) return k; } }
static uint32_t k_at(uint32_t ip) { uint32_t a = ip - g_delta; for (uint32_t k = 0;; k++) { const x86ins *i = x86_ins(k); if (!i) return ~0u; if (i->a == a) return k; } }
static int xgar; static uint32_t xesp;
void stub_c(void) {
    uint32_t t = C.tgt - 5, ret = LD32(C.r[ESP]); C.pushfp = 0; C.eip = ret;
    if (t - g_delta == 0x552db58u) { C.r[ESP] += 4; return; }
    int tail = ret == (uint32_t)x86_done, d = t - g_delta >= G.text_lo && t - g_delta < G.text_hi && func_at(t - g_delta) >= 0, fp; uint32_t k = tail ? 0 : k_of_ret(ret);
    if (k == ~0u) { xgar = 1; callfx(t, d, 0, C.r, C.x, &fp, &C.fpv, 1); faulted = 3; C.eip = (uint32_t)x86_abort; return; }
    if (callfx(t, d, k, C.r, C.x, &fp, &C.fpv, tail)) { faulted = 2; C.eip = (uint32_t)x86_abort; return; } C.pushfp = (uint32_t)fp;
}
static LONG CALLBACK veh(EXCEPTION_POINTERS *e) {
    CONTEXT *c = e->ContextRecord; EXCEPTION_RECORD *x = e->ExceptionRecord;
    if (x->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && in_arm) { exip = c->Eip; exad = x->ExceptionInformation[1]; c->Eip = (DWORD)longjmp; c->Esp = (c->Esp - 64) & ~15u; ((uint32_t *)c->Esp)[1] = (uint32_t)JB; ((uint32_t *)c->Esp)[2] = 9; c->Esp += 0; return EXCEPTION_CONTINUE_EXECUTION; }
    if (x->ExceptionCode == EXCEPTION_SINGLE_STEP) { x_t0 = GetTickCount() | 1; if (c->Eip - g_delta >= FLO && c->Eip - g_delta < FHI) { static uint32_t ue; if (in_(c->Esp, ST_, STN)) { if (ue > c->Esp + 4 && in_(ue, ST_, STN)) memcpy((void *)c->Esp, SH + (c->Esp - (uint32_t)ST_), ue - c->Esp); ue = c->Esp; }  /* el aviso de excepcion pisa la pila bajo esp */ uint32_t q[8] = {c->Eax, c->Ecx, c->Edx, c->Ebx, c->Esp, c->Ebp, c->Esi, c->Edi}; pinta('X', c->Eip - g_delta, q, (uint32_t *)(c->ExtendedRegisters + 160)); } c->EFlags |= 0x100; return EXCEPTION_CONTINUE_EXECUTION; }
    if (in_arm || !x_t0) { muere(e); return 0; }
    if ((x->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && x->ExceptionInformation[0] == 8 && c->Eip == x->ExceptionInformation[1]) ||
        (x->ExceptionCode == EXCEPTION_BREAKPOINT && c->Eip - g_delta != 0 && func_at(c->Eip - g_delta) >= 0 && c->Eip - g_delta != cur_lo)) { if (!in_(c->Esp, ST_, STN)) xesp = 1; C.tgt = c->Eip + 5; c->Eip = (DWORD)h_common; return EXCEPTION_CONTINUE_EXECUTION; }
    if (!in_(c->Esp, ST_, STN)) xesp = 1; faulted = 1; fault_ip = c->Eip; c->Eip = (DWORD)x86_abort; return EXCEPTION_CONTINUE_EXECUTION;
}
static HANDLE HT; static DWORD WINAPI dog(LPVOID a) { (void)a; for (;;) { Sleep(200); DWORD t = x_t0; if (t && (int)(GetTickCount() - t) > (g_paso ? 8000 : 1200)) { SuspendThread(HT); CONTEXT c; c.ContextFlags = CONTEXT_CONTROL; GetThreadContext(HT, &c); if (x_t0 == t) { faulted = 4; fault_ip = c.Eip; c.Eip = (DWORD)x86_abort; SetThreadContext(HT, &c); } ResumeThread(HT); } } return 0; }
static uint8_t *tabla; static uint8_t *TX; static uint8_t (*orig)[5];
static void patch(uint32_t k, int on) {
    uint32_t a = F[k].lo; uint8_t *p = TX + (a - G.text_lo); uint32_t nx_ = F[k].hi - a; if (!on) { memcpy(p, orig[k], 5 < nx_ ? 5 : nx_); return; }
    if (nx_ >= 5) { int32_t rel_ = (int32_t)((uint32_t)h_stub - (uint32_t)(p + 5)); p[0] = 0xE8; memcpy(p + 1, &rel_, 4); } else p[0] = 0xCC;
}

static int called(uint32_t k) { return !tabla[k]; }

/* ---- lado ARM ---- */
static arm A; static uint8_t *CODE; static const tresult *RT; static int skip_; static uint32_t badk, agar;
static int in(uint32_t a, uint32_t n, const uint8_t *b, uint32_t m) { return a >= (uint32_t)b && a + n <= (uint32_t)b + m; }
int arm_valid(uint32_t a, uint32_t n, int wr) {
    if (in(a, n, SB, SBN) || in(a, n, ST_, STN) || in(a, n, DATA, DATAn) || in(a, n, (uint8_t *)g_fs, 64)) return 1;
    if (!wr && (in(a, n, CODE, RT->len) || in(a, n, img.base, img.size))) return 1;
    if (a < 0x10000 || a + n < a) return 0;
    MEMORY_BASIC_INFORMATION b; if (!VirtualQuery((void *)a, &b, sizeof b) || b.State != MEM_COMMIT || (b.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || a + n > (uint32_t)b.BaseAddress + b.RegionSize) return 0;
    if (wr) { if (b.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE)) skip_ = 1; return 0; }
    return 1;
}
static const uint8_t XM[8] = {0, 2, 1, 4, 13, 7, 5, 6}; static uint8_t *cov;
static void tox(uint32_t *r) { for (int i = 0; i < 8; i++) r[i] = A.r[XM[i]]; }
static void fromx(const uint32_t *r) { for (int i = 0; i < 8; i++) A.r[XM[i]] = r[i]; }
static int slow_;
static int zona(uint32_t a, uint32_t n) { return in(a, n, SB, SBN) || in(a, n, ST_, STN) || in(a, n, DATA, DATAn); }
/* 1: vuelve; 0: fallo de memoria en *kf; 2: demasiadas llamadas; 3: trampa; <0: error del traductor */
static int arm_run(uint32_t *kf) {
    uint32_t steps = 0; static dstate s;
    for (;;) {
        if (A.r[15] == 0xE0000000u || A.r[15] == 0xE0000001u) return 1;
        uint32_t o = (A.r[15] & ~1u) - (uint32_t)CODE; if (o >= RT->len) { agar = 1; *kf = 0; return A.r[15] == 0 ? 3 : 0; }
        cov[x86_of(o)] = 1; if (g_paso) { static uint32_t ul; uint32_t q[8], z = x86_ins(x86_of(o))->a; if (z != ul) { tox(q); pinta('A', z, q, (uint32_t *)A.f.q); ul = z; } } if (++steps > 150000) { skip_ = 2; return 0; }
        uint32_t b0 = A.bad; int e = arm_step(&A); if (A.bad && !b0) badk = x86_ins(x86_of(o))->a; if (!e) continue; *kf = x86_of(o);
        if (e == A_FAULT) return 0; if (e != A_BL) return -1;
        uint32_t a = 0, b = RT->nfx; while (a < b) { uint32_t m = (a + b) / 2; if (RT->fx[m].off < o) a = m + 1; else b = m; }
        if (a >= RT->nfx || RT->fx[a].off != o) { arm_branch(&A); continue; }
        uint32_t x = RT->fx[a].ext, r[8]; int link = CODE[o + 3] >> 6 & 1; if (link) A.r[14] = (A.r[15] + 4) | 1;
        if (X_KIND(x) == X_HELP && X_IDX(x) != H_ICALL) {
            uint32_t d = A.r[3]; int h = (int)X_IDX(x); A.r[15] += 4;
            if (h == H_TRAP) return 3;
            /* ensucian lo mismo que las de dasm.S; r9 lo pisa siempre el salto intermedio (directo.c, isla) */
            A.r[9] = 0xdeadbee4;
            if (h == H_CVTT) { A.r[3] = CVTT(A.f.d[16]); A.r[12] = 0xdeadbee2; A.f.q[17] = 0x7ff7dead7ff7deadull; A.n = !A.n; A.z = !A.z; A.c = !A.c; A.v = !A.v; continue; }
            if (h == H_SLOW) { uint32_t w = LD32(A.r[15]); uint32_t esc = w & 0xff, mrm = w >> 8 & 0xff;
                if (!(w >> 24 & 3) && ((esc >= 0xA4 && esc <= 0xA7) || (esc >= 0xAA && esc <= 0xAF))) {  /* cadenas: todo el tramo tiene que caer en zonas conocidas */
                    uint32_t c = (w >> 28 & 3) ? A.r[2] : 1, q = c * (esc & 1 ? 4 : 1); int src = esc < 0xA8 || esc == 0xAC || esc == 0xAD, dst = esc != 0xAC && esc != 0xAD;
                    if (c && (c > 0x100000 || (src && !zona(A.r[5], q)) || (dst && !zona(A.r[6], q)))) { skip_ = 1; return 0; }
                } else if (mrm < 0xC0 && ((w >> 24 & 3) || esc >= 0xD8) && !(esc >= 0xE0 && (esc & 0xF8) != 0xD8 && !(w >> 24 & 3)) && d > 0xffff && !arm_valid(d, 1, 0)) return 0;
                A.r[15] += 4; slow_ = 1; memcpy(s.r, A.r, 64); s.cpsr = A.n << 31 | A.z << 30 | A.c << 29 | A.v << 28; memcpy(s.x, A.f.q, 128);
                int q = dslow(&s, w, d); slow_ = 0; if (q == 1) return 3; if (q == 2) return 0; memcpy(A.r, s.r, 60); A.n = s.cpsr >> 31; A.z = s.cpsr >> 30 & 1; A.c = s.cpsr >> 29 & 1; A.v = s.cpsr >> 28 & 1; memcpy(A.f.q, s.x, 128); A.r[3] = 0xdeadbeef; A.r[12] = 0xdeadbee1; continue; }
            int n = h == H_FLD64 || h == H_FSTP64 ? 8 : 4; if (!arm_valid(d, (uint32_t)n, h >= H_FSTP64)) return 0;
            switch (h) { case H_FLD64: FPUSH(LDD(d)); break; case H_FLD32: FPUSH(LDF(d)); break; case H_FSTP64: STD(d, ST(0)); FPOP(); break; case H_FSTP32: STF(d, (float)ST(0)); FPOP(); break; }
            A.r[8] = 0xdeadbee3; A.r[9] = 0xdeadbee4; A.r[12] = 0xdeadbee5; A.f.q[16] = 0x7ff7dead7ff7deadull; continue;
        }
        uint32_t t, ret; int dir = 1;
        if (X_KIND(x) == X_FUNC) { if (F[X_IDX(x)].lo == cur_lo && link) { A.r[15] = (uint32_t)CODE; continue; } t = F[X_IDX(x)].lo + g_delta; }
        else if (X_KIND(x) == X_NAT) t = N[X_IDX(x)].a + g_delta; else { t = norm(A.r[3]); dir = t - g_delta >= G.text_lo && t - g_delta < G.text_hi && func_at(t - g_delta) >= 0; }
        if (x & X_SKIP) { ret = LD32(A.r[13]); } else { A.r[13] -= 4; ret = A.r[14]; }
        int fp; double fv; tox(r); if (callfx(t, dir, *kf, r, (X128 *)A.f.q, &fp, &fv, (ret & ~1u) == 0xE0000000u)) return 2; fromx(r); if (fp) FPUSH(fv);
        A.r[3] = 0xdeadbeef; A.r[8] = A.r[9] = A.r[12] = 0xdeadbee1; A.r[15] = ret;
        if ((ret & ~1u) != 0xE0000000u && !in(ret & ~1u, 2, CODE, RT->len)) return 0;
    }
}
static int xdiff(const X128 *a, const X128 *b, int wide) {
    if (!wide && a->u[0] == b->u[0] && !b->u[1]) return 0;  /* movss deja a cero 32-63 en x86: solo importa si se lee como 64 bits */
    for (int i = 0; i < (wide ? 2 : 1); i++) if (a->q[i] != b->q[i]) { if (a->d[i] != a->d[i] && b->d[i] != b->d[i]) continue; int f = 0; for (int j = 2 * i; j < 2 * i + 2; j++) if (a->u[j] != b->u[j] && !(a->f[j] != a->f[j] && b->f[j] != b->f[j])) f = 1; if (f) return 1; } return 0;
}
/* una direccion de vuelta leida como dato (la llamada simulada no quito los argumentos que tocaba) difiere por construccion */
static int vuelta(uint32_t a, uint32_t x) { return x == (uint32_t)x86_done || (x - g_delta > FLO && x - g_delta < FHI) || (a & ~1u) == 0xE0000000u || (a - (uint32_t)CODE < RT->len); }
static uint32_t PK; extern int emit_packed(void); extern int emit_lahf(void);
static const char *RN[8] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
static int cmpent(const logent *a, const logent *b, char *m, uint32_t eaxmask) {
    if (a->tgt != b->tgt) { sprintf(m, "destino ARM %x y x86 %x", a->tgt - g_delta, b->tgt - g_delta); return 1; }
    for (int i = 0; i < 8; i++) if (((a->r[i] ^ b->r[i]) & (i ? ~0u : eaxmask)) && !vuelta(a->r[i], b->r[i])) { sprintf(m, "%s ARM %x y x86 %x", RN[i], a->r[i], b->r[i]); return 1; }
    if (a->k == b->k) for (uint32_t i = 0; i < a->narg; i++) if (a->arg[i] != b->arg[i] && !vuelta(a->arg[i], b->arg[i]) && a->arg[i] != 0xE0000001u && a->arg[i] != ~0u && !(eaxmask != ~0u && !((a->arg[i] ^ b->arg[i]) & eaxmask))) { sprintf(m, "arg%u ARM %x y x86 %x", i, a->arg[i], b->arg[i]); return 1; }
    for (int i = 0; i < 8; i++) if (xdiff(&a->x[i], &b->x[i], (int)PK)) { sprintf(m, "xmm%d ARM %08x%08x_%08x%08x y x86 %08x%08x_%08x%08x", i, a->x[i].u[3], a->x[i].u[2], a->x[i].u[1], a->x[i].u[0], b->x[i].u[3], b->x[i].u[2], b->x[i].u[1], b->x[i].u[0]); return 1; }
    return 0;
}
static int cmpmem(const uint8_t *a, const uint8_t *b, uint32_t n, const char *z, char *m) {
    if (!memcmp(a, b, n)) return 0;
    for (uint32_t i = 0; i + 4 <= n; i += 4) if (memcmp(a + i, b + i, 4)) { uint32_t x, y; memcpy(&x, a + i, 4); memcpy(&y, b + i, 4); float f, g; memcpy(&f, &x, 4); memcpy(&g, &y, 4); double p, q; memcpy(&p, a + (i & ~7u), 8); memcpy(&q, b + (i & ~7u), 8);
        if (vuelta(x, y) || (f != f && g != g) || (p != p && q != q)) continue; sprintf(m, "memoria %s+%x ARM %x y x86 %x", z, i, x, y); return 1; } return 0;
}
static uint8_t *alloc_img(uint32_t n) { return VirtualAlloc(0, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }

static int ac_; static char **av_;
static DWORD WINAPI work(LPVOID z) {
    (void)z; char **av = av_; load(av[1], av[2], av[3]); uint32_t part = strtoul(av[5], 0, 0), parts = strtoul(av[6], 0, 0), seeds = strtoul(av[7], 0, 0), only = ac_ > 8 ? strtoul(av[8], 0, 16) : 0;
    g_paso = getenv("PASO") != 0; if (g_paso) setvbuf(stdout, 0, _IONBF, 0); HT = OpenThread(THREAD_ALL_ACCESS, 0, GetCurrentThreadId()); CreateThread(0, 0, dog, 0, 0, 0);
    if (img_load(G.file, G.size, alloc_img, &img)) return 1;
    POP = malloc(4 * (size_t)(G.text_hi - G.text_lo)); memset(POP, 255, 4 * (size_t)(G.text_hi - G.text_lo)); { FILE *f = fopen(av[4], "r"); char l[256]; while (fgets(l, sizeof l, f)) { char *p; uint32_t a = strtoul(l, &p, 16); if (*p == ' ' && p[1] != '-') POP[a - G.text_lo] = (int)strtoul(p, 0, 10); } fclose(f); }
    /* 'funciones' que en realidad son tablas de bytes o de saltos dentro de .text: no se parchean */
    tabla = calloc(nf, 1); for (uint32_t k = 0; k < nf; k++) if (!F[k].gml) { tresult q; if (translate(&G, F[k].lo, F[k].hi, 0, &q)) continue; for (uint32_t j = 0; j < q.nins; j++) { const x86ins *i = x86_ins(j); const opnd *o = i->d.kind == K_MEM ? &i->d : &i->s; if (o->kind == K_MEM && o->reloc && o->v >= G.text_lo && o->v < G.text_hi) { if (func_at(o->v) >= 0) tabla[func_at(o->v)] = 1; uint32_t a = o->v & ~3u; for (uint32_t z = a > 256 ? a - 256 : 0; z < a + 256; z++) if (z >= F[k].hi && func_at(z) >= 0 && (z & 15) && z < a + 64 && POP[z - G.text_lo] < 0) tabla[func_at(z)] = 1; } } }
    TX = img.base + (G.text_lo - G.base); DATA = img.base + (0x5ef5000 - G.base); DATAn = 0x6285110 - 0x5ef5000 > 0x3d0000 ? 0x3d0000 : 0x390000; DWORD od; VirtualProtect(TX, G.text_hi - G.text_lo, PAGE_EXECUTE_READWRITE, &od);
    DATAn = 0x62c5110 - 0x5ef5000;
    orig = malloc(5 * nf); for (uint32_t k = 0; k < nf; k++) memcpy(orig[k], TX + (F[k].lo - G.text_lo), 5); for (uint32_t k = 0; k < nf; k++) if (called(k)) patch(k, 1);
    uint8_t *q = VirtualAlloc(0, SBN + 0x20000, MEM_RESERVE, PAGE_READWRITE); SB = VirtualAlloc(q + 0x10000, SBN, MEM_COMMIT, PAGE_READWRITE); SBm = malloc(SBN); SBa = malloc(SBN); STm = malloc(STN); SH = malloc(STN); DATAm = malloc(DATAn); DATAa = malloc(DATAn);
    uint8_t *st = alloca(STN + 4096); for (int i = STN; i >= 0; i -= 4096) ((volatile uint8_t *)st)[i] = 0; ST_ = (uint8_t *)(((uint32_t)st + 4095) & ~4095u); ESP0 = (uint32_t)ST_ + STN - 0x2000;
    rs = 12345; for (uint32_t i = 0; i < DATAn; i += 4) if (!LD32((uint32_t)DATA + i)) ST32((uint32_t)DATA + i, val()); memcpy(DATAm, DATA, DATAn);
    CODE = VirtualAlloc(0, 16 << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); AddVectoredExceptionHandler(1, veh); SetUnhandledExceptionFilter(muere); cov = malloc(4 << 20);
    uint32_t teb[16]; for (int i = 0; i < 16; i++) teb[i] = __readfsdword(4 * i);
    uint32_t interior = getenv("INTERIOR") ? strtoul(getenv("INTERIOR"), 0, 0) : 0; extern int x86_todo; x86_todo = interior != 0; uint32_t desde = getenv("DESDE") ? strtoul(getenv("DESDE"), 0, 0) : 0; FILE *pos = getenv("POS") ? fopen(getenv("POS"), "w") : 0; uint32_t nsk[4] = {0}; uint32_t nfun = 0, nok = 0, nbad = 0, runs = 0, full = 0, skipped = 0, flts = 0; uint64_t covn = 0, covt = 0, steps = 0; tresult r; char m[256];
    for (uint32_t k = 0; k < nf; k++) {
        if (only ? F[k].lo != only : k % parts != part || k < desde) continue;
        if (pos) { rewind(pos); fprintf(pos, "%u %x TOT %u %u %u %u %u %u %u %llu %llu %llu\n", k, F[k].lo, nfun, nok, nbad, runs, full, flts, skipped, covn, covt, steps); fflush(pos); }
        if (translate(&G, F[k].lo, F[k].hi, F[k].gml, &r)) { printf("%x: no se traduce\n", F[k].lo); continue; }
        if (r.len > (16u << 20)) continue; memcpy(CODE, r.code, r.len); RT = &r; cur_lo = F[k].lo; FLO = cur_lo; FHI = F[k].hi; nfun++; memset(cov, 0, r.nins + 1); PK = (uint32_t)emit_packed(); uint32_t em = emit_lahf() ? ~0xff00u : ~0u; patch(k, 0); int bad = 0;
        uint32_t ns = r.nins > 30000 ? (seeds + 3) / 4 : seeds, ent = 0, eoff = 0, nint = interior;  /* INTERIOR=n: ademas, hasta n entradas en bloques aun sin cubrir */
        for (seed = 1; seed <= ns + interior && !bad; seed++) {
            if (seed > ns) { uint32_t t = 0; rs = seed * 77777u + cur_lo; rnd(); if (r.nins < 2) break; for (eoff = 0; t < 40 && !eoff; t++) { ent = rnd() % r.nins; for (uint32_t z = 0; z < 60 && ent < r.nins && !((eoff = x86_bloque(ent)) && !cov[ent]); z++, eoff = 0) ent++; } if (getenv("VERINT")) printf("int s%u ent %u eoff %x n %u\n", seed, ent, eoff, r.nins); if (!eoff) break; }
            rs = seed * 2654435761u + 77; rnd(); { static const uint8_t PP[4] = {180, 250, 235, 215}; PTR = PP[seed & 3]; } fillmem(SBm, SBN); fillmem(STm, STN); memcpy(SB, SBm, SBN); memcpy(ST_, STm, STN);
            uint32_t r0[8]; for (int i = 0; i < 8; i++) r0[i] = val(); r0[ESP] = ESP0; if (seed & 1) r0[ECX] = (uint32_t)SB + 0x5000; if (eoff) { r0[ESP] = ESP0 - 0x1800; r0[EBP] = ESP0 - 4; ST32(ESP0, 0xE0000001u); } X128 x0[8]; for (int i = 0; i < 8; i++) { x0[i].d[0] = dval(); x0[i].d[1] = dval(); } if (getenv("ANG")) { float g = (float)(((int)seed * 7 - 900) * atof(getenv("ANG")) * 3.14159265358979 / 180); x0[0].d[0] = g; x0[0].d[1] = 0; for (int i = 0; i < 4; i += 2) { double y = i ? -3.25 * seed : 1.5 * seed; ST32(ESP0 + 4 + 4 * i, 0); if (getenv("ANGF")) { STF(ESP0 + 4 + 2 * i, (float)(i ? seed * 7 - 900.0 : 10)); STF(ESP0 + 8 + 2 * i, (float)(seed * 3.5)); } else STD(ESP0 + 4 + 4 * i, y); } memcpy(STm, ST_, STN); }
            /* ARM */
            memset(&A, 0, sizeof A); fromx(r0); memcpy(A.f.q, x0, 128); A.r[10] = (uint32_t)g_fs; A.r[11] = g_delta; memcpy(g_fs, teb, 64); g_fs[10] = (uint32_t)&g_mxcsr; g_fs[15] = (uint32_t)&g_fpucw; g_fs[3] = (uint32_t)&g_ftop; g_fs[5] = (uint32_t)g_fpr; g_fs[7] = (uint32_t)&g_fsw; g_ftop = g_fsw = 0; g_fpucw = 0x27F; memset(g_fpr, 0, sizeof g_fpr); L = LA; nl = &na; na = 0; skip_ = 0; agar = 0;
            A.r[13] = eoff ? r0[ESP] : ESP0 + 4; A.r[14] = 0xE0000001u; A.r[15] = (uint32_t)CODE + eoff; static uint32_t kf; kf = 0; int ra; in_arm = 1; if (setjmp(JB)) { ra = 0; if (!slow_) skip_ = 3; slow_ = 0; } else ra = arm_run(&kf); in_arm = 0; steps += A.steps; runs++;
            if (A.bad && !agar) { printf("%x s%u: ARM no valido (alineacion o bx) %x\n", cur_lo, seed, badk); bad = 1; }
            if (ra < 0) { uint32_t p = A.r[15]; printf("%x s%u: ARM desconocido %04x %04x en +%x (x86 %x)\n", cur_lo, seed, LD16(p), LD16(p + 2), p - (uint32_t)CODE, x86_ins(kf)->a); bad = 1; }
            uint32_t ar[8]; tox(ar); memcpy(SBa, SB, SBN); memcpy(DATAa, DATA, DATAn); uint32_t stk[64]; memcpy(stk, (void *)(ESP0 + 4), 256); arm A2 = A; uint32_t fs0 = g_fs[0]; uint32_t g_ftop0 = g_ftop; double st0 = g_ftop ? ST(0) : 0;
            memcpy(SB, SBm, SBN); memcpy(DATA, DATAm, DATAn); memcpy(ST_, STm, STN); if (g_paso) memcpy(SH, STm, STN); if (skip_ || ra < 0) { if (skip_ == 3 && getenv("VEREX")) printf("%x s%u: excepcion en el banco eip %x dir %x arm+%x\n", cur_lo, seed, exip, exad, A.r[15] - (uint32_t)CODE); skipped++; nsk[skip_ & 3]++; continue; }
            /* x86 */
            memcpy(C.r, r0, 32); memcpy(C.x, x0, 128); C.eip = (eoff ? x86_ins(ent)->a : cur_lo) + g_delta; ST32(ESP0, (uint32_t)x86_done); L = LX; nl = &nx; nx = 0; faulted = 0; xgar = 0; xesp = 0; fault_ip = 0; x_t0 = GetTickCount() | 1; int rx = x86_run(); x_t0 = 0; uint32_t fsx = __readfsdword(0); __writefsdword(0, teb[0]);
            if (getenv("TRAZA")) for (uint32_t j = 0; j < na || j < nx; j++) for (int z = 0; z < 2; z++) if (j < (z ? nx : na)) { logent *e = z ? &LX[j] : &LA[j]; printf("  %s %u %x en %x:", z ? "x86" : "ARM", j, e->tgt - g_delta, x86_ins(e->k) ? x86_ins(e->k)->a : 0); for (int i = 0; i < 8; i++) printf(" %x", e->r[i]); printf(" |"); for (uint32_t i = 0; i < e->narg; i++) printf(" %x", e->arg[i]); printf("\n"); }
            if (getenv("TRAZA")) for (uint32_t i = 0, z = 0; i < SBN && z < 24; i += 4) { uint32_t a = LD32((uint32_t)SBa + i), b = LD32((uint32_t)SB + i), o = LD32((uint32_t)SBm + i); if (a != b) { z++; printf("  zona+%x ARM %x x86 %x antes %x\n", i, a, b, o); } }
            /* comparar */
            m[0] = 0; const char *w = 0; uint32_t at = 0;
            for (uint32_t j = 0; j < na && j < nx && !w; j++) if (cmpent(&LA[j], &LX[j], m, em)) { w = "llamada"; at = LX[j].k; }
            if (!w && agar && nx == na + 1) { nx = na; rx = 0; }
            if (!w && na != nx) { sprintf(m, "ARM %u llamadas (fin %d en %x), x86 %u (fin %d, fallo %d en %x)", na, ra, x86_ins(kf) ? x86_ins(kf)->a : 0, nx, rx, faulted, fault_ip - g_delta); w = "llamadas"; }
            if (!w && ra == 1 && rx == 1) {
                full++; for (int i = 0; i < 8 && !w; i++) if (i != ECX && i != EDX && ((ar[i] ^ C.r[i]) & (i ? ~0u : em)) && !vuelta(ar[i], C.r[i])) { sprintf(m, "%s ARM %x y x86 %x", RN[i], ar[i], C.r[i]); w = "final"; }
                if (!w && getenv("ANG") && memcmp(&A2.f.q[0], &C.x[0], 8)) { double p, q; memcpy(&p, &A2.f.q[0], 8); memcpy(&q, &C.x[0], 8); sprintf(m, "xmm0 ARM %.17g y x86 %.17g", p, q); w = "final"; }
                if (!w && getenv("ANG") && C.pushfp && g_ftop0) { double q = C.fpv; if (memcmp(&st0, &q, 8)) { sprintf(m, "st0 ARM %.17g y x86 %.17g", st0, q); w = "final"; } }
                if (!w && fs0 != fsx) { sprintf(m, "fs:0 ARM %x y x86 %x", fs0, fsx); w = "final"; }
                if (!w && cmpmem((uint8_t *)stk, (void *)(ESP0 + 4), 256, "pila", m)) w = "final"; (void)A2;
            } else if (!w && (ra == 1) != (rx == 1)) { sprintf(m, "ARM fin %d en %x, x86 fin %d fallo %d en %x", ra, x86_ins(kf) ? x86_ins(kf)->a : 0, rx, faulted, fault_ip - g_delta); w = "fin"; }
            else if (!w) { flts++; if (faulted == 1 && ra == 0 && x86_ins(kf) && k_at(fault_ip) != kf && inrange_(fault_ip - g_delta, F[k].lo, F[k].hi)) { sprintf(m, "fallo en ARM %x y en x86 %x", x86_ins(kf)->a, fault_ip - g_delta); w = "fallo"; } }
            if (!w && ra != 2 && !xesp && cmpmem(SBa, SB, SBN, "zona", m)) w = "final"; if (!w && ra != 2 && cmpmem(DATAa, DATA, DATAn, "datos", m)) w = "final";
            if (w) { printf("%x s%u %s: %s", cur_lo, seed, w, m); if (eoff) printf(" [desde %x]", x86_ins(ent)->a); if (at) printf(" (llamada en %x)", x86_ins(at) ? x86_ins(at)->a : 0); printf("\n"); bad = 1; }
            memcpy(DATA, DATAm, DATAn);
        }
        if (called(k)) patch(k, 1); if (bad) nbad++; else nok++; for (uint32_t j = 0; j < r.nins; j++) covn += cov[j]; covt += r.nins; fflush(stdout);
    }
    printf("TOT %u %u %u %u %u %u %u %llu %llu %llu\n", nfun, nok, nbad, runs, full, flts, skipped, covn, covt, steps);
    printf("RESUMEN funciones %u iguales %u distintas %u; ejecuciones %u (%u hasta el final, %u con fallo de memoria igual, %u sin comparar: escribe fuera %u, largas %u, excepcion %u); instrucciones x86 cubiertas %llu de %llu; pasos ARM %llu\n", nfun, nok, nbad, runs, full, flts, skipped, nsk[1], nsk[2], nsk[3], covn, covt, steps);
    fflush(stdout); ExitProcess(0); return 0;
}
int main(int ac, char **av) { ac_ = ac; av_ = av; if (ac < 8) return 2; WaitForSingleObject(CreateThread(0, 64u << 20, work, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0), INFINITE); return 0; }
