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
static struct { uint32_t name, n, seen; } inc[1024];  /* por script, con todo lo que llama */
static volatile uint32_t count[5], total, hold, kind[3];  /* kind: logica, dibujo, motor */

#ifdef MARCAS
extern volatile uint32_t g_mark, g_hot;
static struct { uint32_t k, a, n; } mt[512];  /* k: 0 funcion integrada en marcha, 1 parte del motor (sin script), 2 ayudante, 3 script sin funcion integrada */
static void mt_add(uint32_t k, uint32_t a) { uint32_t h = (a * 2654435761u >> 23) ^ k; for (int i = 0; i < 512; i++, h = (h + 1) & 511u) { h &= 511u; if (!mt[h].n) { mt[h].k = k; mt[h].a = a; } if (mt[h].k == k && mt[h].a == a) { mt[h].n++; return; } } }
#endif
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
#ifdef MARCAS
        { uint32_t b = LD32(D(0x604ba5cu)); if (ok_ptr(p) && ok_ptr(b)) mt_add(0, b); else if (ok_ptr(p)) mt_add(3, 0); else mt_add(1, g_mark); if (g_hot) mt_add(2, g_hot); }
#endif
        {   /* evento que empezo todo: si es de dibujo o de logica */
            uint32_t r = p, g = 0;
            while (ok_ptr(r) && g++ < 60) {
                uint32_t m = LD32(r + 4), x = LD32(r);
                if (ok_ptr(m)) for (uint32_t i = 0, h = m * 2654435761u >> 22; i < 16; i++) { uint32_t k = (h + i) % 1024u; if (!inc[k].n) inc[k].name = m; if (inc[k].name == m) { if (inc[k].seen != total) { inc[k].seen = total; inc[k].n++; } break; } }
                if (!ok_ptr(x)) break;
                r = x;
            }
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
/* Cuanto cuesta saltar por la memoria: una lectura por pagina en n paginas seguidas del codigo. Con mas de 128
   paginas de 4 KiB el TLB no da abasto; si el sistema usa paginas mayores, no se nota.
   (Los contadores del procesador, SCE_SYSMODULE_PERF, no estan en una consola normal: 805a1000.) */
static void tlb_test(void) {
    static const int PG[] = {16, 64, 128, 256, 512, 1000}; extern uint64_t f_56288b0(uint32_t, uint32_t, uint32_t);
    uint32_t base = ((uint32_t)(uintptr_t)&f_56288b0 - 0x1000000u) & ~4095u, x = 0;
    vr_log("una lectura por pagina, ns:");
    for (int st = 0; st < 2; st++) for (int k = 0; k < 6; k++) {
        int n = PG[k], rep = 200000 / n; uint64_t t0 = 0;
        for (int r = -2; r < rep; r++) { if (!r) t0 = sceKernelGetProcessTimeWide(); for (int i = 0; i < n; i++) x += *(volatile uint32_t *)(base + (uint32_t)i * (st ? 32u : 4096u + 32u)); }
        vr_log(" %s%d: %d", k ? "" : st ? "| seguidas " : "", n, (int)((sceKernelGetProcessTimeWide() - t0) * 1000 / (uint64_t)(rep * n)));
    }
    vr_log(" (%u)\n", (unsigned)(x & 1));
}
/* maximo oficial, sin bajar lo que el usuario haya subido. Se repite cada 10 s: al arrancar, la GPU a veces lee 222 un momento
   (no se pedia) y luego se queda en 111 toda la partida (visto el 07-12) */
static void raise_clocks(void) {
    if (scePowerGetArmClockFrequency() < 444) scePowerSetArmClockFrequency(444);
    if (scePowerGetBusClockFrequency() < 222) scePowerSetBusClockFrequency(222);
    if (scePowerGetGpuClockFrequency() < 222) scePowerSetGpuClockFrequency(222);
    if (scePowerGetGpuXbarClockFrequency() < 166) scePowerSetGpuXbarClockFrequency(166);
}
void vr_prof_init(void) {
    clocks(); raise_clocks(); clocks(); tlb_test();
    SceUID t = sceKernelCreateThread("medidor", sampler, 0x10000100 - 32, 0x4000, 0, VR_CPU_AUX, NULL);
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
    { extern uint32_t vr_q_us[2]; vr_log(" | hilo de dibujo: parado %.1f, trabajando %.1f, presentando %.1f", vr_q_us[0] / 1000.0 / f, ms - (vr_q_us[0] + vr_q_us[1]) / 1000.0 / f, vr_q_us[1] / 1000.0 / f); vr_q_us[0] = vr_q_us[1] = 0; }
    { extern void vr_opt_rates(unsigned *, unsigned *); unsigned a, b; vr_opt_rates(&a, &b); vr_log(" | %u pasos y %u dibujos por segundo", a, b); extern unsigned rt_adv_done, rt_adv_lost; vr_log(" | partida: %.1f pasos por segundo, %.1f perdidos", rt_adv_done * 1e6 / (now - last), rt_adv_lost * 1e6 / (now - last)); rt_adv_done = rt_adv_lost = 0; extern unsigned rt_hud_redo, rt_hud_reuse; if (rt_hud_redo + rt_hud_reuse) vr_log(" | HUD: %u rehechos, %u reusados", rt_hud_redo, rt_hud_reuse); rt_hud_redo = rt_hud_reuse = 0; extern unsigned rt_ai_think, rt_ai_skip; if (rt_ai_skip) vr_log(" | IA: %u piensa, %u no", rt_ai_think, rt_ai_skip); rt_ai_think = rt_ai_skip = 0; extern unsigned rt_fx_auto_on, rt_fx_auto_off; if (rt_fx_auto_on + rt_fx_auto_off) vr_log(" | efectos automaticos: %u quitados, %u puestos", rt_fx_auto_on, rt_fx_auto_off); rt_fx_auto_on = rt_fx_auto_off = 0; }
    vr_log("; juego = logica %.1f + dibujo %.1f + motor %.1f", ms * kind[0] / t, ms * kind[1] / t, ms * kind[2] / t); kind[0] = kind[1] = kind[2] = 0;
    vr_log("; textos %u reutilizados, %u completos, %u transparentes", (unsigned)g_text_n[0] / f, (unsigned)g_text_n[1] / f, (unsigned)g_text_n[2] / f); memset(g_text_n, 0, sizeof g_text_n);
    { extern uint32_t g_str_n[3]; vr_log("; textos constantes %u compartidos, %u creados, %u cambiados", (unsigned)g_str_n[0] / f, (unsigned)g_str_n[1], (unsigned)g_str_n[2]); g_str_n[0] = 0; }
    vr_log("; heap %u KiB; mando: %u recordados, %u calculados, %u sin recordar\n", (unsigned)(vr_pool_used() >> 10),
           (unsigned)g_memo_n[0], (unsigned)g_memo_n[1], (unsigned)g_memo_n[2]);
    { extern uint32_t g_memo_dbg[4]; vr_log("  mando sin recordar: argc %u, tipo %u, resultado %u, valor %d\n", (unsigned)g_memo_dbg[0], (unsigned)g_memo_dbg[1], (unsigned)g_memo_dbg[2], (int)g_memo_dbg[3]); }
    { extern void vr_snd_dump(uint32_t); vr_snd_dump(f); }
    clocks(); raise_clocks();
    { extern uint32_t vr_ops[16][2]; static const char *const O[] = {"", "soltar", "subir", "destino", "textura", "vista", "recorte", "raster", "mezcla", "muestreo", "topo", "borrar", "dibujar", "presentar", "cambios de destino", "dibujos lentos"};
      vr_log("  ordenes:"); for (int i = 1; i < 16; i++) { if (vr_ops[i][0]) vr_log(" %s %.1f (%.2f ms)", O[i], (double)vr_ops[i][0] / f, vr_ops[i][1] / 1000.0 / f); vr_ops[i][0] = vr_ops[i][1] = 0; } vr_log("\n"); }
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
#ifdef MARCAS
    { static const char *const K[] = {"integrada", "motor", "ayudante", "script puro"};
      for (int j = 0; j < 80; j++) { int b = 0; for (int i = 1; i < 512; i++) if (mt[i].n > mt[b].n) b = i;
        if (ms * mt[b].n / t < 0.04) break;
        if (!mt[b].k) vr_log("  marca: %5.2f ms %s %.60s\n", ms * mt[b].n / t, K[0], (const char *)P(mt[b].a)); else vr_log("  marca: %5.2f ms %s %x\n", ms * mt[b].n / t, K[mt[b].k], (unsigned)mt[b].a);
        mt[b].n = 0; }
      memset(mt, 0, sizeof mt); }
#endif
    for (int j = 0; j < 90; j++) {
        uint32_t k = 0; for (uint32_t i = 1; i < 1024; i++) if (inc[i].n > inc[k].n) k = i;
        if (ms * inc[k].n / t < 0.15) break;
        vr_log("  con todo: %5.2f ms %s\n", ms * inc[k].n / t, (const char *)P(inc[k].name)); inc[k].n = 0;
    }
    memset(inc, 0, sizeof inc);
#ifdef GFX_EXP
    { extern int vr_exp; extern const char *vr_exp_name(void); vr_log("  experimento hasta aqui: %s\n", vr_exp_name()); extern int rt_bench; extern void vr_gpu_dump(uint32_t); vr_gpu_dump(f); if (!rt_bench && now > 150000000u) vr_exp++; }
#endif
    memset(tab, 0, sizeof tab); total = 0; f0 = frames; last = sceKernelGetProcessTimeWide(); hold = 0;
}
