/* Lado nativo del test diferencial (ver ref.py). Compilar en Linux/WSL de 64 bits:
   gcc -O2 -I tools -o work/test_rtn/harness tools/test_rtn/harness.c
   La arena y la pila se mapean en direcciones bajas fijas para que valgan como punteros de 32 bits. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "rt_native.h"

#define ARENA 256
#define A0 0x10000000u
#define STK 0x20001000u

uint32_t g_esp, g_delta, g_fs[16], g_fpucw = 0x27F;
double g_fpr[8];
uint32_t g_ftop, g_fsw;
xfn dispatch(uint32_t a) { (void)a; abort(); }
void TRAP(uint32_t a) { (void)a; abort(); }
void UNIMPL(uint32_t a) { (void)a; abort(); }

static uint32_t fallback, nlog, lg[16];
static void logit(uint32_t t, uint32_t a) { if (nlog < 8) { lg[2 * nlog] = t; lg[2 * nlog + 1] = a; } nlog++; }
void yy_mm_lock(uint32_t sp) { (void)sp; logit(1, 0); }
void yy_mm_unlock(uint32_t sp) { (void)sp; logit(2, 0); }
void yy_free(uint32_t sp, uint32_t p) { (void)sp; logit(3, p); }
void yy_delete(uint32_t sp, uint32_t p) { (void)sp; logit(4, p); }
static uint32_t new_fail;
uint32_t yy_new(uint32_t sp, uint32_t n) { (void)sp; logit(5, n); return new_fail ? 0 : A0 + 0xC0; }
uint32_t yy_alloc(uint32_t sp, uint32_t n) { (void)sp; logit(6, n); return A0 + 0xD0; }
#define FB(n) uint64_t n(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; fallback = 1; return (uint64_t)c << 32; }
FB(rt_401680) FB(rt_401870) FB(rt_5557a60) FB(rt_55575c0) FB(rt_5556250)
FB(rt_408350) FB(rt_453880) FB(rt_5577260) FB(rt_408290) FB(rt_5555f00)
FB(rt_4084b0) FB(rt_408d20) FB(rt_441fd0) FB(rt_408070) FB(rt_408610) FB(rt_441c20) FB(rt_441ea0) FB(rt_441d70) FB(rt_554a750)

#pragma pack(push, 1)
typedef struct { uint32_t func, ecx, edx, nargs, args[4]; uint8_t arena[ARENA]; } Case;
typedef struct { uint32_t eax, edx; double st0; uint32_t fallback, pop, nlog, log[16]; uint8_t arena[ARENA]; } Res;
#pragma pack(pop)

int main(int argc, char **argv) {
    if (mmap((void *)(uintptr_t)A0, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == MAP_FAILED ||
        mmap((void *)(uintptr_t)(STK - 0x2000), 0x3000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == MAP_FAILED) {
        perror("mmap"); return 1;
    }
    FILE *fi = fopen(argv[1], "rb"), *fo = fopen(argv[2], "wb");
    Case c; int n = 0;
    while (fread(&c, sizeof c, 1, fi) == 1) {
        Res r = {0};
        memcpy(P(A0), c.arena, ARENA);
        memcpy(P(STK), c.args, 16);
        new_fail = c.args[3] == 1 && c.func == 0x554a750;
        fallback = nlog = 0; memset(lg, 0, sizeof lg); g_st0 = 0;
        uint64_t x; uint32_t pop;
        switch (c.func) {
        case 0x401680: x = rtn_401680(STK, c.ecx, c.edx); pop = RTN_POP_401680; break;
        case 0x401870: x = rtn_401870(STK, c.ecx, c.edx); pop = RTN_POP_401870; break;
        case 0x5557a60: x = rtn_5557a60(STK, c.ecx, c.edx); pop = RTN_POP_5557a60; break;
        case 0x55575c0: x = rtn_55575c0(STK, c.ecx, c.edx); pop = RTN_POP_55575c0; break;
        case 0x5556250: x = rtn_5556250(STK, c.ecx, c.edx); pop = RTN_POP_5556250; break;
        case 0x408350: x = rtn_408350(STK, c.ecx, c.edx); pop = RTN_POP_408350; break;
        case 0x453880: x = rtn_453880(STK, c.ecx, c.edx); pop = RTN_POP_453880; break;
        case 0x5577260: x = rtn_5577260(STK, c.ecx, c.edx); pop = RTN_POP_5577260; break;
        case 0x408290: x = rtn_408290(STK, c.ecx, c.edx); pop = RTN_POP_408290; break;
        case 0x5555f00: x = rtn_5555f00(STK, c.ecx, c.edx); pop = RTN_POP_5555f00; break;
        case 0x4084b0: x = rtn_4084b0(STK, c.ecx, c.edx); pop = RTN_POP_4084b0; break;
        case 0x408d20: x = rtn_408d20(STK, c.ecx, c.edx); pop = RTN_POP_408d20; break;
        case 0x441fd0: x = rtn_441fd0(STK, c.ecx, c.edx); pop = RTN_POP_441fd0; break;
        case 0x408070: x = rtn_408070(STK, c.ecx, c.edx); pop = RTN_POP_408070; break;
        case 0x408610: x = rtn_408610(STK, c.ecx, c.edx); pop = RTN_POP_408610; break;
        case 0x441c20: x = rtn_441c20(STK, c.ecx, c.edx); pop = RTN_POP_441c20; break;
        case 0x441ea0: x = rtn_441ea0(STK, c.ecx, c.edx); pop = RTN_POP_441ea0; break;
        case 0x441d70: x = rtn_441d70(STK, c.ecx, c.edx); pop = RTN_POP_441d70; break;
        case 0x554a750: x = rtn_554a750(STK, c.ecx, c.edx); pop = RTN_POP_554a750; break;
        default: fprintf(stderr, "funcion %x desconocida\n", c.func); return 1;
        }
        r.eax = (uint32_t)x; r.edx = (uint32_t)(x >> 32); r.st0 = g_st0;
        r.fallback = fallback; r.pop = pop; r.nlog = nlog; memcpy(r.log, lg, sizeof lg);
        memcpy(r.arena, P(A0), ARENA);
        fwrite(&r, sizeof r, 1, fo); n++;
    }
    fclose(fo);
    printf("%d casos ejecutados con rt_native.h\n", n);
    return 0;
}
