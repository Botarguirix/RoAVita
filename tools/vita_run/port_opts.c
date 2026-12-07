/* Menu MODS, dentro del juego: SELECT + START lo abre y lo cierra (mientras, el juego no recibe botones). Cambia al momento.
   - FPS: imagenes por segundo. La partida siempre se calcula a 60 pasos (a 30 iria a camara lenta). "60": dibuja siempre;
     "30 fijos": uno de cada dos pasos, al mismo ritmo siempre; "automatico": 60, y baja a 30 (o a 20) solo si va lento.
     Usa la marca de draw_enable_drawevent de GameMaker (0x6066797).
   - Efectos: sin humo, polvo, nubes ni viento (no afectan a los golpes).
   - Contador: pasos de juego y dibujos por segundo.
   Se guardan en ux0:data/rivals/opciones.txt. El texto lo pinta gfx.c (vr_ui_text) al presentar. */
#include <stdio.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include "vr.h"
#include "rt_native.h"

#define FILE_OPT "ux0:data/rivals/opciones.txt"
static struct { int skip, fx, fps; } opt = {1, 0, 1};
static int open_, row; char vr_ui_text[400]; volatile int vr_ui_ver;  /* texto a pintar; vacio: nada */
static unsigned steps, draws, f_steps, f_draws;
static const char *const V_SKIP[] = {"60", "AUTOMATICO 60-30", "AUTOMATICO 60-20", "30 FIJOS"}, *const V_FX[] = {"TODOS", "REDUCIDOS"}, *const V_ON[] = {"NO", "SI"};

static void load(void) { FILE *f = fopen(FILE_OPT, "r"); int a, b, c; if (f) { if (fscanf(f, "%d %d %d", &a, &b, &c) == 3) { opt.skip = a >= 0 && a < 4 ? a : 1; opt.fx = b == 1; opt.fps = c == 1; } fclose(f); } }
static void save(void) { FILE *f = fopen(FILE_OPT, "w"); if (f) { fprintf(f, "%d %d %d\n", opt.skip, opt.fx, opt.fps); fclose(f); } }
static void text(void) {
    char t[400]; int n = 0; t[0] = 0;
    if (opt.fps || open_) n += snprintf(t + n, sizeof t - n, "JUEGO %u FPS %u\n", f_steps, f_draws);
    if (open_) snprintf(t + n, sizeof t - n, "\nMODS\n%c FPS: %s\n%c EFECTOS: %s\n%c CONTADOR: %s\n\nCRUCETA: CAMBIAR  SELECT+START: CERRAR\n",
                        row == 0 ? '>' : ' ', V_SKIP[opt.skip], row == 1 ? '>' : ' ', V_FX[opt.fx], row == 2 ? '>' : ' ', V_ON[opt.fps]);
    if (strcmp(t, vr_ui_text)) { strcpy(vr_ui_text, t); vr_ui_ver++; }
}
/* botones de la consola antes de darselos al juego (imports_ext.c); 1: el menu se los queda */
int vr_opt_pad(uint32_t b) {
    static uint32_t old; uint32_t now = b & ~old; old = b;
    const uint32_t both = SCE_CTRL_SELECT | SCE_CTRL_START; static int latch;
    if ((b & both) == both) { if (!latch) { latch = 1; open_ = !open_; if (!open_) save(); text(); } return 1; }
    if (latch) { if (!(b & both)) latch = 0; return 1; }
    if (!open_) return 0;
    int d = now & SCE_CTRL_RIGHT ? 1 : now & SCE_CTRL_LEFT ? -1 : 0;
    if (now & SCE_CTRL_DOWN) row = (row + 1) % 3;
    if (now & SCE_CTRL_UP) row = (row + 2) % 3;
    if (d) { if (row == 0) { static const int O[4] = {0, 3, 1, 2}; int k = 0; while (O[k] != opt.skip) k++; opt.skip = O[(k + 4 + d) % 4]; }  /* 60, 30, automaticos */
         else if (row == 1) opt.fx ^= 1; else opt.fps ^= 1; }
    text(); return 1;
}
void vr_opt_drawn(void) { draws++; }
int vr_opt_fx(void) { return opt.fx; }
void vr_opt_rates(unsigned *s, unsigned *d) { *s = f_steps; *d = f_draws; }

/* banco de pruebas (existe ux0:data/rivals/banco.txt): la semilla del azar es fija hasta que aparecen los luchadores y
   despues cambia en cada paso siempre igual, para que la demostracion repita combate y se puedan comparar versiones */
static int bench; extern uint64_t f_5604d80(uint32_t, uint32_t, uint32_t);
static void bench_step(uint32_t esp) {
    static uint32_t n; uint32_t sp = (esp - 64u) & ~15u, m = LD32(D(0x605b474u)), e = m ? LD32(LD32(m) + 8u * (LD32(m + 4) & 3u)) : 0;
    while (e && LD32(e + 8) != 3) e = LD32(e + 4);  /* objeto 3: oPlayer; +0x4c: cuantos hay */
    if (!e || !LD32(LD32(e + 12) + 0x4C)) n = 0; else if (!n++) vr_log("banco: empieza el combate\n");
    if (n % 600 == 599) { uint32_t in = LD32(LD32(LD32(e + 12) + 0x44) + 8); vr_log("banco: paso %u, primer luchador en %d, %d\n", (unsigned)n, (int)LDF(in + 0xA0), (int)LDF(in + 0xA4)); }
    ST32(sp, 20261207u + n * 7919u); f_5604d80(sp - 4, 0, 0);
}
/* una vez por paso, antes de la logica (0x560d1f0 solo se llama desde el bucle principal) */
extern uint64_t orig_560d1f0(uint32_t, uint32_t, uint32_t);
uint64_t f_560d1f0(uint32_t esp, uint32_t ecx, uint32_t edx) {
    static uint64_t last, sec; static int debt, skipped;  /* debt: microsegundos de retraso frente a 60 por segundo */
    uint64_t t = sceKernelGetProcessTimeWide(); int dt = last ? (int)(t - last) : 16667; last = t; steps++;
    if (t - sec >= 1000000u) { f_steps = steps; f_draws = draws; steps = draws = 0; sec = t; text(); }
    debt += dt - 16667; if (debt < 0) debt = 0; if (debt > 33000) debt = 33000;
    int skip = (opt.skip == 3 ? !skipped : debt > 6000 && skipped < opt.skip) && LD32(D(0x60667a8u)) > 300;  /* no durante la carga */
    if (skip) { if (!skipped && !LD8(D(0x6066797u))) skip = 0; else ST8(D(0x6066797u), 0); }  /* el juego ya lo habia quitado */
    else if (skipped) ST8(D(0x6066797u), 1);
    skipped = skip ? skipped + 1 : 0;
    /* GameMaker espera hasta 1/60 s desde 0x60719e8 (inicio del paso): se le resta el retraso para que lo recupere */
    if (debt) { uint64_t s = LD64(D(0x60719e8u)); if (s > (uint64_t)debt) ST64(D(0x60719e8u), s - (uint64_t)debt); }
    if (bench) bench_step(esp);
    return orig_560d1f0(esp, ecx, edx);
}

/* efectos que se pueden quitar: evento de dibujo f(self, other) */
void dispatch_override(uint32_t a, uint64_t (*f)(uint32_t, uint32_t, uint32_t));
#define FX(a) extern uint64_t f_##a(uint32_t, uint32_t, uint32_t); \
    static uint64_t fx_##a(uint32_t esp, uint32_t ecx, uint32_t edx) { if (opt.fx) { g_esp = esp + 4; return 0; } return f_##a(esp, ecx, edx); }
FX(46c8250)  /* smoke_bg_surface_Draw_0 */
FX(46d0780)  /* smoke_fg_surface_Draw_0 */
FX(46d81f0)  /* dust_bg_surface_Draw_0 */
FX(46d9ee0)  /* dust_fg_surface_Draw_0 */
FX(38a6f80)  /* smoke_obj_Draw_0 */
FX(3fec310)  /* dust_fx_obj_Draw_0 */
FX(3ffe270)  /* new_dust_fx_obj_Draw_0 */
FX(3d27d20)  /* draw_smoke_bgs_Draw_0 */
FX(3d323b0)  /* draw_smoke_fgs_Draw_0 */
FX(3cc65f0)  /* draw_clouds_fg_Draw_0 */
FX(3cc6ee0)  /* draw_clouds_fg2_Draw_0 */
FX(38aa1e0)  /* wind_obj_Draw_0 */
void vr_opt_init(void) {
    load();
    { FILE *f = fopen("ux0:data/rivals/banco.txt", "r"); if (f) { fclose(f); bench = 1; opt.skip = opt.fx = 0; vr_log("banco de pruebas: semilla fija\n"); } }
    text();
    dispatch_override(0x46c8250u, fx_46c8250);
    dispatch_override(0x46d0780u, fx_46d0780);
    dispatch_override(0x46d81f0u, fx_46d81f0);
    dispatch_override(0x46d9ee0u, fx_46d9ee0);
    dispatch_override(0x38a6f80u, fx_38a6f80);
    dispatch_override(0x3fec310u, fx_3fec310);
    dispatch_override(0x3ffe270u, fx_3ffe270);
    dispatch_override(0x3d27d20u, fx_3d27d20);
    dispatch_override(0x3d323b0u, fx_3d323b0);
    dispatch_override(0x3cc65f0u, fx_3cc65f0);
    dispatch_override(0x3cc6ee0u, fx_3cc6ee0);
    dispatch_override(0x38aa1e0u, fx_38aa1e0);
}
