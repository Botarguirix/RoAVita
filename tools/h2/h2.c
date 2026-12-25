/* Arnes de PC (roadmap H2): ejecuta el juego traducido como programa de Windows de 32 bits, con
   las DLL reales de Windows en lugar de la capa nativa de la Vita.
   Uso: rivals_h2.exe "<carpeta del juego>\RivalsofAether.exe" [argumentos para el juego]
   Registro: h2_log.txt en la carpeta actual (importaciones llamadas, trampas).
   - Carga y reubica la imagen del exe (imgload.c) y rellena la IAT con direcciones ficticias que
     dispatch() convierte en imp_* (h2_imports.c: puentes a las DLL reales).
   - Escribe en cada funcion de la copia de .text un `call _h2_enter`, para que Windows pueda
     llamar a funciones del juego (procedimiento de ventana, hilos...).
   - El juego corre en un hilo con pila grande: esa pila es la pila emulada (ver h2_asm.S). */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <intrin.h>
#include "../x86rt.h"
#include "../imgload.h"
static int high_on;  /* H2_HIGHMEM (definicion mas abajo) */

X86_TLS uint32_t g_esp, g_fs[16], g_fpucw = 0x27F;
X86_TLS double g_fpr[8];
X86_TLS uint32_t g_ftop, g_fsw;
void h2_log(const char *fmt, ...);
X86_TLS uint32_t g_trace[64], g_trace_n;
static void dump_trace(void) {
    h2_log("rastro (ultimas funciones traducidas, la mas reciente al final):");
    uint32_t n = g_trace_n, k = n > 64 ? n - 64 : 0;
    for (; k < n; k++) h2_log(" %x", (unsigned)g_trace[k & 63u]);
    h2_log("\n");
}

typedef struct { uint32_t s2_top, esp_out; double fpret; uint32_t has_fp, tmp_eax; uint8_t *s2; } h2t;  /* desplazamientos usados en h2_asm.S */
uint64_t h2_call_real(h2t *t, uint32_t emu_esp, uint32_t ecx, uint32_t edx, void *fn);
void h2_enter(void);
void imp_init(void);
const char *imp_name(uint32_t a);

static DWORD tls_idx;
static img_info img;
static FILE *logf;
static char game_exe[MAX_PATH];
static WCHAR game_exe_w[MAX_PATH];
static CRITICAL_SECTION log_cs;
#define S2_SIZE (64u << 20)

void h2_log(const char *fmt, ...) {
    va_list ap;
    EnterCriticalSection(&log_cs);
    va_start(ap, fmt);
    vfprintf(logf, fmt, ap);
    va_end(ap);
    fflush(logf);
    LeaveCriticalSection(&log_cs);
}

/* Estado del hilo: la pila S2 para el codigo C y el bloque fs: emulado (TEB). */
h2t *h2_self(void) {
    h2t *t = TlsGetValue(tls_idx);
    if (t) return t;
    t = calloc(1, sizeof *t);
    t->s2 = VirtualAlloc(NULL, S2_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!t->s2) { h2_log("sin memoria para la pila S2\n"); ExitProcess(3); }
    t->s2_top = (uint32_t)(uintptr_t)(t->s2 + S2_SIZE - 64);
    g_fs[0] = 0xFFFFFFFFu;                         /* fin de la cadena SEH */
    g_fs[1] = (uint32_t)__readfsdword(4);          /* limites de la pila real (S1) */
    g_fs[2] = (uint32_t)__readfsdword(8);
    g_fs[6] = (uint32_t)(uintptr_t)&g_fs[0];       /* fs:[0x18]: el propio bloque */
    g_fs[9] = GetCurrentThreadId();                /* fs:[0x24] */
    g_fs[12] = (uint32_t)__readfsdword(0x30);      /* fs:[0x30]: el PEB real */
    g_fpucw = 0x27F;
    TlsSetValue(tls_idx, t);
    h2_log("hilo %lu: pila S2 en %p\n", GetCurrentThreadId(), t->s2);
    return t;
}

/* Depuracion (X86C_LOGRET de x86c.py): argumentos y valor de vuelta de funciones concretas */
/* ultimas 40 llamadas a funciones integradas (YYGML_CallLegacyFunction 0x5549FD0): se vuelcan con YYError */
static char call_ring[40][200];
static uint32_t call_k;
static void rv_text(char *o, size_t n, uint32_t rv) {
    uint32_t k = LD32(rv + 12) & 0xFFFFFFu;
    if (k == 1 && LD32(rv) && LD32(LD32(rv))) {  /* STRING: RefString -> char* */
        const char *c = P(LD32(LD32(rv))); size_t j = 0; o[j++] = 34;
        for (; *c && j < n - 3 && j < 40; c++) o[j++] = (*c >= 32 && *c < 127) ? *c : '?';
        o[j++] = 34; o[j] = 0;
    } else if (k == 0 || k == 13) snprintf(o, n, "%g", LDD(rv));
    else snprintf(o, n, "k%x:%08x", (unsigned)k, (unsigned)LD32(rv));
}
static void dump_calls(void) {
    h2_log("ultimas llamadas a funciones integradas (la mas reciente al final):\n");
    for (uint32_t k = call_k > 40 ? call_k - 40 : 0; k < call_k; k++) h2_log("  %s\n", call_ring[k % 40]);
}
static void log_str(const char *what, uint32_t p) {
    MEMORY_BASIC_INFORMATION mb;
    if (!p || !VirtualQuery(P(p), &mb, sizeof mb) || mb.State != MEM_COMMIT) return;
    char txt[400]; int k = 0;
    for (const char *c = P(p); *c && k < 399; c++) txt[k++] = (*c >= 32 && *c < 127) ? *c : '.';
    txt[k] = 0;
    h2_log("    %s: %s\n", what, txt);
}
void h2_logargs(uint32_t f, uint32_t esp, uint32_t ecx, uint32_t edx) {
    if (f == 0x5549fd0u) {  /* CallLegacyFunction(self, other, result, argc, id, args**) */
        uint32_t argc = LD32(esp + 16), id = LD32(esp + 20), args = LD32(esp + 24);
        uint32_t tab = LD32(D(0x6063B90u)), ent = tab + id * 0x4Cu;  /* la tabla se reserva al arrancar: puntero */
        char nm[40] = "?";
        MEMORY_BASIC_INFORMATION mb;
        if (tab && VirtualQuery(P(ent), &mb, sizeof mb) && mb.State == MEM_COMMIT) {
            const char *c = P(ent); int j = 0;  /* nombre dentro de la entrada */
            for (; j < 39 && c[j] >= 32 && c[j] < 127; j++) nm[j] = c[j];
            nm[j] = 0; if (!j) { uint32_t q = LD32(ent); if (q && VirtualQuery(P(q), &mb, sizeof mb) && mb.State == MEM_COMMIT) {
                c = P(q); for (j = 0; j < 39 && c[j] >= 32 && c[j] < 127; j++) nm[j] = c[j]; nm[j] = 0; } }
        }
        char *o = call_ring[call_k++ % 40]; int n = 0;
        n += snprintf(o + n, 200 - n, "#%u %s(", (unsigned)id, nm);
        for (uint32_t k = 0; k < argc && k < 3 && n < 180; k++) {
            char t[64]; rv_text(t, sizeof t, LD32(args + 4 * k));
            n += snprintf(o + n, 200 - n, "%s%s", k ? ", " : "", t);
        }
        snprintf(o + n, 200 - n, ")");
        if (getenv("H2_CALLS")) h2_log("  llamada %s\n", o);  /* todas, para comparar con la Vita */
        { const char *at = getenv("H2_TRACE_AT");  /* rastro de funciones traducidas en esa llamada */
          static int done; if (at && !done && strstr(o, at)) { done = 1; h2_log("H2_TRACE_AT %s:\n", o); dump_trace(); } }
    }
    if (f == 0x5578810u) {  /* funcion integrada (result, self, other, argc, args): vuelca los RValue */
        uint32_t argc = LD32(esp + 16), args = LD32(esp + 20);
        for (uint32_t k = 0; k < argc && k < 6; k++) {
            uint32_t rv = args + 16u * k;
            h2_log("    arg %u: kind %x flags %x val %08x %08x (double %g)\n", (unsigned)k, (unsigned)LD32(rv + 12),
                   (unsigned)LD32(rv + 8), (unsigned)LD32(rv), (unsigned)LD32(rv + 4), LDD(rv));
        }
    }
    if (f == 0x5549940u) {  /* YYError(fmt, ...): el mensaje de error de GML */
        dump_calls();
        dump_trace();
        uint32_t fmt = LD32(esp + 4);
        log_str("YYError formato", fmt);
        if (fmt && strstr((const char *)P(fmt), "%s")) log_str("YYError argumento 1", LD32(esp + 8));
        uint32_t a1 = LD32(esp + 8);
        if (a1) { h2_log("    bytes del argumento 1 (%08x):", (unsigned)a1);
                  for (int k = 0; k < 24; k++) h2_log(" %02x", (unsigned)LD8(a1 + k)); h2_log("\n"); }
    }
    h2_log("  > %x(%x, %x, %x, %x) ecx=%x edx=%x\n", (unsigned)f, (unsigned)LD32(esp + 4), (unsigned)LD32(esp + 8),
           (unsigned)LD32(esp + 12), (unsigned)LD32(esp + 16), (unsigned)ecx, (unsigned)edx);
}
void h2_logret(uint32_t f, uint32_t at, uint32_t eax) {
    h2_log("  < %x devuelve %x (ret en %x)\n", (unsigned)f, (unsigned)eax, (unsigned)at);
}

/* Llamada de codigo real a una funcion del juego (salto de entrada en la copia de .text). */
uint64_t h2_enter_c(uint32_t stub_ret, uint32_t emu_esp, uint32_t ecx, uint32_t edx) {
    h2t *t = TlsGetValue(tls_idx);
    uint32_t a = stub_ret - 5;
    xfn f = dispatch(a);
    uint64_t r = f(emu_esp, ecx, edx);
    t->esp_out = g_esp;
    return r;
}

/* Puente a una importacion real: la resuelve la primera vez y la llama sobre la pila emulada. */
static volatile LONG n_imp_calls;
/* ultimas 16 importaciones de cada hilo, con sus 3 primeros argumentos (se vuelcan en cada excepcion) */
static X86_TLS const char *imp_ring_n[16];
static X86_TLS uint32_t imp_ring_a[16][3], imp_ring_k;
static void dump_imports(void) {
    h2_log("ultimas importaciones del hilo (la mas reciente al final):\n");
    for (uint32_t k = imp_ring_k > 16 ? imp_ring_k - 16 : 0; k < imp_ring_k; k++)
        h2_log("  %s(%x, %x, %x)\n", imp_ring_n[k & 15], (unsigned)imp_ring_a[k & 15][0],
               (unsigned)imp_ring_a[k & 15][1], (unsigned)imp_ring_a[k & 15][2]);
}
uint64_t h2_real(uint32_t esp, uint32_t ecx, uint32_t edx, void **slot, const char *dll, const char *fn, int i) {
    if (!*slot) {
        HMODULE m = LoadLibraryA(dll);
        void *p = m ? (void *)GetProcAddress(m, (fn[0] == '#') ? MAKEINTRESOURCEA(atoi(fn + 1)) : fn) : NULL;
        h2_log("importacion %d %s!%s -> %p\n", i, dll, fn, p);
        if (!p) { h2_log("  no se encuentra: TRAP\n"); TRAP(0xFFF00000u + 16u * i); }
        *slot = p;
    }
    if (InterlockedIncrement(&n_imp_calls) <= 2000) h2_log("  llamada %s!%s\n", dll, fn);
    { uint32_t k = imp_ring_k++ & 15; imp_ring_n[k] = fn;
      imp_ring_a[k][0] = LD32(esp + 4); imp_ring_a[k][1] = LD32(esp + 8); imp_ring_a[k][2] = LD32(esp + 12); }
    h2t *t = h2_self();
    uint64_t r = h2_call_real(t, esp, ecx, edx, *slot);
    g_esp = t->esp_out;
    if (t->has_fp) FPUSH(t->fpret);  /* devolvio un double en el st(0) real */
    return r;
}

/* Sustituciones: el juego busca data.win junto a "su" exe. */
uint64_t imp_KERNEL32_GetModuleFileNameW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    HMODULE m = (HMODULE)(uintptr_t)LD32(esp + 4);
    WCHAR *buf = P(LD32(esp + 8));
    DWORD n = LD32(esp + 12), r;
    if (m == NULL || m == GetModuleHandleW(NULL)) {
        r = (DWORD)wcslen(game_exe_w);
        if (r >= n) r = n ? n - 1 : 0;
        memcpy(buf, game_exe_w, r * 2); if (n) buf[r] = 0;
    } else r = GetModuleFileNameW(m, buf, n);
    g_esp = esp + 4 + 12;
    return r;
}
uint64_t imp_KERNEL32_GetModuleFileNameA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    HMODULE m = (HMODULE)(uintptr_t)LD32(esp + 4);
    char *buf = P(LD32(esp + 8));
    DWORD n = LD32(esp + 12), r;
    if (m == NULL || m == GetModuleHandleW(NULL)) {
        r = (DWORD)strlen(game_exe);
        if (r >= n) r = n ? n - 1 : 0;
        memcpy(buf, game_exe, r); if (n) buf[r] = 0;
    } else r = GetModuleFileNameA(m, buf, n);
    g_esp = esp + 4 + 12;
    return r;
}

/* Partida en red en el PC (red.c): H2_RED="mipuerto:puertodelotro[:%perdida[:retardo]]", dos copias en este mismo equipo;
   H2_PADS="paso:botones hex[:duracion],..." es el mando de esta copia; H2_HOME=carpeta de partidas (nunca las de Steam). */
#include "../red.h"
extern char h2_start_dir[MAX_PATH];
typedef struct { DWORD n; uint8_t g[12]; } XINPUT_ST;
static DWORD WINAPI red_xinput(DWORD k, XINPUT_ST *s) {
    uint8_t g[12]; static DWORD pk[4]; static uint8_t old[4][12]; if (k > 3 || !s || !red_pad((int)k, g)) return ERROR_DEVICE_NOT_CONNECTED;
    if (memcmp(g, old[k], 4)) { extern volatile uint32_t rt_input_edge; rt_input_edge = 1; }
    if (memcmp(g, old[k], 12)) { memcpy(old[k], g, 12); pk[k]++; }
    s->n = pk[k]; memcpy(s->g, g, 12); return 0;
}
/* Mando en directo (H2_MANDO=1): lee <carpeta de arranque>\\mando.txt ("botones hex:pasos ..."; "kN:0" saca de la pantalla al
   luchador N, para acabar combates en las pruebas), lo borra y al terminar guarda captura.bmp. Lo maneja tools/h2/jugar.py. */
volatile int h2_shot;
/* botones de XInput en los 16 bits bajos; palanca izquierda en 10000 derecha, 20000 izquierda, 40000 arriba, 80000 abajo, 100000 a medias (andar) */
static void pad_bits(uint8_t *g, unsigned b) {
    int v = b & 0x100000 ? 16000 : 32767; int16_t x = (int16_t)(b & 0x10000 ? v : b & 0x20000 ? -v : 0), y = (int16_t)(b & 0x40000 ? v : b & 0x80000 ? -v : 0);
    memset(g, 0, 12); g[0] = (uint8_t)b; g[1] = (uint8_t)(b >> 8); memcpy(g + 4, &x, 2); memcpy(g + 6, &y, 2);
}
static int mando(unsigned *b) {
    static int on = -1; static char buf[8192], *p; static unsigned cb, cd, left; char f[MAX_PATH + 16];
    if (on < 0) on = getenv("H2_MANDO") != NULL;
    if (!on) return 0;
    if (left) { left--; *b = cb; return 1; }
    while (p) {
        int u; while (*p == ' ' || *p == '\n' || *p == '\r') p++;
        if (!*p) { p = NULL; h2_shot = 1; break; }
        if (*p == 'p') { extern void h2_cursor(int, float, float); int q = 0; float x = 0, y = 0; sscanf(p + 1, "%d,%f,%f", &q, &x, &y); h2_cursor(q, x, y); while (*p && *p != ' ') p++; continue; }
        if (*p == 'n') { extern int h2_nan_ask; h2_nan_ask = 1; p++; continue; }
        if (*p == 'k') { extern void h2_ko(int); h2_ko(atoi(p + 1)); while (*p && *p != ' ') p++; continue; }
        if (sscanf(p, "%x:%u%n", &cb, &cd, &u) != 2) { p = NULL; h2_shot = 1; break; }
        p += u; if (cd) { left = cd - 1; *b = cb; return 1; }
    }
    if (!h2_shot && red_n % 4 == 0) { snprintf(f, sizeof f, "%s\\mando.txt", h2_start_dir); FILE *h = fopen(f, "rb"); if (h) { size_t r = fread(buf, 1, sizeof buf - 1, h); buf[r] = 0; fclose(h); if (r) { DeleteFileA(f); p = buf; } } }
    *b = 0; return 1;
}
void h2_red_pad(uint8_t *g) {
    { unsigned m; if (mando(&m)) { pad_bits(g, m); return; } }
    static struct { unsigned f, b, d; } s[1024]; static int n = -1, k;
    if (n < 0) { n = 0; const char *e = getenv("H2_PADS"); int u; while (e && *e && n < 1024) { s[n].d = 6; if (sscanf(e, "%u:%x%n", &s[n].f, &s[n].b, &u) != 2) break; e += u; if (*e == ':' && sscanf(e + 1, "%u%n", &s[n].d, &u) == 1) e += 1 + u; n++; if (*e == ',') e++; } }
    unsigned b = 0; for (k = 0; k < n; k++) if (red_n >= s[k].f && red_n < s[k].f + s[k].d) b |= s[k].b;
    pad_bits(g, b);
}
static void h2_red_init(void) {
    const char *e = getenv("H2_RED"); red_cfg c; int o = 0; static char peer[40]; if (!e) return; memset(&c, 0, sizeof c); c.players = 2;
    if (sscanf(e, "%d:%d:%d:%d:%d", &c.port, &o, &c.loss, &c.delay, &c.players) < 2 || !getenv("H2_HOME")) { h2_log("H2_RED: hacen falta los dos puertos y H2_HOME\n"); ExitProcess(3); }
    snprintf(peer, sizeof peer, "127.0.0.1:%d", o); if (c.players < 1 || c.players > RED_MAX) c.players = 2;  /* 1: jugar.py, reloj fijo sin nadie mas */
    if (c.players > 2) { extern int red_pc_lo, red_pc_hi; red_pc_lo = o; red_pc_hi = o + c.players - 1; } else c.peer = peer;  /* 3 o 4 copias: el segundo numero es el primer puerto */
    red_auto = getenv("H2_AUTO") != NULL; if (red_open(&c) < 0) ExitProcess(3);
    for (int i = 0; !red_lobby(NULL, 0); i++) { Sleep(5); if (i > 12000) { h2_log("red: nadie\n"); ExitProcess(3); } }
}
/* El juego solo lee los mandos si GetActiveWindow() es su ventana (0x568e01a). Con varias copias en red, la que pierde el foco se
   quedaba sin NINGUN mando y se separaba de las demas. En red, siempre la suya, como en la Vita (imports_user32.c). */
uint64_t imp_USER32_GetActiveWindow(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; g_esp = esp + 4; return red_on ? LD32(D(0x60662f4u)) : (uint32_t)(uintptr_t)GetActiveWindow();
}
uint64_t imp_KERNEL32_GetSystemTimeAsFileTime(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FILETIME f; GetSystemTimeAsFileTime(&f);
    if (red_on) { uint64_t t = red_filetime(); f.dwLowDateTime = (DWORD)t; f.dwHighDateTime = (DWORD)(t >> 32); }
    memcpy(P(LD32(esp + 4)), &f, 8); g_esp = esp + 4 + 4; return 0;
}
/* Partidas del arnes: siempre en su carpeta (H2_HOME o <carpeta de arranque>\\home), nunca en las del juego de Steam */
static const wchar_t *h2_home(void) {
    static wchar_t h[MAX_PATH]; if (h[0]) return h;
    const char *e = getenv("H2_HOME"); char b[MAX_PATH]; if (e) snprintf(b, sizeof b, "%s", e); else { snprintf(b, sizeof b, "%s\\home", h2_start_dir); }
    CreateDirectoryA(b, NULL); MultiByteToWideChar(CP_ACP, 0, b, -1, h, MAX_PATH); return h;
}
uint64_t imp_KERNEL32_GetEnvironmentVariableW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; const wchar_t *v = P(LD32(esp + 4)); wchar_t *o = P(LD32(esp + 8)); DWORD n = LD32(esp + 12), r;
    if (!_wcsicmp(v, L"LOCALAPPDATA") || !_wcsicmp(v, L"APPDATA") || !_wcsicmp(v, L"USERPROFILE")) {
        const wchar_t *h = h2_home(); r = (DWORD)wcslen(h); if (r < n) memcpy(o, h, 2 * (r + 1)); else r++;
        h2_log("  %%%ls%% -> %ls\n", v, h);
    } else r = GetEnvironmentVariableW(v, o, n);
    g_esp = esp + 4 + 12; return r;
}
uint64_t imp_SHELL32_SHGetFolderPathW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; wchar_t *o = P(LD32(esp + 20)); HRESULT r = 0; wcscpy(o, h2_home());
    h2_log("  SHGetFolderPathW(%x) = %ls\n", (unsigned)LD32(esp + 8), o); g_esp = esp + 4 + 20; return (uint32_t)r;
}

/* GetProcAddress: se registra que nombre pide el juego (la CRT busca APIs opcionales). */
uint64_t imp_KERNEL32_GetProcAddress(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    HMODULE m = (HMODULE)(uintptr_t)LD32(esp + 4);
    uint32_t n = LD32(esp + 8);
    FARPROC p = GetProcAddress(m, (LPCSTR)(uintptr_t)n);
    if (p && red_on && n >> 16 && !strcmp((const char *)(uintptr_t)n, "XInputGetState")) p = (FARPROC)(void *)red_xinput;
    char mod[MAX_PATH] = "?";
    GetModuleFileNameA(m, mod, MAX_PATH);
    const char *base = strrchr(mod, 92); base = base ? base + 1 : mod;
    if (n >> 16) h2_log("  GetProcAddress(%s, %s) = %p\n", base, (const char *)(uintptr_t)n, (void *)p);
    else h2_log("  GetProcAddress(%s, #%u) = %p\n", base, (unsigned)n, (void *)p);
    g_esp = esp + 4 + 8;
    return (uint32_t)(uintptr_t)p;
}

/* WriteFile: se registra lo que escribe el juego (su registro de errores, la consola). */
uint64_t imp_KERNEL32_WriteFile(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    HANDLE h = (HANDLE)(uintptr_t)LD32(esp + 4);
    const char *buf = P(LD32(esp + 8));
    DWORD n = LD32(esp + 12), done = 0;
    char txt[256]; DWORD k = n < 255 ? n : 255;
    for (DWORD i = 0; i < k; i++) txt[i] = (buf[i] >= 32 && buf[i] < 127) ? buf[i] : '.';
    txt[k] = 0;
    h2_log("  WriteFile(%p, %lu bytes): %s\n", (void *)h, (unsigned long)n, txt);
    { extern uint32_t vr_pool_used(void);  /* H2_HIGHMEM: heap vivo del juego en cada mensaje */
      if (high_on > 0) h2_log("    heap vivo: %u KiB\n", (unsigned)(vr_pool_used() >> 10)); }
    BOOL r = WriteFile(h, buf, n, &done, (LPOVERLAPPED)(uintptr_t)LD32(esp + 20));
    if (LD32(esp + 16)) ST32(LD32(esp + 16), done);
    g_esp = esp + 4 + 20;
    return (uint32_t)r;
}

/* CreateFileW: con H2_CALLS se anota cada apertura y su resultado (para comparar con la Vita) */
uint64_t imp_KERNEL32_CreateFileW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    const wchar_t *n = (const wchar_t *)P(LD32(esp + 4));
    HANDLE h = CreateFileW(n, LD32(esp + 8), LD32(esp + 12), (LPSECURITY_ATTRIBUTES)(uintptr_t)LD32(esp + 16),
                           LD32(esp + 20), LD32(esp + 24), (HANDLE)(uintptr_t)LD32(esp + 28));
    if (getenv("H2_CALLS")) h2_log("  CreateFileW(%ls) -> %s\n", n, h == INVALID_HANDLE_VALUE ? "no existe" : "ok");
    g_esp = esp + 4 + 28;
    return (uint32_t)(uintptr_t)h;
}

/* D3D11CreateDevice: la real y, con H2_D3D, ganchos para registrar lo que manda el juego (h2_d3dlog.c) */
char h2_start_dir[MAX_PATH];
uint64_t imp_d3d11_D3D11CreateDevice(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    typedef HRESULT (WINAPI *fn)(void *, int, HMODULE, UINT, const void *, UINT, UINT, void **, void *, void **);
    fn f = (fn)(void *)GetProcAddress(LoadLibraryA("d3d11.dll"), "D3D11CreateDevice");
    uint32_t a[10]; for (int i = 0; i < 10; i++) a[i] = LD32(esp + 4 + 4 * i);
    HRESULT r = f(P(a[0]), (int)a[1], (HMODULE)P(a[2]), a[3], P(a[4]), a[5], a[6], (void **)P(a[7]), P(a[8]), (void **)P(a[9]));
    extern void h2_d3d_hook(void *, void *);
    if (SUCCEEDED(r) && a[7] && a[9]) h2_d3d_hook(P(LD32(a[7])), P(LD32(a[9])));
    g_esp = esp + 4 + 40;
    return (uint32_t)r;
}

/* LoadLibraryW: con H2_NOSTEAM=1 steam_api.dll "no existe", como en la Vita (el juego sigue sin Steam
   gracias a rtn_56ac1a0); sirve para reproducir en PC los caminos del GML sin Steam. */
uint64_t imp_KERNEL32_LoadLibraryW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    const wchar_t *n = (const wchar_t *)P(LD32(esp + 4));
    HMODULE m;
    if (getenv("H2_NOSTEAM") && n && wcsstr(n, L"steam_api")) { m = NULL; SetLastError(126); h2_log("  LoadLibraryW(steam_api) -> NULL (H2_NOSTEAM)\n"); }
    else m = LoadLibraryW(n);
    g_esp = esp + 4 + 4;
    return (uint32_t)(uintptr_t)m;
}

/* Teclado: el juego consulta el estado de las teclas directamente (moverse en menus y en combate),
   asi que las teclas programadas (H2_KEYS, h2_present.c) tienen que verse tambien aqui. */
extern volatile uint8_t h2_keys_down[256];
uint64_t imp_USER32_GetKeyState(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    int vk = (int)LD32(esp + 4);
    SHORT r = red_on ? 0 : GetKeyState(vk);
    if (vk >= 0 && vk < 256 && h2_keys_down[vk]) r |= (SHORT)0x8000;
    g_esp = esp + 4 + 4;
    return (uint16_t)r;
}
uint64_t imp_USER32_GetAsyncKeyState(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    int vk = (int)LD32(esp + 4);
    SHORT r = red_on ? 0 : GetAsyncKeyState(vk);
    if (vk >= 0 && vk < 256 && h2_keys_down[vk]) r |= (SHORT)0x8000;
    g_esp = esp + 4 + 4;
    return (uint16_t)r;
}

/* Excepciones (accesos invalidos en el codigo C): se registran antes de que el proceso muera. */
static LONG CALLBACK veh(EXCEPTION_POINTERS *e) {
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if (c == 0x406D1388 || c == DBG_PRINTEXCEPTION_C || c == 0x4001000Au) return EXCEPTION_CONTINUE_SEARCH;  /* nombres de hilo, OutputDebugString */
    if (c == EXCEPTION_ACCESS_VIOLATION && e->ExceptionRecord->NumberParameters >= 2 && getenv("H2_TEXT_NOREAD")) {
        uint8_t *lo = img.base + (img.text_lo - img.base0), *hi = lo + (img.text_hi - img.text_lo);
        uint8_t *a = (uint8_t *)e->ExceptionRecord->ExceptionInformation[1];
        if (a >= lo && a < hi) {  /* lectura de .text como datos: se anota, la pagina pasa a legible */
            DWORD old;
            h2_log("LECTURA DE .text: %08x (sin reubicar %08x) desde eip %08lx\n", (unsigned)(uintptr_t)a,
                   (unsigned)((uintptr_t)a - g_delta), (unsigned long)e->ContextRecord->Eip);
            dump_trace();
            VirtualProtect((void *)((uintptr_t)a & ~0xFFFu), 4096, PAGE_EXECUTE_READ, &old);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    h2_log("EXCEPCION %08lx en eip %08lx (hilo %lu)", c, (unsigned long)e->ContextRecord->Eip, GetCurrentThreadId());
    if (c == EXCEPTION_ACCESS_VIOLATION && e->ExceptionRecord->NumberParameters >= 2)
        h2_log(" %s %08lx", e->ExceptionRecord->ExceptionInformation[0] ? "escribiendo" : "leyendo",
               (unsigned long)e->ExceptionRecord->ExceptionInformation[1]);
    HMODULE m = NULL; char mod[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)(uintptr_t)e->ContextRecord->Eip, &m)) GetModuleFileNameA(m, mod, MAX_PATH);
    const char *b = strrchr(mod, 92); b = b ? b + 1 : mod;
    h2_log(" [%s+%lx] esp %08lx ebp %08lx eax %08lx ecx %08lx edx %08lx\n", b,
           (unsigned long)(e->ContextRecord->Eip - (DWORD)(uintptr_t)m),
           (unsigned long)e->ContextRecord->Esp, (unsigned long)e->ContextRecord->Ebp,
           (unsigned long)e->ContextRecord->Eax, (unsigned long)e->ContextRecord->Ecx, (unsigned long)e->ContextRecord->Edx);
    if (c == 0xE06D7363u && e->ExceptionRecord->NumberParameters >= 3) {
        /* throw de C++ (MSVC): [1] objeto, [2] ThrowInfo -> +0xC CatchableTypeArray -> [1] tipo -> +4 TypeDescriptor -> +8 nombre */
        uint32_t obj = (uint32_t)e->ExceptionRecord->ExceptionInformation[1];
        uint32_t ti = (uint32_t)e->ExceptionRecord->ExceptionInformation[2];
        uint32_t cta = ti ? LD32(ti + 0xC) : 0, ct = cta ? LD32(cta + 4) : 0, td = ct ? LD32(ct + 4) : 0;
        h2_log("  throw de C++: objeto %08x, tipo %s\n", (unsigned)obj, td ? (const char *)P(td + 8) : "?");
        if (obj) h2_log("  primeras palabras del objeto: %08x %08x %08x %08x\n", (unsigned)LD32(obj), (unsigned)LD32(obj + 4),
                        (unsigned)LD32(obj + 8), (unsigned)LD32(obj + 12));
        dump_trace();
        dump_imports();
    }
    if (c == EXCEPTION_ACCESS_VIOLATION) {
        dump_trace();
        dump_imports();
        /* pila C (S2): valores que caen en el codigo de rivals_h2.exe = direcciones de vuelta de
           funciones traducidas (se resuelven con nm: rva = valor - base del exe) */
        HMODULE me = GetModuleHandleA(NULL);
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((uint8_t *)me + ((IMAGE_DOS_HEADER *)me)->e_lfanew);
        uint32_t lo = (uint32_t)(uintptr_t)me, hi = lo + nt->OptionalHeader.SizeOfImage;
        uint32_t *sp = (uint32_t *)(uintptr_t)e->ContextRecord->Esp;
        h2_log("pila C (rva):");
        int n = 0;
        MEMORY_BASIC_INFORMATION mb;
        uint32_t *end = sp;  /* fin de la zona reservada: no leer mas alla (antes se caia aqui mismo) */
        if (VirtualQuery(sp, &mb, sizeof mb) && mb.State == MEM_COMMIT) end = (uint32_t *)((uint8_t *)mb.BaseAddress + mb.RegionSize);
        for (int i = 0; i < 4096 && n < 40 && sp + i < end; i++) {
            uint32_t v = sp[i];
            if (v >= lo + 0x1000 && v < hi) { h2_log(" %x", v - lo); n++; }
        }
        h2_log("\n");
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void TRAP(uint32_t a) {
    const char *n = imp_name(a);
    h2_log("TRAP en %08x %s (hilo %lu)\n", (unsigned)a, n ? n : "", GetCurrentThreadId());
    dump_trace();
    fprintf(stderr, "TRAP %08x %s\n", (unsigned)a, n ? n : "");
    ExitProcess(1);
}
void UNIMPL(uint32_t a) {
    h2_log("UNIMPL en %08x (instruccion sin traducir)\n", (unsigned)a);
    dump_trace();
    fprintf(stderr, "UNIMPL %08x\n", (unsigned)a);
    ExitProcess(1);
}
extern X86_TLS uint32_t g_dispatch_miss;
uint64_t dispatch_miss(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t a = g_dispatch_miss;
    if (a < (uint32_t)(uintptr_t)img.base || a >= (uint32_t)(uintptr_t)img.base + img.size) {
        /* fuera de la imagen: codigo nativo (lo que devuelve GetProcAddress, callbacks de DLL) */
        static volatile LONG n_native;
        if (InterlockedIncrement(&n_native) <= 200) h2_log("  llamada nativa a %08x\n", (unsigned)a);
        h2t *t = h2_self();
        uint64_t r = h2_call_real(t, esp, ecx, edx, (void *)(uintptr_t)a);
        g_esp = t->esp_out;
        if (t->has_fp) FPUSH(t->fpret);  /* devolvio un double en el st(0) real */
        return r;
    }
    h2_log("dispatch: direccion desconocida %08x (sin reubicar: %08x)\n", (unsigned)g_dispatch_miss, (unsigned)(g_dispatch_miss - g_delta));
    TRAP(g_dispatch_miss);
    return 0;
}

/* Ganchos del gestor de memoria que pide rt_native.c: en el PC llaman a las funciones originales
   traducidas del juego (que acaban en su heap real), con los argumentos en la pila emulada por
   debajo de sp. */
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
uint32_t yy_alloc(uint32_t sp, uint32_t n) {  /* MemoryManager::Alloc(size, file, line, clear), como YYStrDup */
    uint32_t a[4] = {n, D(0x5a3123cu), 0x2eb0u, 0};
    return call_cdecl(f_559c640, sp, 4, a);
}

/* Saltos de entrada: `call _h2_enter` en cada funcion traducida de la copia de .text (si hay 5
   bytes hasta la siguiente; si no, int3: una retrollamada ahi pararia el programa). */
extern const uint32_t h2_entries[];
extern const uint32_t h2_nentries;
static void write_stubs(void) {
    DWORD old;
    uint8_t *lo = img.base + (img.text_lo - img.base0);
    VirtualProtect(lo, img.text_hi - img.text_lo, PAGE_EXECUTE_READWRITE, &old);
    uint32_t n5 = 0, n1 = 0;
    for (uint32_t i = 0; i < h2_nentries; i++) {
        uint32_t a = h2_entries[i], nx = i + 1 < h2_nentries ? h2_entries[i + 1] : img.text_hi;
        uint8_t *p = img.base + (a - img.base0);
        if (nx - a >= 5) {
            int32_t rel = (int32_t)((uintptr_t)h2_enter - (uintptr_t)(p + 5));
            p[0] = 0xE8; memcpy(p + 1, &rel, 4); n5++;
        } else { p[0] = 0xCC; n1++; }
    }
    FlushInstructionCache(GetCurrentProcess(), lo, img.text_hi - img.text_lo);
    h2_log("saltos de entrada: %u (y %u int3 en funciones de menos de 5 bytes)\n", n5, n1);
    /* H2_TEXT_NOREAD=1: .text solo ejecutable. Si el codigo traducido nunca lee esos bytes como
       datos, en la Vita no hace falta cargarlos (84 MiB) y ese hueco puede ser heap del juego.
       Cada lectura salta como excepcion (VEH: direccion, rastro) y se deja pasar. */
    if (getenv("H2_TEXT_NOREAD")) {
        VirtualProtect(lo, img.text_hi - img.text_lo, PAGE_EXECUTE, &old);
        h2_log(".text solo ejecutable (H2_TEXT_NOREAD)\n");
    }
}

static uint8_t *alloc_img(uint32_t n) {
    /* H2_HIGHMEM=1: imagen por encima de 0x80000000, como en la Vita (punteros "negativos") */
    DWORD f = MEM_RESERVE | MEM_COMMIT | (getenv("H2_HIGHMEM") ? MEM_TOP_DOWN : 0);
    return VirtualAlloc(NULL, n, f, PAGE_READWRITE);
}

/* H2_HIGHMEM=1: el heap del proceso (HeapAlloc y con el la CRT y GameMaker) sale de una zona alta
   con el asignador de la Vita (tools/vita_run/pool.c), cabecera de 16 bytes con el tamano pedido. */
void vr_log(const char *fmt, ...) { va_list a; va_start(a, fmt); char b[512]; vsnprintf(b, sizeof b, fmt, a); va_end(a); h2_log("%s", b); }
void vr_pool_init(uint8_t *a, uint8_t *b);
void *vr_pool_alloc(uint32_t n);
void vr_pool_free(void *p);
int vr_pool_owns(const void *p);
static int high_on = -1;
static CRITICAL_SECTION high_cs;
static int high(void) {
    if (high_on < 0) {
        high_on = getenv("H2_HIGHMEM") != NULL;
        if (high_on) {
            InitializeCriticalSection(&high_cs);
            uint32_t sz = 1200u << 20;
            uint8_t *p = VirtualAlloc(NULL, sz, MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
            if (!p) { h2_log("H2_HIGHMEM: sin zona alta\n"); high_on = 0; }
            else { vr_pool_init(p, p + sz); h2_log("H2_HIGHMEM: heap en %p\n", p); }
        }
    }
    return high_on;
}
static uint32_t high_alloc(uint32_t n, int zero) {
    EnterCriticalSection(&high_cs);
    uint8_t *p = vr_pool_alloc(n + 16);
    LeaveCriticalSection(&high_cs);
    if (!p) return 0;
    if (zero) memset(p, 0, n + 16);
    memcpy(p + 8, &n, 4);
    return (uint32_t)(uintptr_t)(p + 16);
}
uint64_t imp_KERNEL32_HeapAlloc(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    uint32_t r;
    if (high()) r = high_alloc(LD32(esp + 12), (LD32(esp + 8) & 8u) != 0);
    else r = (uint32_t)(uintptr_t)HeapAlloc((HANDLE)(uintptr_t)LD32(esp + 4), LD32(esp + 8), LD32(esp + 12));
    g_esp = esp + 4 + 12;
    return r;
}
uint64_t imp_KERNEL32_HeapFree(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    void *a = P(LD32(esp + 12)); BOOL r = TRUE;
    if (high() && a && vr_pool_owns(a)) { EnterCriticalSection(&high_cs); vr_pool_free((uint8_t *)a - 16); LeaveCriticalSection(&high_cs); }
    else if (a) r = HeapFree((HANDLE)(uintptr_t)LD32(esp + 4), LD32(esp + 8), a);
    g_esp = esp + 4 + 12;
    return (uint32_t)r;
}
uint64_t imp_KERNEL32_HeapSize(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    void *a = P(LD32(esp + 12)); uint32_t r;
    if (high() && a && vr_pool_owns(a)) memcpy(&r, (uint8_t *)a - 8, 4);
    else r = (uint32_t)HeapSize((HANDLE)(uintptr_t)LD32(esp + 4), LD32(esp + 8), a);
    g_esp = esp + 4 + 12;
    return r;
}
uint64_t imp_KERNEL32_HeapReAlloc(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    uint32_t flags = LD32(esp + 8), n = LD32(esp + 16); void *a = P(LD32(esp + 12)); uint32_t r;
    if (high() && a && vr_pool_owns(a)) {
        uint32_t old; memcpy(&old, (uint8_t *)a - 8, 4);
        r = high_alloc(n, 0);
        if (r) { memcpy(P(r), a, old < n ? old : n); if ((flags & 8u) && n > old) memset((uint8_t *)P(r) + old, 0, n - old);
                 EnterCriticalSection(&high_cs); vr_pool_free((uint8_t *)a - 16); LeaveCriticalSection(&high_cs); }
    } else if (high() && !a) r = high_alloc(n, (flags & 8u) != 0);
    else r = (uint32_t)(uintptr_t)HeapReAlloc((HANDLE)(uintptr_t)LD32(esp + 4), flags, a, n);
    g_esp = esp + 4 + 16;
    return r;
}

static DWORD WINAPI game_thread(LPVOID arg) {
    (void)arg;
    void (*entry)(void) = (void (*)(void))(uintptr_t)(img.entry + g_delta);
    h2_log("saltando al punto de entrada %08x (reubicado %08x)\n", (unsigned)img.entry, (unsigned)(img.entry + g_delta));
    entry();  /* el salto de entrada lo lleva al codigo traducido; la CRT acaba en ExitProcess */
    h2_log("el punto de entrada ha vuelto\n");
    return 0;
}

int main(int argc, char **argv) {
    InitializeCriticalSection(&log_cs);
    logf = fopen("h2_log.txt", "w");
    if (argc < 2) { fprintf(stderr, "uso: %s <ruta de RivalsofAether.exe>\n", argv[0]); return 2; }
    GetFullPathNameA(argv[1], MAX_PATH, game_exe, NULL);
    MultiByteToWideChar(CP_ACP, 0, game_exe, -1, game_exe_w, MAX_PATH);
    FILE *f = fopen(game_exe, "rb");
    if (!f) { fprintf(stderr, "no se puede abrir %s\n", game_exe); return 2; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *file = malloc(sz);
    if (fread(file, 1, sz, f) != (size_t)sz) return 2;
    fclose(f);
    int e = img_load(file, (uint32_t)sz, alloc_img, &img);
    free(file);
    if (e) { fprintf(stderr, "img_load: error %d\n", e); return 2; }
    h2_log("imagen en %p (g_delta %08x), %u reubicaciones, .text %08x-%08x\n", img.base, (unsigned)g_delta, img.nrelocs, img.text_lo, img.text_hi);
    imp_init();
    write_stubs();
    { extern int g_no_devmode; if (getenv("H2_DEVMODE")) g_no_devmode = 0; }  /* para comparar */
    GetCurrentDirectoryA(MAX_PATH, h2_start_dir);
    { extern int h2_leak_on; h2_leak_on = getenv("H2_LEAK") != NULL; }
    { extern int rt_bench; const char *b = getenv("H2_BANCO"); rt_bench = b ? atoi(b) : 0; }
    if (!getenv("H2_NOTEXT")) { extern void rt_text_init(void); rt_text_init(); }
    { const wchar_t *h = h2_home(); SetEnvironmentVariableW(L"LOCALAPPDATA", h); SetEnvironmentVariableW(L"APPDATA", h); }  /* por si la CRT lo lee por su cuenta */
    h2_red_init();
    { extern void h2_present_init(void); h2_present_init(); }  /* fotogramas a work/h2/frames */
    tls_idx = TlsAlloc();
    AddVectoredExceptionHandler(1, veh);
    /* la carpeta del juego como carpeta actual (data.win, audiogroups, opciones) */
    char dir[MAX_PATH]; strcpy(dir, game_exe);
    char *sl = strrchr(dir, '\\'); if (sl) { *sl = 0; SetCurrentDirectoryA(dir); }
    HANDLE th = CreateThread(NULL, 64u << 20, game_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    WaitForSingleObject(th, INFINITE);
    return 0;
}
/* esp que el traductor daba por conocido y no coincide (abi.py): nunca deberia salir */
void h2_badesp(uint32_t at, uint32_t esp, uint32_t real) {
    static uint32_t n; if (n++ < 60) h2_log("PILA: tras llamar a %x se esperaba %08x y es %08x\n", (unsigned)at, (unsigned)esp, (unsigned)real);
}
uint32_t h2_null(uint32_t v, uint32_t at) {  /* X86_NULL: tampoco deberia salir */
    static uint32_t n; if (v && n++ < 20) h2_log("VARIABLES: tabla directa %08x en %x\n", (unsigned)v, (unsigned)at);
    return v;
}
