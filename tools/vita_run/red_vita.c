/* Partida en red en la Vita: arrancar la red del sistema (Wi-Fi o ad hoc) y la sala, antes de que empiece el juego.
   La pide el menu En linea del juego (rt_engine.c y vr_red_menu), que deja ux0:data/rivals/red.txt y vuelve a abrir el juego: hace falta empezar desde el
   primer paso para que las dos consolas calculen lo mismo. El archivo se borra al leerlo, asi que solo vale una vez.
     red.txt: "wifi|adhoc|internet [jugadores [puerto [ip:puerto del otro [retardo]]]]"
   Las partidas en red usan carpeta propia (home_red), vacia cada vez: las tuyas no se tocan. */
#include <stdio.h>
#include <stdlib.h>
#include <psp2/appmgr.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/netcheck_dialog.h>
#include <psp2/pspnet_adhoc.h>
#include <psp2/pspnet_adhocctl.h>
#include <psp2/sysmodule.h>
#include "vr.h"
#include "mods_ui.h"
#include "../red.h"
#define F_RED "ux0:data/rivals/red.txt"
#define F_IP "ux0:data/rivals/red_ip.txt"
#define PORT 27990
volatile int vr_dialog; int vr_red_home;  /* imports_files.c: 1, partidas en home_red */
extern uint32_t *vr_mods_px; extern volatile int vr_mods_open, vr_mods_ver, vr_mods_up;
extern void vr_gfx_present(void), vr_gfx_idle(void);

static void show(const char (*r)[MUI_ROW], int n, int sel, const char *help) {
    while (vr_mods_open && vr_mods_up != vr_mods_ver) vr_gfx_present();  /* el panel anterior tiene que haberse pintado */
    mui_draw(vr_mods_px, "PARTIDA EN RED / ONLINE", r, n, sel, help); __sync_synchronize(); vr_mods_ver++; vr_mods_open = 1;
}
static uint32_t old = 0xFFFFFFFFu;  /* lo que ya estaba pulsado no cuenta */
static uint32_t press(void) {
    static int rep; SceCtrlData c; memset(&c, 0, sizeof c); sceCtrlPeekBufferPositive(0, &c, 1);
    uint32_t p = c.buttons & ~old, d = c.buttons & (SCE_CTRL_UP | SCE_CTRL_DOWN); old = c.buttons;
    if (d) { if (++rep > 20 && rep % 5 == 0) p |= d; } else rep = 0;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); vr_gfx_present(); return p;
}
void vr_red_down(void);
static void say(const char *a, const char *b) {  /* aviso; sigue en modo de un jugador */
    vr_red_down();  /* antes de esperar un boton */
    char r[2][MUI_ROW]; snprintf(r[0], MUI_ROW, "%s", a); snprintf(r[1], MUI_ROW, "%s", b); vr_log("red: %s\n", a);
    show((const char (*)[MUI_ROW])r, 2, -1, "Cruz: jugar sin red\nCross: play offline"); while (!(press() & SCE_CTRL_CROSS)) ;
}
/* direccion del otro, con la cruceta: AAA.BBB.CCC.DDD:PPPPP */
static int ask_ip(char *out, int max) {
    char s[24] = "000.000.000.000:27990"; int cur = 0; unsigned v[5];
    { FILE *f = fopen(F_IP, "r"); if (f) { if (fscanf(f, "%u.%u.%u.%u:%u", v, v + 1, v + 2, v + 3, v + 4) == 5) snprintf(s, sizeof s, "%03u.%03u.%03u.%03u:%05u", v[0] & 255, v[1] & 255, v[2] & 255, v[3] & 255, v[4] & 65535); fclose(f); } }
    for (int redo = 1;;) {
        if (redo) { char r[3][MUI_ROW]; snprintf(r[0], MUI_ROW, "IP del otro jugador / Other player's IP:"); int k = 0; for (int i = 0; s[i]; i++) k += snprintf(r[1] + k, MUI_ROW - k, i == cur ? "[%c]" : "%c", s[i]);
            snprintf(r[2], MUI_ROW, "Puerto UDP propio / Own UDP port: %d", PORT); show((const char (*)[MUI_ROW])r, 3, 1, "Cruceta: cambiar - Cruz: aceptar - Círculo: sin red\nD-pad: change - Cross: accept - Circle: offline"); redo = 0; }
        uint32_t p = press(); int n = (int)strlen(s); if (p) redo = 1;
        if (p & SCE_CTRL_CIRCLE) return 0;
        if (p & SCE_CTRL_LEFT) do cur = (cur + n - 1) % n; while (s[cur] == '.' || s[cur] == ':');
        if (p & SCE_CTRL_RIGHT) do cur = (cur + 1) % n; while (s[cur] == '.' || s[cur] == ':');
        if (p & SCE_CTRL_UP) s[cur] = s[cur] == '9' ? '0' : s[cur] + 1;
        if (p & SCE_CTRL_DOWN) s[cur] = s[cur] == '0' ? '9' : s[cur] - 1;
        if ((p & SCE_CTRL_CROSS) && sscanf(s, "%u.%u.%u.%u:%u", v, v + 1, v + 2, v + 3, v + 4) == 5 && v[0] && v[0] < 256 && v[1] < 256 && v[2] < 256 && v[3] < 256 && v[4] && v[4] < 65536) {
            snprintf(out, max, "%u.%u.%u.%u:%u", v[0], v[1], v[2], v[3], v[4]); FILE *f = fopen(F_IP, "w"); if (f) { fprintf(f, "%s\n", out); fclose(f); } return 1; }
    }
}
static int step(const char *n, int r) { vr_log("red: %s = %08x\n", n, (unsigned)r); return r; }
/* Deja el ad hoc para que la consola vuelva a su Wi-Fi. Si no se hace, se queda sin red (y sin agente) hasta reiniciarla a mano.
   Se llama en TODAS las salidas; repetirla no hace nada. */
static volatile int adhoc_up;
void vr_red_down(void) {
    if (!__sync_lock_test_and_set(&adhoc_up, 0)) return;
    step("ad hoc: desconectar", sceNetCtlAdhocDisconnect()); step("ad hoc: fin de control", sceNetAdhocctlTerm()); step("ad hoc: fin", sceNetAdhocTerm());
    extern void vr_log_flush(void); vr_log_flush();
}
static const char *net_up(int adhoc) {  /* NULL: bien */
    static char mem[128 * 1024]; int st = 0;
    step("modulo NET", sceSysmoduleLoadModule(SCE_SYSMODULE_NET));
    SceNetInitParam ip = {mem, sizeof mem, 0}; step("sceNetInit", sceNetInit(&ip)); step("sceNetCtlInit", sceNetCtlInit());
    if (!adhoc) { int r = sceNetCtlInetGetState(&st); step("estado del Wi-Fi", r < 0 ? r : st); return r < 0 || st != SCE_NETCTL_STATE_CONNECTED ? "La consola no está conectada al Wi-Fi" : NULL; }
    step("modulo ADHOC", sceSysmoduleLoadModule(SCE_SYSMODULE_PSPNET_ADHOC)); step("sceNetAdhocInit", sceNetAdhocInit());
    SceNetAdhocctlAdhocId id; memset(&id, 0, sizeof id); id.type = SCE_NET_ADHOCCTL_ADHOCTYPE_PRODUCT_ID; memcpy(id.data, "RIVR00001", 9); step("sceNetAdhocctlInit", sceNetAdhocctlInit(&id));
    SceNetCheckDialogParam p; sceNetCheckDialogParamInit(&p); p.mode = SCE_NETCHECK_DIALOG_MODE_ADHOC_CONN; memcpy(p.npCommunicationId.data, "RIVR00001", 9);  /* que red ad hoc: la misma en todas las consolas */ p.timeoutUs = 0;  /* el sistema enciende el ad hoc y pide permiso */
    adhoc_up = 1;  /* desde aqui hay que apagarlo, aunque se cancele */
    if (step("dialogo ad hoc", sceNetCheckDialogInit(&p)) < 0) return "El sistema no abre la conexión ad hoc";
    vr_dialog = 1; while (sceNetCheckDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) press(); vr_dialog = 0;
    SceNetCheckDialogResult q; memset(&q, 0, sizeof q); int r = sceNetCheckDialogGetResult(&q); step("resultado", r < 0 ? r : q.result); sceNetCheckDialogTerm();
    if (r < 0 || q.result != SCE_COMMON_DIALOG_RESULT_OK) return "Conexión ad hoc cancelada";
    r = sceNetCtlAdhocGetState(&st); step("estado ad hoc", r < 0 ? r : st); return NULL;
}
static void wipe(const char *p) {  /* solo home_red */
    SceUID d = sceIoDopen(p); if (d < 0) return; SceIoDirent e; char b[512];
    while (memset(&e, 0, sizeof e), sceIoDread(d, &e) > 0) { snprintf(b, sizeof b, "%s/%s", p, e.d_name); if (SCE_S_ISDIR(e.d_stat.st_mode)) wipe(b); else sceIoRemove(b); }
    sceIoDclose(d); sceIoRmdir(p);
}
/* 1 wifi, 2 ad hoc, 3 internet; con cuantas consolas */
static void vr_red_launch(int mode, int players) {
    FILE *f = fopen(F_RED, "w"); if (!f) return; fprintf(f, "%s %d\n", mode == 2 ? "adhoc" : mode == 3 ? "internet" : "wifi", players); fclose(f);
    vr_log("red: se vuelve a abrir el juego\n"); extern void vr_log_flush(void); vr_log_flush(); vr_red_down(); int r = sceAppMgrLoadExec("app0:eboot.bin", NULL, NULL); vr_log("red: LoadExec %08x\n", (unsigned)r);
}
/* botones del menu En linea: 1 Wi-Fi, 2 internet, 3 ad hoc. Elegir cuantas consolas, con el juego en pausa */
static int choose(const char (*r)[MUI_ROW], int n, int first, const char *help) {  /* linea elegida, o -1 con circulo */
    int sel = first; old = 0xFFFFFFFFu;
    for (int redo = 1;;) {
        if (redo) show(r, n, sel, help);
        uint32_t p = press(); redo = p != 0;
        if (p & SCE_CTRL_UP) sel = sel > first ? sel - 1 : n - 1;
        if (p & SCE_CTRL_DOWN) sel = sel < n - 1 ? sel + 1 : first;
        if (p & SCE_CTRL_CIRCLE) return -1;
        if (p & SCE_CTRL_CROSS) return sel;
    }
}
void vr_red_menu(int k) {
    static const char H[5][MUI_ROW] = {"1. En todas: el mismo modo y el mismo número", "2. El juego se reinicia y busca a las otras", "3. Entráis directos a elegir personaje", "4. Cada consola mueve a su jugador", "Volver / Back"};
    if (!vr_mods_px && !(vr_mods_px = malloc(MUI_W * MUI_H * 4))) return;
    char r[5][MUI_ROW]; int n = 0, c; memset(r, 0, sizeof r); vr_gfx_idle();
    for (c = 2; c <= (k == 2 ? 2 : RED_MAX); c++) snprintf(r[n++], MUI_ROW, "%s: %d consolas / consoles", k == 1 ? "Wi-Fi" : k == 2 ? "Internet (IP)" : "Ad hoc", c);
    snprintf(r[n++], MUI_ROW, "Cómo se juega / How to play"); snprintf(r[n++], MUI_ROW, "Volver / Back");
    while ((c = choose((const char (*)[MUI_ROW])r, n, 0, "El mismo número en todas. El juego se reinicia para buscarlas\nSame number on all. The game restarts to find the others")) == n - 2)
        choose(H, 5, 4, "Same mode and number on all consoles; the game restarts and\nfinds them. You go straight to character select");
    if (c >= 0 && c < n - 2) vr_red_launch(k == 1 ? 1 : k == 2 ? 3 : 2, c + 2);
    vr_gfx_idle(); vr_mods_open = 0;
}
void vr_red_boot(void) {
    FILE *f = fopen(F_RED, "r"); if (!f) return;
    char m[16] = "", peer[40] = ""; red_cfg c; memset(&c, 0, sizeof c); c.players = 2; c.port = PORT; int n = fscanf(f, "%15s %d %d %39s %d", m, &c.players, &c.port, peer, &c.delay); fclose(f); sceIoRemove(F_RED);
    if (n < 1) return;
    if (c.players < 2 || c.players > RED_MAX) c.players = 2;
    if (!vr_mods_px && !(vr_mods_px = malloc(MUI_W * MUI_H * 4))) return;
    char r[3][MUI_ROW]; memset(r, 0, sizeof r); snprintf(r[0], MUI_ROW, "..."); show((const char (*)[MUI_ROW])r, 1, -1, "");
    int net = !strcmp(m, "internet"); c.adhoc = !strcmp(m, "adhoc");
    { SceIoStat s; memset(&s, 0, sizeof s); sceIoGetstat("ux0:data/rivals/data.win", &s); c.data = (uint32_t)s.st_size * 2654435761u; extern const char vr_build[]; for (const char *q = vr_build; *q; q++) c.data = (c.data ^ (uint8_t)*q) * 16777619u; }
    const char *e = net_up(c.adhoc); if (!e && net && !peer[0] && !ask_ip(peer, sizeof peer)) goto out;
    if (peer[0]) c.peer = peer;
    if (!e && red_open(&c) < 0) e = "No se puede abrir el puerto de red";
    if (e) { say(e, "Online play is not available"); goto out; }
    char t[MUI_ROW] = "", old[MUI_ROW] = "-"; SceNetCtlInfo in; memset(&in, 0, sizeof in); if (!c.adhoc) sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &in);
    SceUInt64 t0 = sceKernelGetProcessTimeWide();
    while (!red_lobby(t, sizeof t)) {
        if (c.adhoc && sceKernelGetProcessTimeWide() - t0 > 90000000ull) { red_cancel(); say("No se ha encontrado a nadie en 90 segundos", "Nobody found in 90 seconds"); goto out; }
        if (strcmp(t, old)) { strcpy(old, t); snprintf(r[0], MUI_ROW, "Jugadores / Players: %s", t); snprintf(r[1], MUI_ROW, c.adhoc ? "Ad hoc" : "%s:%d", in.ip_address, c.port); snprintf(r[2], MUI_ROW, "%s", peer);
            show((const char (*)[MUI_ROW])r, peer[0] ? 3 : 2, -1, "Abre el mismo modo en las otras consolas - Círculo: sin red\nOpen the same mode on the other consoles - Circle: offline"); }
        if (press() & SCE_CTRL_CIRCLE) { red_cancel(); goto out; }
    }
    wipe("ux0:data/rivals/home_red"); vr_red_home = 1; red_auto = 1;
out:
    if (!red_on) vr_red_down();
    vr_gfx_idle(); vr_mods_open = 0;
}
