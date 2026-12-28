/* Lanzador del juego traducido en la Vita (roadmap H3, primer paso de la capa nativa, seccion 3).
   Hace en la consola lo mismo que el arnes de PC (tools/h2) pero sin Windows debajo:
     1. carga la imagen de RivalsofAether.exe (ux0:data/rivals/RivalsofAether.exe) leyendo cada
        seccion a su sitio y la reubica (imgload.c, g_delta);
     2. rellena la IAT con direcciones ficticias (imp_init): cada importacion de Windows va a un
        imp_<DLL>_<funcion> de dispatch.c; los que aun no existen son debiles y paran con TRAP;
     3. monta una pila emulada y salta al punto de entrada traducido (la CRT de MSVC).
   Todo se registra en ux0:data/rivals/run.txt: cada importacion que se llama (las primeras 4000)
   y, al parar, la direccion, el nombre de la importacion que falta y la memoria libre.
   La capa nativa (archivos, memoria, hilos, ventana, D3D11 -> vitaGL...) se va escribiendo en
   imports_*.c sustituyendo esos stubs: cada ejecucion dice cual es el siguiente que hace falta. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "x86rt.h"
#include "imgload.h"
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>

#define DIR "ux0:data/rivals/"

uint32_t g_esp, g_fs[16], g_fpucw = 0x27F;
double g_fpr[8];
uint32_t g_ftop, g_fsw;

static FILE *logf; volatile int vr_log_lazy;
void vr_log_flush(void) { if (logf) fflush(logf); }
uint8_t *vr_pool_lo, *vr_pool_hi;  
uint32_t vr_img_base;             /* GetModuleHandle(NULL) */  /* hueco de .text de la imagen: heap del juego (capa nativa) */
void vr_log(const char *fmt, ...) {
    /* el hilo de dibujo no cuenta en el medidor; en partida (vr_log_lazy) vacia el bufer el medidor cada segundo */
    extern volatile int vr_where; extern SceUID vr_gfx_tid; int me = sceKernelGetThreadId() != vr_gfx_tid, w = vr_where; if (me) vr_where = 3;
    va_list a; va_start(a, fmt);
    vfprintf(logf, fmt, a);
    va_end(a);
    if (!vr_log_lazy) fflush(logf);
    if (me) vr_where = w;
}

static void mem_report(const char *when) {
    SceKernelFreeMemorySizeInfo fm = {sizeof fm};
    if (sceKernelGetFreeMemorySize(&fm) == 0)
        vr_log("memoria libre (%s): usuario %u KiB, cdram %u KiB, phycont %u KiB\n", when,
               (unsigned)(fm.size_user >> 10), (unsigned)(fm.size_cdram >> 10), (unsigned)(fm.size_phycont >> 10));
}

static void fin(int code) {
    { extern void vr_red_down(void); vr_red_down(); }  /* la consola tiene que volver a su Wi-Fi */
    vr_log("fin %d\n", code);
    mem_report("al salir");
    fclose(logf);
    sceKernelExitProcess(code);
    exit(code);
}

const char *imp_name(uint32_t a);
void imp_init(void);
void TRAP(uint32_t a) {
    vr_log_lazy = 0; { extern void vr_dump_calls(void); vr_dump_calls(); }
    const char *n = imp_name(a);
    if (n) vr_log("TRAP: falta la importacion %s (%08x) -> escribirla en la capa nativa\n", n, (unsigned)a);
    else vr_log("TRAP en %08x (sin reubicar: %08x)\n", (unsigned)a, (unsigned)(a - g_delta));
    fin(1);
}
void UNIMPL(uint32_t a) { vr_log("UNIMPL en %08x (instruccion sin traducir)\n", (unsigned)a); fin(1); }

/* Ganchos del runtime nativo (rt_native.c): las funciones del gestor de memoria de GameMaker, como
   en el arnes de PC. Se llaman sobre la pila emulada con convenio cdecl. */
extern uint64_t f_5553510(uint32_t, uint32_t, uint32_t), f_5554c50(uint32_t, uint32_t, uint32_t);
extern uint64_t f_5558eb0(uint32_t, uint32_t, uint32_t), f_552cf70(uint32_t, uint32_t, uint32_t);
extern uint64_t f_57af765(uint32_t, uint32_t, uint32_t), f_559c640(uint32_t, uint32_t, uint32_t);
static uint32_t call_cdecl(xfn f, uint32_t sp, int n, const uint32_t *args) {
    sp = (sp - 4u * (uint32_t)n) & ~3u;
    for (int i = 0; i < n; i++) ST32(sp + 4u * (uint32_t)i, args[i]);
    uint32_t save = g_esp;
    uint64_t r = f(sp - 4, 0, 0);
    g_esp = save;
    return (uint32_t)r;
}
void yy_mm_lock(uint32_t sp) { call_cdecl(f_5553510, sp, 0, NULL); }
void yy_mm_unlock(uint32_t sp) { call_cdecl(f_5554c50, sp, 0, NULL); }
void yy_free(uint32_t sp, uint32_t p) { call_cdecl(f_5558eb0, sp, 1, &p); }
void yy_delete(uint32_t sp, uint32_t p) { call_cdecl(f_552cf70, sp, 1, &p); }
uint32_t yy_new(uint32_t sp, uint32_t n) { return call_cdecl(f_57af765, sp, 1, &n); }
uint32_t yy_alloc(uint32_t sp, uint32_t n) {
    uint32_t a[4] = {n, D(0x5a3123cu), 0x2eb0u, 0};
    return call_cdecl(f_559c640, sp, 4, a);
}

static int file_rd(void *ctx, uint32_t off, void *dst, uint32_t n) {
    FILE *f = ctx;
    if (fseek(f, (long)off, SEEK_SET)) return -1;
    return fread(dst, 1, n, f) == n ? 0 : -1;
}
static uint8_t *alloc_img(uint32_t n) { return malloc(n); }

#define EMU_STACK (8u << 20)

static int game_thread(SceSize args, void *argp) {
    (void)args; (void)argp;
    /* el FPSCR de la Vita arranca con FZ=1 (desnormales a cero) y DN=1: x86 no hace eso.
       Limpiando FZ, traducido y nativo coinciden con x86 (roadmap 1.6, medido en la .41/.42) */
    { uint32_t fp; __asm__ volatile("vmrs %0, fpscr" : "=r"(fp)); fp &= ~(1u << 24);
      __asm__ volatile("vmsr fpscr, %0" :: "r"(fp)); }
    static img_info img;
    FILE *f = fopen(DIR "RivalsofAether.exe", "rb");
    if (!f) { vr_log("no esta " DIR "RivalsofAether.exe (copiarlo del juego de Steam)\n"); fin(2); }
    fseek(f, 0, SEEK_END); long sz = ftell(f);
    img.skip_text = 1;  /* 84 MiB de codigo x86 que nadie lee: su hueco sera heap del juego */
    int e = img_load_rd(file_rd, f, (uint32_t)sz, alloc_img, &img);
    fclose(f);
    if (e) { vr_log("img_load: error %d\n", e); fin(2); }
    vr_log("imagen en %p (g_delta %08x), %u reubicaciones, .text %08x-%08x\n", (void *)img.base,
           (unsigned)g_delta, (unsigned)img.nrelocs, (unsigned)img.text_lo, (unsigned)img.text_hi);
    mem_report("con la imagen cargada");
    vr_img_base = (uint32_t)(uintptr_t)img.base;
    { extern void vr_pool_init(uint8_t *, uint8_t *);
      vr_pool_init(img.base + (img.text_lo - img.base0), img.base + (img.text_hi - img.base0)); }
    /* hueco de .text: memoria ya reservada que el juego no usa; la capa nativa la dara como heap
       (HeapAlloc/malloc del juego) */
    vr_pool_lo = img.base + (img.text_lo - img.base0);
    vr_pool_hi = img.base + (img.text_hi - img.base0);
    vr_log("hueco de .text para el heap del juego: %u KiB en %p\n", (unsigned)((vr_pool_hi - vr_pool_lo) >> 10), (void *)vr_pool_lo);
    /* textos fijos del .exe con nombres del mando de Xbox: "PULSA MENU" (ocupa tambien el "+" de Switch, que no se usa),
       y los LB/RB de la pausa y del editor de escenarios. El resto de avisos: vitabot.py */
    { static const struct { uint32_t a; const char *o, *n; int len; } T[] = {
          {0x5f00bb8u, "MENU\0+", "START\0", 7}, {0x5f853e2u, "LB\0RB", "L\0\0R\0", 6}, {0x5f8affeu, "LB\0RB", "L\0\0R\0", 6}};
      for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) {
          uint8_t *q = P(D(T[i].a));
          if (memcmp(q, T[i].o, T[i].len)) vr_log("texto de boton %08x: no es el esperado\n", (unsigned)T[i].a);
          else memcpy(q, T[i].n, T[i].len);
      } }
    imp_init();
    { extern void rt_text_init(void); rt_text_init(); extern void vr_opt_init(void); vr_opt_init(); }
    { extern void vr_prof_init(void); vr_prof_init(); }
    { extern void vr_gfx_init(void); vr_gfx_init(); extern void vr_gfxq_init(void); vr_gfxq_init(); extern void vr_snd_init(void); vr_snd_init(); extern void vr_red_boot(void); vr_red_boot(); }  /* vitaGL antes de que el heap tome la CDRAM */
    /* pila emulada: la CRT la usa como la pila de un hilo de Windows; fs:[4]/[8] = sus limites */
    /* dentro de la pila del propio hilo: el traductor directo pone sp en ella, y la Vita cierra el juego (parada 0x10006,
       en una instruccion cualquiera) si interrumpe un hilo con sp fuera de su pila. Vita3K no lo mira. Visto en la .76, 27-12 */
    uint8_t stk[EMU_STACK] __attribute__((aligned(16)));
    uint32_t top = (uint32_t)(uintptr_t)(stk + EMU_STACK) - 64;
    g_fs[0] = 0xFFFFFFFFu;                         /* fin de la cadena SEH */
    g_fs[1] = (uint32_t)(uintptr_t)(stk + EMU_STACK);
    g_fs[2] = (uint32_t)(uintptr_t)stk;
    g_fs[6] = (uint32_t)(uintptr_t)&g_fs[0];       /* fs:[0x18]: el propio bloque */
    g_fs[9] = 1;                                   /* fs:[0x24]: id de hilo */
    /* fs:[0x30]: PEB. Al salir, la biblioteca de C mira PEB+0x10 -> parametros+8 (bit alto: cerrar con ExitProcess y nada mas)
       y PEB+0x68; sin esto, "Salir" acababa en un fallo (30004) */
    { static uint32_t peb[128], par[32]; par[2] = 0x80000000u; peb[4] = (uint32_t)(uintptr_t)par; g_fs[12] = (uint32_t)(uintptr_t)peb; }
    ST32(top, 0xFFFFFFF0u);                        /* direccion de vuelta del punto de entrada */
    xfn entry = dispatch(img.entry + g_delta);
    vr_log("saltando al punto de entrada %08x\n", (unsigned)img.entry);
    entry(top, 0, 0);
    vr_log("el punto de entrada ha vuelto\n");
    fin(0);
    return 0;
}

int main(void) {
    sceIoMkdir("ux0:data/rivals", 0777);
    logf = fopen(DIR "run.txt", "w");
    if (!logf) sceKernelExitProcess(2);
    extern char __executable_start[], etext[];
    vr_log("RivalsVita: codigo %p..%p (%u KiB)\n", (void *)__executable_start, (void *)etext,
           (unsigned)((etext - __executable_start) >> 10));
    mem_report("al arrancar");
    /* hilo con pila grande: el C traducido anida mucho (funciones de miles de instrucciones) */
    SceUID th = sceKernelCreateThread("rivals", game_thread, 0x10000100, EMU_STACK + (4u << 20), 0, 0, NULL);
    if (th < 0) { vr_log("no se pudo crear el hilo (%08x)\n", (unsigned)th); fin(3); }
    sceKernelStartThread(th, 0, NULL);
    sceKernelWaitThreadEnd(th, NULL, NULL);
    fin(0);
    return 0;
}
