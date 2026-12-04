/* Capa nativa de la Vita, segundo bloque de KERNEL32 (roadmap 3.1): TLS, modulo, tiempo, version,
   directorio actual, salida del proceso y la consola de GameMaker (WriteFile a stdout/stderr va al
   registro run.txt, como en el arnes de PC). Mismo convenio que imports_kernel32.c. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "x86rt.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>

void vr_log(const char *fmt, ...);
extern uint32_t vr_img_base;

#define ARG(i) LD32(esp + 4u + 4u * (i))
#define RET(n, v) do { g_esp = esp + 4u + 4u * (n); return (uint32_t)(v); } while (0)
#define FIRST(name) do { static int once; if (!once) { once = 1; vr_log("  importacion %s\n", name); } } while (0)
#define W32(p) ((uint32_t)(uintptr_t)(p))

/* TLS de Windows: 64 ranuras; un solo hilo por ahora (con hilos: una tabla por hilo) */
static uint32_t tls_used[64], tls_val[64];
uint64_t imp_KERNEL32_TlsAlloc(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("TlsAlloc");
    for (uint32_t i = 0; i < 64; i++) if (!tls_used[i]) { tls_used[i] = 1; tls_val[i] = 0; RET(0, i); }
    RET(0, 0xFFFFFFFFu);
}
uint64_t imp_KERNEL32_TlsFree(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("TlsFree");
    if (ARG(0) < 64) tls_used[ARG(0)] = 0;
    RET(1, 1);
}
uint64_t imp_KERNEL32_TlsGetValue(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("TlsGetValue");
    RET(1, ARG(0) < 64 ? tls_val[ARG(0)] : 0);
}
uint64_t imp_KERNEL32_TlsSetValue(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("TlsSetValue");
    if (ARG(0) < 64) tls_val[ARG(0)] = ARG(1);
    RET(2, ARG(0) < 64);
}
uint64_t imp_KERNEL32_EncodePointer(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("EncodePointer"); RET(1, ARG(0));
}
uint64_t imp_KERNEL32_DecodePointer(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("DecodePointer"); RET(1, ARG(0));
}

/* Modulos: solo existe el propio juego; las DLL "no estan" (la CRT y el runtime tienen alternativas) */
static void logw(const char *what, uint32_t a) {
    char b[128]; int i = 0;
    if (a) for (const uint16_t *w = P(a); *w && i < 120; w++) b[i++] = *w < 128 ? (char)*w : '?';
    b[i] = 0;
    vr_log("  %s(%s)\n", what, a ? b : "NULL");
}
uint64_t imp_KERNEL32_GetModuleHandleW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetModuleHandleW");
    if (!ARG(0)) RET(1, vr_img_base);
    logw("GetModuleHandleW", ARG(0));
    RET(1, 0);
}
uint64_t imp_KERNEL32_GetModuleHandleExW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetModuleHandleExW");
    uint32_t flags = ARG(0), name = ARG(1), out = ARG(2);
    /* FROM_ADDRESS (4) o NULL: el propio juego */
    uint32_t h = (flags & 4u) || !name ? vr_img_base : 0;
    if (!h) logw("GetModuleHandleExW", name);
    if (out) ST32(out, h);
    RET(3, h != 0);
}
uint64_t imp_KERNEL32_GetProcAddress(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetProcAddress");
    uint32_t n = ARG(1);
    if (n >> 16) vr_log("  GetProcAddress(%08x, %s) = 0\n", (unsigned)ARG(0), (const char *)P(n));
    else vr_log("  GetProcAddress(%08x, #%u) = 0\n", (unsigned)ARG(0), (unsigned)n);
    RET(2, 0);
}
uint64_t imp_KERNEL32_FreeLibrary(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("FreeLibrary"); RET(1, 1);
}
uint64_t imp_KERNEL32_LoadLibraryW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("LoadLibraryW");
    logw("LoadLibraryW", ARG(0));
    RET(1, 0);
}
/* El juego cree estar en C:\Rivals\ (las rutas se traduciran a ux0:data/rivals/ en CreateFileW) */
static const char exe_path[] = "C:\\Rivals\\RivalsofAether.exe";
uint64_t imp_KERNEL32_GetModuleFileNameW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetModuleFileNameW");
    uint32_t buf = ARG(1), n = ARG(2), len = sizeof exe_path - 1, k = len < n ? len : n - 1;
    for (uint32_t i = 0; i < k; i++) ((uint16_t *)P(buf))[i] = (uint8_t)exe_path[i];
    if (n) ((uint16_t *)P(buf))[k] = 0;
    RET(3, k);
}
uint64_t imp_KERNEL32_GetCurrentDirectoryW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCurrentDirectoryW");
    static const char d[] = "C:\\Rivals";
    uint32_t n = ARG(0), buf = ARG(1);
    if (n < sizeof d) RET(2, sizeof d);
    for (uint32_t i = 0; i < sizeof d; i++) ((uint16_t *)P(buf))[i] = (uint8_t)d[i];
    RET(2, sizeof d - 1);
}
uint64_t imp_KERNEL32_GetCurrentDirectoryA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCurrentDirectoryA");
    static const char d[] = "C:\\Rivals";
    uint32_t n = ARG(0), buf = ARG(1);
    if (n < sizeof d) RET(2, sizeof d);
    memcpy(P(buf), d, sizeof d);
    RET(2, sizeof d - 1);
}
uint64_t imp_KERNEL32_SetCurrentDirectoryA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetCurrentDirectoryA");
    vr_log("  SetCurrentDirectoryA(%s)\n", (const char *)P(ARG(0)));
    RET(1, 1);
}

/* Tiempo y espera */
uint64_t imp_KERNEL32_GetTickCount(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetTickCount");
    RET(0, (uint32_t)(sceKernelGetProcessTimeWide() / 1000u));
}
uint64_t imp_KERNEL32_Sleep(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("Sleep");
    uint32_t ms = ARG(0);
    if (ms) sceKernelDelayThread(ms * 1000u); else sceKernelDelayThread(100);
    RET(1, 0);
}

/* Proceso, version, idioma */
uint64_t imp_KERNEL32_GetCurrentProcess(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCurrentProcess"); RET(0, 0xFFFFFFFFu);
}
uint64_t imp_KERNEL32_IsDebuggerPresent(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("IsDebuggerPresent"); RET(0, 0);
}
uint64_t imp_KERNEL32_GetVersionExW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetVersionExW");
    uint32_t v = ARG(0);  /* OSVERSIONINFOW: tamano, mayor, menor, build, plataforma */
    ST32(v + 4, 6); ST32(v + 8, 1); ST32(v + 12, 7601); ST32(v + 16, 2);  /* Windows 7 SP1 */
    RET(1, 1);
}
uint64_t imp_KERNEL32_SetErrorMode(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetErrorMode"); RET(1, 0);
}
uint64_t imp_KERNEL32_GetOEMCP(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetOEMCP"); RET(0, 437);
}
uint64_t imp_KERNEL32_GetUserDefaultLCID(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetUserDefaultLCID"); RET(0, 0x0C0A);  /* espanol */
}
uint64_t imp_KERNEL32_GetEnvironmentVariableW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetEnvironmentVariableW");
    logw("GetEnvironmentVariableW", ARG(0));
    RET(3, 0);  /* no existe */
}
uint64_t imp_KERNEL32_SetEnvironmentVariableW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetEnvironmentVariableW"); RET(2, 1);
}
uint64_t imp_KERNEL32_ExitProcess(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    vr_log("ExitProcess(%u)\n", (unsigned)ARG(0));
    sceKernelExitProcess((int)ARG(0));
    RET(1, 0);
}
uint64_t imp_KERNEL32_TerminateProcess(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    vr_log("TerminateProcess(%u)\n", (unsigned)ARG(1));
    sceKernelExitProcess((int)ARG(1));
    RET(2, 0);
}
uint64_t imp_KERNEL32_OutputDebugStringA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    vr_log("  OutputDebugString: %s\n", (const char *)P(ARG(0)));
    RET(1, 0);
}
uint64_t imp_KERNEL32_lstrlenA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("lstrlenA");
    RET(1, ARG(0) ? strlen((const char *)P(ARG(0))) : 0);
}

/* Consola de GameMaker: lo que escribe en stdout/stderr va al registro */
uint64_t imp_KERNEL32_SetStdHandle(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetStdHandle"); RET(2, 1);
}
uint64_t imp_KERNEL32_GetConsoleMode(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetConsoleMode"); RET(2, 0);
}
uint64_t imp_KERNEL32_GetConsoleOutputCP(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetConsoleOutputCP"); RET(0, 1252);
}
uint64_t imp_KERNEL32_FlushFileBuffers(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("FlushFileBuffers"); RET(1, 1);
}
uint64_t imp_KERNEL32_WriteFile(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("WriteFile");
    uint32_t h = ARG(0), buf = ARG(1), n = ARG(2), done = ARG(3);
    if (h >= 0x100 && h <= 0x108) {  /* consola (GetStdHandle) */
        char t[256]; uint32_t k = n < 255 ? n : 255;
        for (uint32_t i = 0; i < k; i++) { char c = ((const char *)P(buf))[i]; t[i] = (c >= 32 || c == '\n') ? c : '.'; }
        t[k] = 0;
        vr_log("  consola: %s%s", t, (k && t[k - 1] == '\n') ? "" : "\n");
        if (done) ST32(done, n);
        RET(5, 1);
    }
    extern uint32_t vr_file_write(uint32_t h, uint32_t buf, uint32_t n, uint32_t done);  /* imports_files.c */
    RET(5, vr_file_write(h, buf, n, done));
}
