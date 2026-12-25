/* Menu MODS, dentro del juego y con el mismo aspecto que en Valdis Story (mods_ui.c): L + R + SELECT lo abre y lo cierra (START + SELECT
   queda libre para el juego). Mientras esta abierto el juego esta en pausa: el paso se queda esperando en menu_loop() y se
   vuelve a presentar la ultima imagen, oscurecida, con el panel encima. Cambia al momento.
   - Imagenes: por segundo. La partida siempre se calcula a 60 pasos (a 30 iria a camara lenta). "60": dibuja siempre;
     "30 fijas": uno de cada dos pasos, al mismo ritmo siempre; "automatico": 60, y baja a 30 (o a 20) solo si va lento.
     Usa la marca de draw_enable_drawevent de GameMaker (0x6066797).
   - Efectos: sin humo, polvo, nubes ni viento (no afectan a los golpes).
   - Marcador: "a medio ritmo" lo rehace una imagen si y otra no (rt_text.c); la partida no cambia.
   - Fondo: "sin fondo lejano" no dibuja el Draw Begin de los objetos de fondo de cada escenario (cielo y capas lejanas, rt_text.c);
     escenario, plataformas y luchadores igual. La partida no cambia.
   - IA: "a medio ritmo" hace que cada maquina piense un paso si y otro no (rt_engine.c); las reglas no cambian.
   - Rendimiento: pasos de juego y dibujos por segundo, arriba a la izquierda (vr_ui_text, gfx.c).
   Se guardan en ux0:data/rivals/mods.ini, una linea por opcion; si no existe se leen las de opciones.txt (hasta la v0.3.1). */
#include <stdio.h>
#include <errno.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include "vr.h"
#include <stdlib.h>
#include "rt_native.h"
#include "mods_ui.h"
#include "fontmod.h"

#ifndef TOPE
#define TOPE 2  /* pasos de partida por imagen, como mucho */
#endif
#define FILE_INI "ux0:data/rivals/mods.ini"
#define FILE_OLD "ux0:data/rivals/opciones.txt"
enum { M_FRAMES, M_FX, M_HUD, M_BG, M_AI, M_FONT, M_PERF, M_CLOSE, M_COUNT };
static struct { int v[M_CLOSE]; } opt = {{1, 0, 0, 0, 0, 0, 1}};
static int MAXV[M_CLOSE] = {4, 3, 2, 2, 2, FM_MAX, 2};
static const char *const KEY[M_CLOSE] = {"frames", "fx", "hud", "background", "ai", "font", "perf"};
#include "../red.h"
#include "../version.h"
const char vr_build[] = RED_VERSION;  /* en red solo se juntan consolas con la misma version (red_vita.c) */
extern int rt_hud_half, rt_fondo, rt_ai_half;
char vr_ui_text[400]; volatile int vr_ui_ver;  /* contador: texto a pintar; vacio, nada */
uint32_t *vr_mods_px; volatile int vr_mods_open, vr_mods_ver, vr_mods_up;  /* panel (gfx.c): puntos, abierto, version pintada y version subida */
static int want, sel, block, test_combo;
static unsigned steps, draws, f_steps, f_draws;

static void apply(void) { rt_hud_half = opt.v[M_HUD]; rt_fondo = opt.v[M_BG]; rt_ai_half = opt.v[M_AI]; }
static void load(void) {
    FILE *f = fopen(FILE_INI, "r");
    if (f) { char k[64]; int v; while (fscanf(f, " %63[^=]=%d", k, &v) == 2) for (int i = 0; i < M_CLOSE; i++) if (!strcmp(k, KEY[i]) && v >= 0 && v < MAXV[i]) opt.v[i] = v; fclose(f); return; }
    if ((f = fopen(FILE_OLD, "r"))) {  /* orden antiguo: imagenes, efectos, contador, marcador, fondo, IA */
        static const int O[6] = {M_FRAMES, M_FX, M_PERF, M_HUD, M_BG, M_AI}; int v;
        for (int i = 0; i < 6 && fscanf(f, "%d", &v) == 1; i++) if (v >= 0 && v < MAXV[O[i]]) opt.v[O[i]] = v;
        fclose(f);
    }
}
static void save(void) { FILE *f = fopen(FILE_INI, "w"); if (f) { for (int i = 0; i < M_CLOSE; i++) fprintf(f, "%s=%d\n", KEY[i], opt.v[i]); fclose(f); } }
static void text(void) {
    char t[64] = ""; if (opt.v[M_PERF]) snprintf(t, sizeof t, "JUEGO %u FPS %u\n", f_steps, f_draws);
    if (strcmp(t, vr_ui_text)) { strcpy(vr_ui_text, t); vr_ui_ver++; }
}
/* etiquetas bilingues, como en Valdis: el menu se entiende antes de elegir el idioma del juego */
static void panel(void) {
    static const char *const N[M_COUNT] = {"Imágenes / Frame rate", "Efectos / Effects", "Marcador / HUD", "Fondo / Background", "IA / CPU players", "Fuente / Font", "Rendimiento / Performance", "Cerrar / Close"};
    static const char *const V[M_CLOSE][4] = {{"60 (original)", "Automático 60-30 / Automatic", "Automático 60-20 / Automatic", "30 fijas / Locked 30"}, {"Original", "Reducidos / Reduced", "Automático / Automatic"},
        {"Original", "A medio ritmo / Half rate"}, {"Original", "Sin fondo lejano / No far layers"}, {"Original", "A medio ritmo / Half rate"}, {""}, {"NO / OFF", "SÍ / ON"}};
    char r[M_COUNT][MUI_ROW];
    for (int i = 0; i < M_COUNT; i++) { if (i < M_CLOSE) snprintf(r[i], MUI_ROW, "%s: < %s >", N[i], i == M_FONT ? fm_name(opt.v[i]) : V[i][opt.v[i]]); else snprintf(r[i], MUI_ROW, "%s", N[i]); }
    while (vr_mods_up != vr_mods_ver) sceKernelDelayThread(1000);  /* el hilo de dibujo aun esta leyendo el panel anterior */
    mui_draw(vr_mods_px, "MODS", (const char (*)[MUI_ROW])r, M_COUNT, sel, "Cruceta: elegir y cambiar - Círculo o L+R+SELECT: cerrar\nD-pad: choose and change - Circle or L+R+SELECT: close");
    __sync_synchronize(); vr_mods_ver++;
}
static void change(int d) {
    static const int O[4] = {0, 3, 1, 2};  /* imagenes: 60, 30 y los automaticos */
    if (sel == M_FRAMES) { int k = 0; while (O[k] != opt.v[0]) k++; opt.v[0] = O[(k + 4 + d) % 4]; } else opt.v[sel] = (opt.v[sel] + MAXV[sel] + d) % MAXV[sel];
    if (sel == M_FONT) while (!fm_select(opt.v[M_FONT]) && opt.v[M_FONT]) opt.v[M_FONT] = (opt.v[M_FONT] + MAXV[M_FONT] + (d < 0 ? -1 : 1)) % MAXV[M_FONT];  /* la que no se lee, se salta */
    apply(); save(); text();
}
static int combo(uint32_t b) {
    const uint32_t c = SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_SELECT, t = SCE_CTRL_SELECT | SCE_CTRL_TRIANGLE;
    return (b & c) == c || (test_combo && (b & t) == t);  /* el agente de pruebas no puede pulsar L ni R: mods_prueba.txt */
}
/* botones de la consola antes de darselos al juego (imports_ext.c); 1: el juego no los recibe */
int vr_opt_pad(uint32_t b) {
    if (block) { if (b & 0xFFFFu) return 1; block = 0; }
    if (combo(b) && !red_on) { want = 1; return 1; }  /* en red no se puede parar: el otro se quedaria esperando */
    return want;
}
extern void vr_gfx_present(void), vr_gfx_idle(void);
static void menu_loop(void) {
    want = 0; if (!vr_mods_px && !(vr_mods_px = malloc(MUI_W * MUI_H * 4))) return;
    if (sel >= M_COUNT) sel = 0;
    vr_gfx_idle(); panel(); vr_mods_open = 1;
    uint32_t old = 0xFFFFFFFFu; int rep = 0, held = 1;
    for (int go = 1; go;) {
        SceCtrlData c; memset(&c, 0, sizeof c); c.lx = c.ly = 128; sceCtrlPeekBufferPositive(0, &c, 1);
        uint32_t b = c.buttons; if (c.ly < 40) b |= SCE_CTRL_UP; if (c.ly > 215) b |= SCE_CTRL_DOWN; if (c.lx < 40) b |= SCE_CTRL_LEFT; if (c.lx > 215) b |= SCE_CTRL_RIGHT;
        uint32_t dirs = b & (SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT), pr = b & ~old, act = pr; old = b;
        if (dirs) { if (++rep > 24 && rep % 6 == 0) act |= dirs; } else rep = 0;
        int k = combo(b), redo = 0; if (!k) held = 0;
        if (act & SCE_CTRL_UP) { sel = (sel + M_COUNT - 1) % M_COUNT; redo = 1; }
        if (act & SCE_CTRL_DOWN) { sel = (sel + 1) % M_COUNT; redo = 1; }
        if (sel < M_CLOSE && (act & SCE_CTRL_LEFT)) { change(-1); redo = 1; }
        if (sel < M_CLOSE && ((act & SCE_CTRL_RIGHT) || (pr & SCE_CTRL_CROSS))) { change(1); redo = 1; }
        if ((sel == M_CLOSE && (pr & SCE_CTRL_CROSS)) || (pr & SCE_CTRL_CIRCLE) || (k && !held)) go = 0;
        if (redo && go) panel();
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        vr_gfx_present();  /* espera a la pantalla: 60 vueltas por segundo */
    }
    vr_gfx_idle(); vr_mods_open = 0; block = 1;  /* lo que siga pulsado no llega al juego */
}
void vr_opt_drawn(void) { draws++; }
/* EFECTOS AUTOMATICO: se quitan solo mientras el combate va cargado (media de las ultimas imagenes por encima de 28 ms,
   unas 35 por segundo) y vuelven por debajo de 22 ms. Fuera de combate, todos. */
static int fx_auto; unsigned rt_fx_auto_on, rt_fx_auto_off;
int vr_opt_fx(void) { return opt.v[M_FX] == 1 || (opt.v[M_FX] == 2 && fx_auto); }
void vr_opt_rates(unsigned *s, unsigned *d) { *s = f_steps; *d = f_draws; }

/* banco de pruebas (existe ux0:data/rivals/banco.txt; si empieza por 2, 1 contra 1): ver rt_engine.c */
extern int rt_bench;
/* una vez por paso, antes de la logica (0x560d1f0 solo se llama desde el bucle principal) */
extern uint64_t orig_560d1f0(uint32_t, uint32_t, uint32_t);
int red_who;  /* pasos que quedan del aviso de que jugador es cada consola */
uint64_t f_560d1f0(uint32_t esp, uint32_t ecx, uint32_t edx) {
    static uint64_t last, sec; static int debt, skipped;  /* debt: microsegundos de retraso frente a 60 por segundo */
    uint64_t t = sceKernelGetProcessTimeWide(); extern int rt_online; if (want) { menu_loop(); t = last = sceKernelGetProcessTimeWide(); }
    if (rt_online) { extern void vr_red_menu(int); vr_red_menu(rt_online); rt_online = 0; block = 1; t = last = sceKernelGetProcessTimeWide(); }  /* boton de red del menu En linea */
    int dt = last ? (int)(t - last) : 16667; last = t; steps++;
    if (t - sec >= 1000000u) { f_steps = steps; f_draws = draws; steps = draws = 0; sec = t; if (!red_on || !(red_desync() || red_alone() || red_who)) text(); }
    /* en combate el juego ya recupera el tiempo el solo (NetworkAdvanceFrame): saltar dibujos pagaria dos veces lo fijo */
    extern int rt_adv_cap, rt_adv_n, rt_gameplay(void); int fight = 0;
#ifndef SIN_TOPE
    fight = rt_adv_n > 0; rt_adv_cap = opt.v[M_FRAMES] == 3 ? TOPE + 1 : TOPE;
#ifdef BANCO_FIJO
    if (rt_bench) rt_adv_cap = 1;  /* banco que repite el combate: 1 paso de partida por imagen, nada que dependa del tiempo */
#endif
#endif
    { static float ema = 16.7f; if (fight && dt > 0 && dt < 200000) { ema += (dt / 1000.0f - ema) * 0.1f; if (ema > 28.0f) fx_auto = 1; else if (ema < 22.0f) fx_auto = 0; } else if (!fight) { ema = 16.7f; fx_auto = 0; }
      if (red_on) rt_ai_half = 0;
      if (opt.v[M_FX] == 2) { if (fx_auto) rt_fx_auto_on++; else rt_fx_auto_off++; } }
    if (!skipped) rt_adv_n = 0;
    if (red_on) { extern double red_wait_ms; dt -= (int)(red_wait_ms * 1000); }  /* esperar al otro no es ir atrasado: saltar dibujos no lo arregla */
    debt += dt - 16667; if (debt < 0) debt = 0; if (debt > 33000) debt = 33000;
    /* en red cada paso del motor es uno de partida: en combate, si va atrasado, se salta un dibujo de cada dos como mucho */
    int skip = (red_on ? fight && rt_gameplay() && debt > 6000 && !skipped : opt.v[M_FRAMES] == 3 ? !skipped : !fight && debt > 6000 && skipped < opt.v[M_FRAMES]) && LD32(D(0x60667a8u)) > 300;  /* no durante la carga */
    if (skip) { if (!skipped && !LD8(D(0x6066797u))) skip = 0; else ST8(D(0x6066797u), 0); }  /* el juego ya lo habia quitado */
    else if (skipped) ST8(D(0x6066797u), 1);
    skipped = skip ? skipped + 1 : 0;
    if (red_on) {  /* un paso de partida por paso del motor, dibujando siempre; el reloj del juego es el de red.c */
        extern void vr_pad_local(uint8_t *); extern uint32_t rt_red_hash(void); uint8_t g[12]; static int told; rt_adv_cap = 1; rt_adv_n = 0;
        vr_pad_local(g); red_step(g, rt_red_hash());
        { static uint32_t sala = 0xFFFFFFFFu; uint32_t r = LD32(D(0x6066780u)); if (r != sala) { extern void vr_log_flush(void); sala = r; vr_log("red: sala %u%s, paso %u\n", (unsigned)r, rt_gameplay() ? " (combate)" : "", (unsigned)red_n); vr_log_flush(); } }
        static int was; if (was && !red_auto) red_who = 600; was = red_auto;
        if (red_who) {
            static const char *const C[4] = {"ROJO / RED", "AZUL / BLUE", "ROSA / PINK", "VERDE / GREEN"};
            if (red_who == 600) { snprintf(vr_ui_text, sizeof vr_ui_text, "ERES EL JUGADOR %d: %s\n", red_me() + 1, C[red_me() & 3]); vr_ui_ver++; }
            if (!--red_who) { vr_ui_text[0] = 0; vr_ui_ver++; }
        }
        int st = red_desync() ? 2 : red_alone() ? 1 : 0; if (st != told) { told = st; if (red_alone()) { extern void vr_red_down(void); vr_red_down(); } snprintf(vr_ui_text, sizeof vr_ui_text, "%s", st == 2 ? "RED: DESINCRONIZADO\n" : "RED: CONEXION PERDIDA\n"); vr_ui_ver++; }
    }
    /* GameMaker espera hasta 1/60 s desde 0x60719e8 (inicio del paso): se le resta el retraso para que lo recupere */
    if (debt) { uint64_t s = LD64(D(0x60719e8u)); if (s > (uint64_t)debt) ST64(D(0x60719e8u), s - (uint64_t)debt); }
    return orig_560d1f0(esp, ecx, edx);
}

/* efectos que se pueden quitar: evento de dibujo f(self, other) */
void dispatch_override(uint32_t a, uint64_t (*f)(uint32_t, uint32_t, uint32_t));
#define FX(a) extern uint64_t f_##a(uint32_t, uint32_t, uint32_t); \
    static uint64_t fx_##a(uint32_t esp, uint32_t ecx, uint32_t edx) { if (vr_opt_fx()) { g_esp = esp + 4; return 0; } return f_##a(esp, ecx, edx); }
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
    fm_init("ux0:data/rivals/data.win", "app0:fuentes", "ux0:data/rivals/fuentes"); MAXV[M_FONT] = fm_count();
    load();
    { FILE *f = fopen("ux0:data/rivals/banco.txt", "r"); if (f) { rt_bench = fgetc(f) == '2' ? 2 : 1; fclose(f); opt.v[M_FRAMES] = opt.v[M_FX] = opt.v[M_FONT] = 0;
#ifdef HUD_BANCO
      opt.v[M_HUD] = 1;
#else
      opt.v[M_HUD] = 0;
#endif
#ifdef FONDO_BANCO
      opt.v[M_BG] = 1;
#else
      opt.v[M_BG] = 0;
#endif
#ifdef IA_BANCO
      opt.v[M_AI] = 1;
#else
      opt.v[M_AI] = 0;
#endif
#ifdef FX_BANCO
      opt.v[M_FX] = FX_BANCO;
#endif
#ifdef BANCO_FIJO
      if (opt.v[M_FX] == 2) opt.v[M_FX] = 1;  /* EFECTOS automatico depende del tiempo: fijos en REDUCIDOS */
      vr_log("banco fijo: 1 paso de partida por imagen\n");
#endif
      vr_log("banco de pruebas: semilla fija, HUD %s, fondo %s, IA %s, efectos %s\n", opt.v[M_HUD] ? "a medio ritmo" : "original", opt.v[M_BG] ? "sin fondo lejano" : "original", opt.v[M_AI] ? "a medio ritmo" : "original", opt.v[M_FX] == 2 ? "automaticos" : opt.v[M_FX] ? "reducidos" : "todos"); } }
    { FILE *f = fopen("ux0:data/rivals/mods_prueba.txt", "r"); if (f) { test_combo = 1; fclose(f); vr_log("mods: SELECT + triangulo tambien abre el menu (prueba)\n"); } else vr_log("mods: sin mods_prueba.txt (%d)\n", errno); }
    if (!mui_font("app0:fuentes/jersey15.ttf")) vr_log("mods: sin letra (app0:fuentes/jersey15.ttf)\n");
    if (!fm_select(opt.v[M_FONT])) opt.v[M_FONT] = 0;
    vr_log("fuente: %s (%d en la lista)\n", fm_name(fm_current()), fm_count());
    apply(); text();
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
