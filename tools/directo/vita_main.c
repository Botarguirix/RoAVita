/* Arranque de la VPK que se convierte sola: si el juego ya esta convertido lo abre; si no, lo convierte con convierte.c. */
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stdio.h>
#include <string.h>
#include "debugScreen.h"
#ifdef FOTO  /* solo para pruebas: vuelca la pantalla (en Vita3K no hay otra forma de capturarla) */
#include <psp2/display.h>
static void foto(void) { SceDisplayFrameBuf b = {sizeof b}; sceDisplayGetFrameBuf(&b, SCE_DISPLAY_SETBUF_NEXTFRAME); FILE *f = fopen("ux0:data/rivals/pantalla.raw", "wb"); if (f) { fwrite(b.base, 4, b.pitch * b.height, f); fclose(f); } }
#else
#define foto() (void)0
#endif
#include "convierte.h"
#include "datos.h"
#define pf psvDebugScreenPrintf
#define APP "ux0:app/RIVRUN001/"
#define DAT "ux0:data/rivals/"
int _newlib_heap_size_user = 280 << 20; unsigned sceUserMainThreadStackSize = 1 << 20;
static uint64_t t0; static FILE *reg; static int fa = -1, ultimo = -1;
static const char *const FASE[] = {"1/8 Comprobando RivalsofAether.exe", "2/8 Preparando el ejecutable", "3/8 Traduciendo el juego", "4/8 Comprobando el resultado", "5/8 Comprobando data.win", "6/8 Texturas", "7/8 Sonidos", "8/8 data.win para la Vita"};
static uint32_t seg(void) { return (uint32_t)((sceKernelGetProcessTimeWide() - t0) / 1000000); }
static int avance(int f, uint32_t a, uint32_t b) {
    int p = (int)(100ull * a / b); SceCtrlData c; sceCtrlPeekBufferPositive(0, &c, 1);
    if (f != fa) { fa = f; ultimo = -1; if (reg) { fprintf(reg, "%u s: fase %d\n", (unsigned)seg(), f + 1); fflush(reg); } }
    if (p != ultimo) { ultimo = p; sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); char barra[41]; for (int i = 0; i < 40; i++) barra[i] = i < p * 40 / 100 ? '#' : '.'; barra[40] = 0;
        pf("\e[%d;1H  %s\e[%d;1H  [%s] %3d%%", 9 + 2 * f, FASE[f], 10 + 2 * f, barra, p); pf("\e[26;1H  Tiempo: %u min %02u s\e[K", (unsigned)seg() / 60, (unsigned)seg() % 60); if (f == CV_TRADUCE && p == 5) foto(); if (f == CV_FASES + DT_CORTA && p > 90) foto(); }
    return (c.buttons & SCE_CTRL_CIRCLE) && f >= CV_TRADUCE && f != CV_COMPRUEBA;
}
static int avance_d(int f, uint32_t a, uint32_t b) { return avance(CV_FASES + f, a, b); }
static int hay(const char *p) { SceIoStat s; return sceIoGetstat(p, &s) >= 0; }
static void escribe(const char *p, const void *b, int n) { SceUID f = sceIoOpen(p, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666); if (f >= 0) { sceIoWrite(f, b, n); sceIoClose(f); } }
static void espera(unsigned b) { SceCtrlData c; do { sceKernelDelayThread(50000); sceCtrlPeekBufferPositive(0, &c, 1); } while (c.buttons & b); do { sceKernelDelayThread(50000); sceCtrlPeekBufferPositive(0, &c, 1); } while (!(c.buttons & b)); }
static int igual(const char *a, const char *b, int n) { char x[128] = {0}, y[128] = {1}; SceUID f = sceIoOpen(a, SCE_O_RDONLY, 0); if (f >= 0) { sceIoRead(f, x, n); sceIoClose(f); } f = sceIoOpen(b, SCE_O_RDONLY, 0); if (f >= 0) { sceIoRead(f, y, n); sceIoClose(f); } return !memcmp(x, y, n); }
#define CAB 88  /* cabecera de fun.bin: identifica esta version */
static void abre(void) { int r = sceAppMgrLoadExec("app0:juego.bin", NULL, NULL); psvDebugScreenInit(); pf("\n  No se puede abrir el juego: %08x\n", (unsigned)r); sceKernelDelayThread(10000000); sceKernelExitProcess(0); }

static int chico(const char *p) { SceIoStat s; return sceIoGetstat(p, &s) >= 0 && s.st_size < 99038514; }  /* el de Steam mide eso */
int main(void) {
    int cod = igual("app0:fun.bin", APP "juego.ok", CAB);
    /* datos.ok: hechos aqui. Sin el, pero con todo lo convertido y sin data_steam.win: los trajo ya hechos del PC */
    int dat = hay(DAT "tex/datos.ok") || (hay(DAT "sonido.pak") && hay(DAT "tex/paginas.rvz") && hay(DAT "tex/paginas.bin") && hay(DAT "shdr") && !hay(DAT "data_steam.win") && !hay(DAT "data.t") && chico(DAT "data.win"));
    if (cod && dat) abre();
    /* con app0: montado la Vita no deja escribir en ux0:app/RIVRUN001 (8001000d; Vita3K si deja). Desmontado se puede, y LoadExec lo vuelve a montar. Desde aqui, app0: no existe */
    sceAppMgrUmount("app0:");
    scePowerSetArmClockFrequency(444); psvDebugScreenInit(); t0 = sceKernelGetProcessTimeWide(); reg = fopen(DAT "conversor.txt", "w");
    psvDebugScreenSetFont(psvDebugScreenScaleFont2x(psvDebugScreenGetFont()));
    pf("\e[2;1H  Rivals of Aether - primera vez\e[3;1H  Se va a convertir tu copia de Steam (ux0:data/rivals).\e[5;1H  Solo se hace una vez. Enchufa la consola.\e[6;1H  CIRCULO: parar (luego sigue por donde iba).");
    conv c = {DAT "RivalsofAether.exe", APP "fun.bin", APP "nat.txt", APP "plantilla.bin", APP "juego.bin", APP "juego.est", avance, ""};
    datos_c d = {DAT, DAT, avance_d, ""}; const char *mal = c.error; int r = cod ? 0 : convierte(&c);
    if (!r && !cod) { char h[CAB]; SceUID f = sceIoOpen(APP "fun.bin", SCE_O_RDONLY, 0); int n = sceIoRead(f, h, CAB); sceIoClose(f); escribe(APP "juego.ok", h, n); }
    if (!r && !dat) { mal = d.error; r = datos(&d); if (!r) escribe(DAT "tex/datos.ok", "1", 1); }
    if (reg) { fprintf(reg, "%u s: fin %d %s\n", (unsigned)seg(), r, mal); fclose(reg); }
    if (r) { pf("\e[28;1H  %s\n\n  Pulsa X para salir.\n", r == 2 ? "Parado. La proxima vez sigue desde aqui." : mal); foto(); espera(SCE_CTRL_CROSS); sceKernelExitProcess(0); return 0; }
    pf("\e[28;1H  Listo. Abriendo el juego...\n"); sceKernelDelayThread(1500000); abre(); return 0;
}
