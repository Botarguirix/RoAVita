/* Medidor en la Vita: un hilo en otro nucleo mira cada milisegundo que hace el juego. Dos datos: la capa
   (vr_where: juego, dibujo, espera de la pantalla, registro, resto de Direct3D) y, en la capa "juego", el
   script de GML en marcha con su linea (pila SYYStackTrace de GameMaker, cabeza en 0x604a560).
   vr_prof_dump(), desde Present cada 10 s, deja en run.txt el reparto y lo mas caro, y empieza de cero.
   Lo que sale bajo un script incluye las funciones integradas de GameMaker que el script llama.
   Relojes: el juego pide el maximo oficial, 444/222/222/166 (decision del usuario, 06-12-2026), y nunca baja
   los que haya. El overclock a 500 sigue siendo cosa del usuario con PSVshell. */
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include "vr.h"

volatile int vr_where;
volatile uint32_t vr_slot;       /* metodo de Direct3D en marcha (com.c) */
const char *vr_slot_name(uint32_t s);
static uint16_t slot_n[2048];
static const char *const W[] = {"juego", "dibujo", "pantalla", "registro", "Direct3D"};
#define N 4096u
#define SEEN 0x80000000u
static struct { uint32_t name, line, n; } tab[N];
static volatile uint32_t count[5], total, hold, kind[3];  /* kind: logica, dibujo, motor */

static int ok_ptr(uint32_t p) { return p >= 0x81000000u && p < 0xA0000000u; }
static int sampler(SceSize a, void *b) {
    (void)a; (void)b;
    for (;;) {
        sceKernelDelayThread(1000);
        { static int n; extern volatile int vr_log_lazy; extern void vr_log_flush(void); if (++n >= 1000 && vr_log_lazy) { n = 0; vr_log_flush(); } }
        if (hold) continue;
        int w = vr_where; total++; count[w]++;
        if (w == 4 && vr_slot < 2048) slot_n[vr_slot]++;
        if (w) continue;
        uint32_t p = LD32(D(0x604a560u)), nm = 0, ln = 0;
        if (ok_ptr(p)) { nm = LD32(p + 4); ln = LD32(p + 8) & ~SEEN; }
        {   /* evento que empezo todo: si es de dibujo o de logica */
            uint32_t r = p, g = 0; while (ok_ptr(p) && g++ < 60 && ok_ptr(LD32(r))) r = LD32(r);
            uint32_t rn = ok_ptr(p) ? LD32(r + 4) : 0; kind[!ok_ptr(rn) ? 2 : strstr(P(rn), "_Draw_") ? 1 : 0]++;
        }
        uint32_t h = (nm * 31u + ln * 2654435761u) >> 7;
        for (uint32_t i = 0; i < 16; i++) {
            uint32_t k = (h + i) % N;
            if (!tab[k].n) { tab[k].name = nm; tab[k].line = ln; tab[k].n = 1; break; }
            if (tab[k].name == nm && tab[k].line == ln) { tab[k].n++; break; }
        }
    }
    return 0;
}
static void clocks(void) {
    vr_log("relojes: CPU %d, bus %d, GPU %d, xbar %d MHz\n", scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
           scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
}
void vr_prof_init(void) {
    clocks();
    if (scePowerGetArmClockFrequency() < 444) scePowerSetArmClockFrequency(444);
    if (scePowerGetBusClockFrequency() < 222) scePowerSetBusClockFrequency(222);
    if (scePowerGetGpuClockFrequency() < 222) scePowerSetGpuClockFrequency(222);
    if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);
    clocks();
    SceUID t = sceKernelCreateThread("medidor", sampler, 0x10000100 - 32, 0x4000, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (t >= 0) sceKernelStartThread(t, 0, NULL); else vr_log("medidor: sin hilo (%08x)\n", (unsigned)t);
}
void vr_prof_dump(uint32_t frames) {
    static uint64_t last; static uint32_t f0;
    uint64_t now = sceKernelGetProcessTimeWide();
    if (now - last < 10000000u) return;
    hold = 1; { extern volatile int vr_log_lazy; if (frames > 100) vr_log_lazy = 1; }
    uint32_t t = total ? total : 1, f = frames - f0 ? frames - f0 : 1;
    double ms = (double)(now - last) / 1000.0 / f;
    vr_log("medidor: %u fotogramas, %.1f ms cada uno:", (unsigned)f, ms);
    for (int i = 0; i < 5; i++) { vr_log(" %s %.1f", W[i], ms * count[i] / t); count[i] = 0; }
    extern uint32_t vr_pool_used(void); extern uint32_t g_memo_n[3], g_text_n[3];
    { extern void vr_opt_rates(unsigned *, unsigned *); unsigned a, b; vr_opt_rates(&a, &b); vr_log(" | %u pasos y %u dibujos por segundo", a, b); }
    vr_log("; juego = logica %.1f + dibujo %.1f + motor %.1f", ms * kind[0] / t, ms * kind[1] / t, ms * kind[2] / t); kind[0] = kind[1] = kind[2] = 0;
    vr_log("; textos %u reutilizados, %u completos, %u transparentes", (unsigned)g_text_n[0] / f, (unsigned)g_text_n[1] / f, (unsigned)g_text_n[2] / f); memset(g_text_n, 0, sizeof g_text_n);
    vr_log("; heap %u KiB; mando: %u recordados, %u calculados, %u sin recordar\n", (unsigned)(vr_pool_used() >> 10),
           (unsigned)g_memo_n[0], (unsigned)g_memo_n[1], (unsigned)g_memo_n[2]);
    { extern uint32_t g_memo_dbg[4]; vr_log("  mando sin recordar: argc %u, tipo %u, resultado %u, valor %d\n", (unsigned)g_memo_dbg[0], (unsigned)g_memo_dbg[1], (unsigned)g_memo_dbg[2], (int)g_memo_dbg[3]); }
    clocks();
    for (int j = 0; j < 5; j++) {
        int b = 0; for (int k = 1; k < 2048; k++) if (slot_n[k] > slot_n[b]) b = k;
        if (ms * slot_n[b] / t < 0.2) break;
        vr_log("  Direct3D %5.2f ms %s\n", ms * slot_n[b] / t, vr_slot_name((uint32_t)b)); slot_n[b] = 0;
    }
    memset(slot_n, 0, sizeof slot_n);
    for (int j = 0; j < 45; j++) {
        uint32_t best = 0, bn = 0, sum = 0;
        for (uint32_t k = 0; k < N; k++) if (!(tab[k].line & SEEN) && tab[k].n > bn) { bn = tab[k].n; best = k; }
        if (!bn || ms * bn / t < 0.1) break;
        uint32_t nm = tab[best].name;
        for (uint32_t k = 0; k < N; k++) if (tab[k].n && tab[k].name == nm) sum += tab[k].n;
        vr_log("  %5.2f ms  %s:%d  (todo el script %.2f)\n", ms * bn / t, ok_ptr(nm) ? (const char *)P(nm) : "(sin script)",
               (int)tab[best].line, ms * sum / t);
        tab[best].line |= SEEN;
    }
#ifdef GFX_EXP
    { extern int vr_exp; extern const char *vr_exp_name(void); vr_log("  experimento hasta aqui: %s\n", vr_exp_name()); if (now > 215000000u) vr_exp++; }
#endif
    memset(tab, 0, sizeof tab); total = 0; f0 = frames; last = sceKernelGetProcessTimeWide(); hold = 0;
}
