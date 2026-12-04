/* Prueba de enlace del juego traducido entero (roadmap 1.5/H1): todos los .o + dispatch.c +
   rt_native.c en un solo ELF. No ejecuta el juego: comprueba que no faltan simbolos, que el
   enlazador alcanza todas las llamadas (codigo de ~92 MiB, mas que el alcance de BL en Thumb),
   mide el tamano real y, en la Vita, que el cargador acepta un modulo tan grande y que
   dispatch() responde. Escribe ux0:data/rivals_link.txt (en el PC, a la salida estandar).
   Las globales y los ganchos son los minimos que piden el C traducido y rt_native.c; la capa
   nativa de verdad (3.x) los sustituira. */
#include <stdio.h>
#include <stdlib.h>
#include "x86rt.h"
#ifdef __vita__
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#endif

uint32_t g_esp, g_delta, g_fs[16], g_fpucw = 0x27F;
double g_fpr[8];
uint32_t g_ftop, g_fsw;
static FILE *out;
static void fin(int code) {
    fprintf(out, "fin %d\n", code);
    if (out != stdout) fclose(out);
#ifdef __vita__
    sceKernelExitProcess(code);
#endif
    exit(code);
}
void TRAP(uint32_t a) { fprintf(out, "TRAP %08x\n", (unsigned)a); fin(1); }
void UNIMPL(uint32_t a) { fprintf(out, "UNIMPL %08x\n", (unsigned)a); fin(1); }
void yy_mm_lock(uint32_t sp) { (void)sp; }
void yy_mm_unlock(uint32_t sp) { (void)sp; }
void yy_free(uint32_t sp, uint32_t p) { (void)sp; (void)p; }
void yy_delete(uint32_t sp, uint32_t p) { (void)sp; (void)p; }
uint32_t yy_new(uint32_t sp, uint32_t n) { (void)sp; (void)n; TRAP(0x57AF765u); return 0; }
uint32_t yy_alloc(uint32_t sp, uint32_t n) { (void)sp; (void)n; TRAP(0x559C640u); return 0; }
const char *imp_name(uint32_t a);
void imp_init(void);
extern char __executable_start[], etext[];

int main(int argc, char **argv) {
    (void)argv;
#ifdef __vita__
    out = fopen("ux0:data/rivals_link.txt", "w");
    if (!out) sceKernelExitProcess(2);
#else
    out = stdout;
#endif
    fprintf(out, "cargado: codigo %p..%p (%u KiB)\n", (void *)__executable_start, (void *)etext,
            (unsigned)((etext - __executable_start) >> 10));
#ifdef __vita__
    SceKernelFreeMemorySizeInfo fm = {sizeof fm};
    if (sceKernelGetFreeMemorySize(&fm) == 0)
        fprintf(out, "memoria libre: usuario %u KiB, cdram %u KiB, phycont %u KiB\n",
                (unsigned)(fm.size_user >> 10), (unsigned)(fm.size_cdram >> 10), (unsigned)(fm.size_phycont >> 10));
#endif
    /* sin la imagen de datos del .exe no se puede ejecutar nada: solo se comprueba dispatch() */
    uint32_t probe[] = {0x401000u, 0x401001u, 0xFFF00000u, 0xFFF00010u * (uint32_t)argc};
    for (int i = 0; i < 4; i++) {
        xfn f = dispatch(probe[i]);
        fprintf(out, "dispatch(%08x) = %p %s\n", (unsigned)probe[i], (void *)f, imp_name(probe[i]) ? imp_name(probe[i]) : "");
    }
    if (argc > 99) imp_init();
#ifdef __vita__
    /* memoria que queda de verdad con el codigo cargado: heap de newlib (malloc de 1 MiB hasta
       que falle) y luego bloques del sistema (sceKernelAllocMemBlock de 1 MiB hasta que falle) */
    unsigned mb = 0;
    static char *volatile keep[1024];
    while (mb < 1024) {  /* se escribe en cada bloque: si no, gcc quita los malloc sin usar */
        char *p = malloc(1u << 20);
        if (!p) break;
        p[0] = p[(1u << 20) - 1] = (char)mb;
        keep[mb++] = p;
    }
    fprintf(out, "malloc: %u MiB\n", mb);
    unsigned blk = 0;
    while (blk < 1024 && sceKernelAllocMemBlock("probe", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 1u << 20, NULL) >= 0) blk++;
    fprintf(out, "bloques de usuario: %u MiB\n", blk);
    if (sceKernelGetFreeMemorySize(&fm) == 0)
        fprintf(out, "despues: usuario %u KiB, cdram %u KiB, phycont %u KiB\n",
                (unsigned)(fm.size_user >> 10), (unsigned)(fm.size_cdram >> 10), (unsigned)(fm.size_phycont >> 10));
#endif
    fin(0);
    return 0;
}
