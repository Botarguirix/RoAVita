/* Banco del runtime nativo (roadmap 9.4): en la Vita (o en Linux para probarlo).
   Para cada caso de tools/test_rtn (vita_casos.bin: ref.py vitaprep) ejecuta:
     T = la funcion ORIGINAL traducida por x86c.py (work/vita_rtn/rt_orig.c, deriva del juego)
     N = la version nativa (tools/rt_native.c); sus delegaciones van a la traducida
   y escribe res_T.bin / res_N.bin (formato RES de ref.py, direcciones devueltas a A0) y
   tiempos.txt. La comparacion con el x86 real se hace en el PC: ref.py vita.
   Archivos de entrada: casos.bin y rdata.bin (2 paginas de .rdata del exe: 0x57BD000 y 0x5A33000).
   En Linux, compilar con -no-pie: FS() y los punteros del juego son de 32 bits. */
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt_native.h"

#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#include <malloc.h>
#define DIN "app0:"
#define DOUT "ux0:data/rivals_rtn/"
static uint64_t now_us(void) { return sceKernelGetProcessTimeWide(); }
static void *alloc32(size_t n) { return memalign(4096, n); }
#else
#define _GNU_SOURCE
#include <sys/mman.h>
#include <time.h>
#define DIN "work/test_rtn/"
#define DOUT "work/test_rtn/"
static uint64_t now_us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000ull + t.tv_nsec / 1000; }
static void *alloc32(size_t n) { return mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0); }
#endif

#define ARENA 256
#define A0 0x10000000u
#define RDATA_LO 0x57BD000u
/* hasta la pagina de .data con la cookie de /GS (0x5FC36C0): SET_RValue_Array la lee y la
   guarda en su marco (nunca la comprueba), asi que vale con ceros */
#define RDATA_N (0x5FC4000u - RDATA_LO)

uint32_t g_esp, g_delta, g_fs[16], g_fpucw = 0x27F;
double g_fpr[8];
uint32_t g_ftop, g_fsw;
static jmp_buf jb;
static uint32_t trap, nlog, lg[16];
void TRAP(uint32_t a) { trap = a ? a : 1; longjmp(jb, 1); }
void UNIMPL(uint32_t a) { trap = a ? a : 1; longjmp(jb, 1); }
static uint64_t trapfn(uint32_t e, uint32_t c, uint32_t d) { (void)e; (void)c; (void)d; TRAP(0xD15); return 0; }
xfn dispatch(uint32_t a) { (void)a; return trapfn; }  /* destructor virtual de un PTR: fuera del banco */

static void logit(uint32_t t, uint32_t a) { if (nlog < 8) { lg[2 * nlog] = t; lg[2 * nlog + 1] = a; } nlog++; }
void yy_mm_lock(uint32_t sp) { (void)sp; logit(1, 0); }
void yy_mm_unlock(uint32_t sp) { (void)sp; logit(2, 0); }
void yy_free(uint32_t sp, uint32_t p) { (void)sp; logit(3, p); }
void yy_delete(uint32_t sp, uint32_t p) { (void)sp; logit(4, p); }
/* reservas: como los ganchos de ref.py (new -> A0+0xC0 o 0, Alloc -> A0+0xD0) */
static uint32_t new_fail;
static uint32_t rel(uint32_t v);
uint32_t yy_new(uint32_t sp, uint32_t n) { (void)sp; logit(5, n); return new_fail ? 0 : rel(0x100000C0u); }
uint32_t yy_alloc(uint32_t sp, uint32_t n) { (void)sp; logit(6, n); return rel(0x100000D0u); }

/* Externas de las originales traducidas: el gestor de memoria se registra igual que en ref.py;
   el resto (YYError, strings, GC, suma generica, __dtol3/__ltod3 con convenio xmm0) sale del banco. */
#define RET4 g_esp = esp + 4
uint64_t rt_5553510(uint32_t esp, uint32_t ecx, uint32_t edx) { logit(1, 0); RET4; return 0; }
uint64_t rt_5554c50(uint32_t esp, uint32_t ecx, uint32_t edx) { logit(2, 0); RET4; return 0; }
uint64_t rt_5558eb0(uint32_t esp, uint32_t ecx, uint32_t edx) { logit(3, LD32(esp + 4)); RET4; return 0; }
uint64_t rt_552cf70(uint32_t esp, uint32_t ecx, uint32_t edx) { logit(4, LD32(esp + 4)); RET4; return 0; }
uint64_t rt_57af765(uint32_t esp, uint32_t ecx, uint32_t edx) { RET4; return yy_new(esp, LD32(esp + 4)); }   /* operator new */
uint64_t rt_559c640(uint32_t esp, uint32_t ecx, uint32_t edx) { RET4; return yy_alloc(esp, LD32(esp + 4)); } /* MemoryManager::Alloc */
uint64_t rt_559d180(uint32_t esp, uint32_t ecx, uint32_t edx) { RET4; return 0; }  /* candado vacio (ret) */
uint64_t rt_559d170(uint32_t esp, uint32_t ecx, uint32_t edx) { RET4; return 0; }
uint64_t rt_577dd60(uint32_t esp, uint32_t ecx, uint32_t edx) { uint32_t d = LD32(esp + 4); memmove(P(d), P(LD32(esp + 8)), LD32(esp + 12)); RET4; return d; } /* memcpy */
#define OUT(n) uint64_t n(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)esp; (void)ecx; (void)edx; TRAP(0xE47); return 0; }
OUT(rt_408890) OUT(rt_5541b00) OUT(rt_5542150) OUT(rt_55421a0) OUT(rt_5542200) OUT(rt_5544190)
OUT(rt_55442e0) OUT(rt_5549940) OUT(rt_554a830) OUT(rt_554a9e0) OUT(rt_554aa70) OUT(rt_554aaa0)
OUT(rt_55522e0) OUT(rt_5570ac0) OUT(rt_57af9d0) OUT(rt_57afad0)
/* fase 3: copia del array (copy-on-write), gestor de memoria (Alloc/ReAlloc/Free), operator delete */
OUT(rt_55566b0) OUT(rt_559c800) OUT(rt_559cbe0) OUT(rt_57af795)
/* fase 4: concatenar strings, conversion a string, INT64_RValue, repetir un string */
OUT(rt_5549730) OUT(rt_55499d0) OUT(rt_55576c0) OUT(rt_5558bb0)

/* Originales traducidas (rt_orig.c) y, para las delegaciones de las nativas, rt_X = f_X */
#define F(x) uint64_t f_##x(uint32_t, uint32_t, uint32_t); \
    uint64_t rt_##x(uint32_t esp, uint32_t ecx, uint32_t edx) { return f_##x(esp, ecx, edx); }
F(401680) F(401870) F(5557a60) F(55575c0) F(5556250) F(408350) F(453880) F(5577260) F(408290) F(5555f00)
F(4084b0) F(408d20) F(441fd0) F(408070) F(408610) F(441c20) F(441ea0) F(441d70) F(554a750)

#pragma pack(push, 1)
typedef struct { uint32_t func, ecx, edx, nargs, args[4]; uint8_t arena[ARENA]; } Case;
typedef struct { uint32_t eax, edx; double st0; uint32_t fallback, pop, nlog, log[16]; uint8_t arena[ARENA]; } Res;
#pragma pack(pop)

static const struct { uint32_t addr; xfn t, n; uint32_t pop; const char *name; } FN[] = {
    {0x401680, f_401680, rtn_401680_slow, RTN_POP_401680, "free"},
    {0x401870, f_401870, rtn_401870_slow, RTN_POP_401870, "copy"},
    {0x5557a60, f_5557a60, rtn_5557a60_slow, RTN_POP_5557a60, "real"},
    {0x55575c0, f_55575c0, rtn_55575c0_slow, RTN_POP_55575c0, "int32"},
    {0x5556250, f_5556250, rtn_5556250_slow, RTN_POP_5556250, "bool"},
    {0x408350, f_408350, rtn_408350_slow, RTN_POP_408350, "addi"},
    {0x453880, f_453880, rtn_453880_slow, RTN_POP_453880, "plus"},
    {0x5577260, f_5577260, rtn_5577260_slow, RTN_POP_5577260, "cmp"},
    {0x408290, f_408290, rtn_408290_slow, RTN_POP_408290, "aget"},
    {0x5555f00, f_5555f00, rtn_5555f00_slow, RTN_POP_5555f00, "aset"},
    {0x4084b0, f_4084b0, rtn_4084b0_slow, RTN_POP_4084b0, "addrv"},
    {0x408d20, f_408d20, rtn_408d20_slow, RTN_POP_408d20, "subrv"},
    {0x441fd0, f_441fd0, rtn_441fd0_slow, RTN_POP_441fd0, "mulrv"},
    {0x408070, f_408070, rtn_408070_slow, RTN_POP_408070, "plusrv"},
    {0x408610, f_408610, rtn_408610_slow, RTN_POP_408610, "minusrv"},
    {0x441c20, f_441c20, rtn_441c20_slow, RTN_POP_441c20, "mulri"},
    {0x441ea0, f_441ea0, rtn_441ea0_slow, RTN_POP_441ea0, "mulir"},
    {0x441d70, f_441d70, rtn_441d70_slow, RTN_POP_441d70, "minusir"},
    {0x554a750, f_554a750, rtn_554a750_slow, RTN_POP_554a750, "mkstr"},
};
#define NFN (sizeof FN / sizeof FN[0])

static uint8_t *arena, *stack;
static uint32_t AB, STK;
static uint32_t rel(uint32_t v) { return (v >= A0 && v < A0 + 0x1000) ? v - A0 + AB : v; }
static uint32_t unrel(uint32_t v) { return (v >= AB && v < AB + 0x1000) ? v - AB + A0 : v; }
static void load(const Case *c) {
    memcpy(arena, c->arena, ARENA);
    for (int i = 0; i < ARENA; i += 4) { uint32_t v; memcpy(&v, arena + i, 4); v = rel(v); memcpy(arena + i, &v, 4); }
    for (int i = 0; i < 4; i++) ST32(STK + 4 * i, rel(c->args[i]));
}
/* native = 0: original traducida (f_X, con hueco de vuelta); 1: nativa */
static int run(const Case *c, int k, int native, Res *r, int keep) {
    load(c);
    new_fail = c->func == 0x554a750u && c->args[3] == 1;
    trap = nlog = 0; memset(lg, 0, sizeof lg); g_st0 = 0; g_fs[0] = 0xFFFFFFFFu;
    uint64_t x = 0;
    if (setjmp(jb) == 0) {
        if (native) x = FN[k].n(STK, rel(c->ecx), c->edx);
        else { g_esp = 0; x = FN[k].t(STK - 4, rel(c->ecx), c->edx); }
    }
    if (!keep) return trap;
    memset(r, 0, sizeof *r);
    r->eax = unrel((uint32_t)x); r->edx = (uint32_t)(x >> 32); r->st0 = g_st0;
    r->fallback = trap ? 2 : 0;
    r->pop = native ? FN[k].pop : g_esp - STK;
    r->nlog = nlog;
    for (int i = 0; i < 16; i++) r->log[i] = unrel(lg[i]);
    for (int i = 0; i < ARENA; i += 4) { uint32_t v; memcpy(&v, arena + i, 4); v = unrel(v); memcpy(r->arena + i, &v, 4); }
    return trap;
}

int main(void) {
    FILE *f = fopen(DIN "vita_casos.bin", "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    int n = sz / sizeof(Case);
    Case *cs = malloc(sz); fread(cs, sizeof(Case), n, f); fclose(f);
    uint8_t *img = alloc32(RDATA_N);
    memset(img, 0, RDATA_N);
    f = fopen(DIN "rdata.bin", "rb");
    if (!f) return 2;
    fread(img, 1, 0x1000, f); fread(img + (0x5A33000u - RDATA_LO), 1, 0x1000, f); fclose(f);
    g_delta = (uint32_t)(uintptr_t)img - RDATA_LO;
    arena = alloc32(0x1000); stack = alloc32(0x4000);
    AB = (uint32_t)(uintptr_t)arena; STK = (uint32_t)(uintptr_t)stack + 0x3000;
#ifdef __vita__
    sceIoMkdir("ux0:data/rivals_rtn", 0777);
#endif
#ifdef __arm__
    uint32_t fpscr0; __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr0));
#else
    uint32_t fpscr0 = 0;
#endif
    Res r;
#ifndef __vita__
    int dbg = getenv("BANCO_DEBUG") != NULL;
    if (dbg) fprintf(stderr, "n=%d arena=%x pila=%x delta=%x\n", n, AB, STK, g_delta);
#endif
    /* pasada 0: FPSCR tal como lo deja el sistema; pasada 1: con el bit FZ (24, flush-to-zero) limpio */
    for (int pass = 0; pass < 2; pass++) {
#ifdef __arm__
        uint32_t v = pass ? (fpscr0 & ~(1u << 24)) : fpscr0;
        __asm__ volatile("vmsr fpscr, %0" :: "r"(v));
#endif
        FILE *ft = fopen(pass ? DOUT "res_T_nofz.bin" : DOUT "res_T.bin", "wb");
        FILE *fn = fopen(pass ? DOUT "res_N_nofz.bin" : DOUT "res_N.bin", "wb");
        for (int i = 0; i < n; i++) {
            int k = 0; while (k < (int)NFN && FN[k].addr != cs[i].func) k++;
            if (k == NFN) return 3;
#ifndef __vita__
            if (dbg) fprintf(stderr, "caso %d %s\n", i, FN[k].name);
#endif
            run(&cs[i], k, 0, &r, 1); fwrite(&r, sizeof r, 1, ft);
            run(&cs[i], k, 1, &r, 1); fwrite(&r, sizeof r, 1, fn);
        }
        fclose(ft); fclose(fn);
    }
#ifdef __arm__
    __asm__ volatile("vmsr fpscr, %0" :: "r"(fpscr0));
#endif
    /* tiempos (FPSCR del sistema): cada caso se carga una vez y la funcion se llama REP veces
       seguidas, sin setjmp ni recarga. Se excluyen los casos que salen del banco y, en free,
       los que liberan (STRING/ARRAY: cambian el refcount en cada llamada). */
    FILE *fo = fopen(DOUT "tiempos.txt", "w");
    fprintf(fo, "fpscr inicial 0x%08x (FZ=%u)\n", (unsigned)fpscr0, (unsigned)((fpscr0 >> 24) & 1));
#ifdef __vita__
    fprintf(fo, "relojes: cpu %d MHz, bus %d MHz, gpu %d MHz\n", scePowerGetArmClockFrequency(),
            scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency());
#endif
    const int REP = 2000;
    double tot_t = 0, tot_n = 0;
    for (int k = 0; k < (int)NFN; k++) {
        static int ids[3000]; int m = 0;
        for (int i = 0; i < n && m < 3000; i++) {
            if (cs[i].func != FN[k].addr) continue;
            if (FN[k].addr == 0x401680 && (cs[i].arena[12] == 1 || cs[i].arena[12] == 2)) continue;
            if (!run(&cs[i], k, 0, &r, 0) && !run(&cs[i], k, 1, &r, 0)) ids[m++] = i;
        }
        if (!m) continue;
        uint64_t t[3] = {0, 0, 0};
        for (int j = 0; j < m; j++) {
            const Case *c = &cs[ids[j]];
#ifndef __vita__
            if (dbg) fprintf(stderr, "tiempo %s caso %d\n", FN[k].name, ids[j]);
#endif
            uint32_t ecx = rel(c->ecx), a0 = rel(c->args[0]), a1 = rel(c->args[1]), a2 = rel(c->args[2]), a3 = rel(c->args[3]);
            /* los argumentos se reescriben en cada llamada (en las tres variantes, asi se descuenta):
               YYCompareVal original pisa su argumento a con el kind de a */
            #define ARGS() (ST32(STK, a0), ST32(STK + 4, a1), ST32(STK + 8, a2), ST32(STK + 12, a3))
            for (int v = 0; v < 3; v++) {  /* 0: bucle vacio; 1: traducida; 2: nativa */
                load(c);
#ifndef __vita__
                if (dbg) fprintf(stderr, "  variante %d\n", v);
#endif
                volatile uint64_t sink = 0;
                uint64_t a = now_us();
                if (v == 0) for (int rep = 0; rep < REP; rep++) { ARGS(); sink += rep; }
                else if (v == 1) for (int rep = 0; rep < REP; rep++) { ARGS(); sink += FN[k].t(STK - 4, ecx, c->edx); }
                else for (int rep = 0; rep < REP; rep++) { ARGS(); sink += FN[k].n(STK, ecx, c->edx); }
                t[v] += now_us() - a;
            }
        }
        double calls = (double)REP * m;
        double tt = (t[1] - (double)t[0]) * 1000.0 / calls, tn = (t[2] - (double)t[0]) * 1000.0 / calls;
        tot_t += tt; tot_n += tn;
        fprintf(fo, "%-6s casos %4d  traducida %7.1f ns  nativa %7.1f ns  x%.2f\n",
                FN[k].name, m, tt, tn, tn > 0 ? tt / tn : 0.0);
    }
    fprintf(fo, "media sin ponderar: traducida %.1f ns, nativa %.1f ns, x%.2f\n", tot_t / NFN, tot_n / NFN, tot_t / tot_n);
    fprintf(fo, "fin\n");
    fclose(fo);
#ifdef __vita__
    sceKernelExitProcess(0);
#endif
    return 0;
}
