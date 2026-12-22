/* Capa nativa de la Vita: DLL que el juego carga en tiempo de ejecucion (LoadLibraryW +
   GetProcAddress): steam_api.dll, la extension Steamworks.gml.dll, xinput1_3.dll, gmsched.dll y las
   extensiones pequenas de GameMaker. Cada una es un "modulo falso"; GetProcAddress devuelve una
   direccion EXT_BASE + 16*k que dispatch() manda aqui (com.c: dispatch_miss).
   - steam_api: el juego sigue sin Steam (no reinicia, Init devuelve false). En la Vita no hay Steam
     (roadmap 3.8): logros y estadisticas iran a archivos mas adelante.
   - xinput: los controles de la Vita son el mando 0 (roadmap 3.5).
   - extensiones de GameMaker (cdecl, devuelven real o cadena): 0.0 en st(0) y "" en eax. */
#include <stdlib.h>
#include <ctype.h>
#include <psp2/ctrl.h>
#include "vr.h"

#define EXT_BASE 0xFFD00000u
static const char *const MODS[] = {"steam_api.dll", "Steamworks.gml.dll", "xinput1_3.dll", "gmsched.dll",
    "catch_error_mini.dll", "execute_shell_simple.dll", "gamepad_force_focus.dll", NULL};
#define MOD_HANDLE(i) (0x6000u + 16u * (uint32_t)(i))

typedef uint64_t (*ext_fn)(uint32_t esp);
typedef struct { int mod; char name[64]; ext_fn fn; int logged; } ext_slot;
static ext_slot slots[512];
static int nslots;

static int mod_of_name(const char *path) {
    const char *b = path;
    for (const char *s = path; *s; s++) if (*s == '\\' || *s == '/') b = s + 1;
    for (int i = 0; MODS[i]; i++) if (!strcasecmp(b, MODS[i])) return i;
    return -1;
}
static int mod_of_handle(uint32_t h) {
    for (int i = 0; MODS[i]; i++) if (h == MOD_HANDLE(i)) return i;
    return -1;
}

IMP(KERNEL32, LoadLibraryW) {
    UNUSED_REGS; FIRST("LoadLibraryW");
    char n[260]; vr_w2a(ARG(0), n, sizeof n);
    int m = mod_of_name(n);
    vr_log("  LoadLibraryW(%s) = %s\n", n, m >= 0 ? "modulo falso" : "no existe");
    if (m < 0) { vr_last_error = 126; RET(1, 0); }
    RET(1, MOD_HANDLE(m));
}

/* --- funciones concretas --- */
static uint32_t empty_str;
static uint64_t ret_cdecl(uint32_t esp, uint32_t v) { g_esp = esp + 4u; return v; }
static uint64_t ext_generic(uint32_t esp) {  /* extension de GameMaker: real 0.0 y cadena "" */
    FPUSH(0.0);
    return ret_cdecl(esp, W32(&empty_str));
}
static uint64_t steam_false(uint32_t esp) { return ret_cdecl(esp, 0); }
static uint64_t steam_void(uint32_t esp) { return ret_cdecl(esp, 0); }
/* XINPUT_GAMEPAD desde sceCtrl. L es LB y R es RB, los dos de esquivar/bloquear por defecto; la Vita no tiene LT ni RT. 1167: no conectado */
/* Holgura del stick: circular, para no torcer el angulo (el juego calcula la direccion en grados). Fuera de ella, el valor tal
   cual, como un mando de XInput: los umbrales y la sensibilidad son los del juego y los del perfil. */
static void stick(int x, int y, int16_t o[2]) {
    x -= 128; y = 128 - y;
    if (x * x + y * y <= 20 * 20) x = y = 0;
    x = x * 32767 / 127; y = y * 32767 / 127;
    o[0] = (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x); o[1] = (int16_t)(y > 32767 ? 32767 : y < -32767 ? -32767 : y);
}
static void pad_read(uint8_t g[12]) {
    static const struct { uint32_t vita; uint16_t x; } B[] = {
        {SCE_CTRL_UP, 0x0001}, {SCE_CTRL_DOWN, 0x0002}, {SCE_CTRL_LEFT, 0x0004}, {SCE_CTRL_RIGHT, 0x0008},
        {SCE_CTRL_START, 0x0010}, {SCE_CTRL_SELECT, 0x0020}, {SCE_CTRL_LTRIGGER, 0x0100}, {SCE_CTRL_RTRIGGER, 0x0200},
        {SCE_CTRL_CROSS, 0x1000}, {SCE_CTRL_CIRCLE, 0x2000}, {SCE_CTRL_SQUARE, 0x4000}, {SCE_CTRL_TRIANGLE, 0x8000}};
    static int mode;
    if (!mode) { mode = 1; sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG); }
    /* una lectura por paso del juego: si se pulsa y se suelta entre dos pasos (imagen lenta), el toque se da en el siguiente */
    static uint32_t step = 0xFFFFFFFFu, prev; static uint64_t seen; static uint8_t last_g[12];
    uint32_t now = LD32(D(0x60667a8u)); if (now == step) { memcpy(g, last_g, 12); return; }
    step = now;
    SceCtrlData h[32], c; memset(&c, 0, sizeof c); c.lx = c.ly = c.rx = c.ry = 128;
    int n = sceCtrlPeekBufferPositive(0, h, 32); uint32_t tap = 0; uint64_t newest = seen;
    for (int i = 0; i < n && i < 32; i++) {
        if (h[i].timeStamp > seen) tap |= h[i].buttons;
        if (h[i].timeStamp >= newest) { newest = h[i].timeStamp; c = h[i]; }
    }
    if (n > 0) seen = newest;
    { uint32_t raw = c.buttons; c.buttons |= tap & ~prev; prev = raw | (tap & ~prev); }
    { extern int vr_opt_pad(uint32_t); if (vr_opt_pad(c.buttons)) { memset(g, 0, 12); memset(last_g, 0, 12); return; } }
    uint16_t b = 0;
    for (unsigned i = 0; i < sizeof B / sizeof B[0]; i++) if (c.buttons & B[i].vita) b |= B[i].x;
    int16_t s[4]; stick(c.lx, c.ly, s); stick(c.rx, c.ry, s + 2);
    memcpy(g, &b, 2); g[2] = g[3] = 0; memcpy(g + 4, s, 8); memcpy(last_g, g, 12);
    static uint32_t last; if (c.buttons != last) { static int n; last = c.buttons; if (n++ < 60) vr_log("  botones %08x\n", (unsigned)last); }
}
/* en red los mandos son los de la partida, el propio incluido (red.c) */
#include "../red.h"
void vr_pad_local(uint8_t g[12]) { pad_read(g); }
static uint64_t xinput_net(uint32_t esp) {
    static uint32_t packet[4]; static uint8_t old[4][12]; uint8_t g[12]; uint32_t k = ARG(0); if (k > 3 || !red_pad((int)k, g)) RET(2, 1167);
    if (memcmp(g, old[k], 4)) { extern volatile uint32_t rt_input_edge; rt_input_edge = 1; }
    if (memcmp(g, old[k], 12)) { memcpy(old[k], g, 12); packet[k]++; }
    ST32(ARG(1), packet[k]); memcpy(P(ARG(1) + 4), g, 12); RET(2, 0);
}
static uint64_t xinput_get_state(uint32_t esp) {
    if (red_on) return xinput_net(esp);
    if (ARG(0)) RET(2, 1167);
    static uint32_t packet; static uint8_t old[12]; uint8_t g[12]; pad_read(g);
    if (memcmp(g, old, 4)) { extern volatile uint32_t rt_input_edge; rt_input_edge = 1; }  /* pulsacion: ver turnos en rt_engine.c */
    if (memcmp(g, old, 12)) { memcpy(old, g, 12); packet++; }
    ST32(ARG(1), packet); memcpy(P(ARG(1) + 4), g, 12);
    RET(2, 0);
}
static uint64_t xinput_set_state(uint32_t esp) { RET(2, ARG(0) >= (red_on ? (uint32_t)red_players() : 1u) ? 1167 : 0); }  /* sin vibracion */
static uint64_t xinput_get_caps(uint32_t esp) {
    if (ARG(0) >= (red_on ? (uint32_t)red_players() : 1u)) RET(3, 1167);
    uint8_t c[20]; memset(c, 0xFF, sizeof c); c[0] = 1; c[1] = 1; c[2] = c[3] = 0; memset(c + 16, 0, 4);  /* mando normal, todos los botones */
    memcpy(P(ARG(2)), c, 20);
    RET(3, 0);
}
static uint64_t xinput_enable(uint32_t esp) { RET(1, 0); }

static ext_fn pick(int mod, const char *n) {
    if (mod == 0) {  /* steam_api.dll (cdecl) */
        if (!strcmp(n, "SteamAPI_Init") || !strcmp(n, "SteamAPI_InitSafe") || !strcmp(n, "SteamAPI_RestartAppIfNecessary")
            || !strcmp(n, "SteamClient") || !strcmp(n, "SteamAPI_GetHSteamUser") || !strcmp(n, "SteamAPI_GetHSteamPipe")) return steam_false;
        return steam_void;
    }
    if (mod == 2) {  /* xinput1_3.dll (stdcall) */
        if (!strcmp(n, "XInputGetState")) return xinput_get_state;
        if (!strcmp(n, "XInputSetState")) return xinput_set_state;
        if (!strcmp(n, "XInputGetCapabilities")) return xinput_get_caps;
        if (!strcmp(n, "XInputEnable")) return xinput_enable;
    }
    return ext_generic;
}

IMP(KERNEL32, GetProcAddress) {
    UNUSED_REGS; FIRST("GetProcAddress");
    uint32_t h = ARG(0), n = ARG(1);
    int m = mod_of_handle(h);
    if (m < 0 || !(n >> 16)) {
        if (n >> 16) vr_log("  GetProcAddress(%08x, %s) = 0\n", (unsigned)h, (const char *)P(n));
        RET(2, 0);
    }
    const char *name = P(n);
    for (int i = 0; i < nslots; i++) if (slots[i].mod == m && !strcmp(slots[i].name, name)) RET(2, EXT_BASE + 16u * (uint32_t)i);
    if (nslots >= 512) RET(2, 0);
    ext_slot *s = &slots[nslots];
    s->mod = m; strncpy(s->name, name, sizeof s->name - 1); s->fn = pick(m, name);
    RET(2, EXT_BASE + 16u * (uint32_t)nslots++);
}

/* com.c: llamada a una direccion de este rango */
int vr_ext_call(uint32_t a, uint32_t esp, uint64_t *r) {
    if (a < EXT_BASE || a >= EXT_BASE + 16u * (uint32_t)nslots || (a & 15u)) return 0;
    ext_slot *s = &slots[(a - EXT_BASE) >> 4];
    if (!s->logged) { s->logged = 1; vr_log("  %s!%s\n", MODS[s->mod], s->name); }
    *r = s->fn(esp);
    return 1;
}
