/* Mismo cronometraje que poc_vita.c de Momodora, pero en el PC: 400 casos x 200 repeticiones.
   Sirve para sacar la proporcion de velocidad PC/Vita con el MISMO codigo traducido.
   Uso: bench_pc CASES.bin  (incluye translated.inc de MomodoraVita/work/poc) */
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include "poc_runtime.h"
#include "translated.inc"
#define REC (36 + ARENA)

int main(int argc, char **argv) {
    static uint8_t mem[MEMSIZE], cb[REC];
    static const char *nm[] = {"meshcenter", "matscale", "pointtri", "gridfill"};
    double us[NFUNCS] = {0}; int timed[NFUNCS] = {0};
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f);
    SetThreadAffinityMask(GetCurrentThread(), 1);
    FILE *fc = fopen(argv[1], "rb");
    for (int i = 0; i < 400 && fread(cb, 1, REC, fc) == REC; i++) {
        const uint32_t *rec = (const uint32_t *)cb;
        memset(mem, 0, sizeof mem); memcpy(mem, cb + 36, ARENA);
        QueryPerformanceCounter(&a);
        for (int j = 0; j < 200; j++) TFN[rec[0]](mem, rec + 1);
        QueryPerformanceCounter(&b);
        us[rec[0]] += (b.QuadPart - a.QuadPart) * 1e6 / f.QuadPart; timed[rec[0]] += 200;
    }
    for (int k = 0; k < NFUNCS; k++) printf("%-11s %.4f us/llamada\n", nm[k], us[k] / timed[k]);
    return 0;
}
