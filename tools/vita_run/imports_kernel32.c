/* Capa nativa de la Vita, primer bloque (roadmap 3.1): las funciones de KERNEL32 que la CRT de MSVC
   llama al arrancar, en el orden en que las pide el juego (sacado de H2, h2_log.txt).
   Convenio de todas (dispatch.c): stdcall; los argumentos estan en la pila emulada a partir de
   esp + 4; la funcion deja g_esp = esp + 4 + 4 * nargs y devuelve eax (edx en los 32 bits altos).
   Sustituyen a los stubs debiles de dispatch.c, que paran con TRAP.
   Simplificaciones de esta primera version (anotadas para cuando hagan falta):
   - un solo hilo: las secciones criticas no bloquean nada;
   - el heap del proceso es el malloc de newlib con una cabecera de 8 bytes (tamano pedido);
     el hueco de .text de la imagen (vr_pool_lo/hi, 84 MiB) sera el heap cuando haga falta;
   - paginas de codigos: solo 1252 / latin-1 (todo lo de 0x80 a 0xFF se trata como latin-1). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "x86rt.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>

void vr_log(const char *fmt, ...);

#define ARG(i) LD32(esp + 4u + 4u * (i))
#define RET(n, v) do { g_esp = esp + 4u + 4u * (n); return (uint32_t)(v); } while (0)
#define FIRST(name) do { static int once; if (!once) { once = 1; vr_log("  importacion %s\n", name); } } while (0)
#define W32(p) ((uint32_t)(uintptr_t)(p))

uint32_t vr_last_error;  /* compartido con los demas imports_*.c (vr.h) */
#define last_error vr_last_error

uint64_t imp_KERNEL32_GetSystemTimeAsFileTime(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetSystemTimeAsFileTime");
    /* FILETIME: centenas de ns desde 1601 */
    uint64_t t = (uint64_t)time(NULL) * 10000000ull + 116444736000000000ull
               + (sceKernelGetProcessTimeWide() % 1000000ull) * 10ull;
    { extern int red_on; extern uint64_t red_filetime(void); if (red_on) t = red_filetime(); }  /* fecha comun a las consolas */
    ST32(ARG(0), (uint32_t)t); ST32(ARG(0) + 4, (uint32_t)(t >> 32));
    RET(1, 0);
}
uint64_t imp_KERNEL32_GetCurrentThreadId(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCurrentThreadId");
    RET(0, sceKernelGetThreadId());
}
uint64_t imp_KERNEL32_GetCurrentProcessId(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCurrentProcessId");
    RET(0, 0x1000);
}
uint64_t imp_KERNEL32_QueryPerformanceCounter(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("QueryPerformanceCounter");
    uint64_t t = sceKernelGetProcessTimeWide();  /* microsegundos */
    ST32(ARG(0), (uint32_t)t); ST32(ARG(0) + 4, (uint32_t)(t >> 32));
    RET(1, 1);
}
uint64_t imp_KERNEL32_QueryPerformanceFrequency(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("QueryPerformanceFrequency");
    ST32(ARG(0), 1000000u); ST32(ARG(0) + 4, 0);
    RET(1, 1);
}
uint64_t imp_KERNEL32_IsProcessorFeaturePresent(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("IsProcessorFeaturePresent");
    uint32_t f = ARG(0);  /* lo mismo que anuncia nuestro cpuid: SSE y SSE2 */
    RET(1, f == 6 || f == 10);
}
uint64_t imp_KERNEL32_LoadLibraryExW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("LoadLibraryExW");
    /* la CRT busca api-ms-win-core-*.dll (FlsAlloc...); sin ella usa TLS: se dice que no existe */
    last_error = 126;  /* ERROR_MOD_NOT_FOUND */
    RET(3, 0);
}
uint64_t imp_KERNEL32_GetLastError(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetLastError");
    RET(0, last_error);
}
uint64_t imp_KERNEL32_SetLastError(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetLastError");
    last_error = ARG(0);
    RET(1, 0);
}

/* Heap del proceso. Cabecera de 16 bytes: [-16] tipo (0 newlib, 1 bloque del sistema), [-12] uid del
   bloque, [-8] tamano pedido (HeapSize lo devuelve exacto). Las reservas grandes (>= 8 MiB, p. ej.
   data.win entero: 99 MB) no caben en el heap de newlib: van a sceKernelAllocMemBlock, que tiene
   ~128 MB libres aparte. */
#include <psp2/kernel/sysmem.h>
#define HEAP_HANDLE 0x00050000u
void *vr_pool_alloc(uint32_t n);
void vr_pool_free(void *p);
#define BIG (8u << 20)
static uint32_t heap_live;  /* bytes vivos pedidos al heap (registro de reservas grandes) */
/* anade al heap un bloque del sistema de 16 MiB (o lo que haga falta), o el mayor que quepa */
/* La GPU pide RAM normal al sistema por cada destino de dibujo (sceGxmCreateRenderTarget): el heap le deja
   siempre GPU_RESERVE. Reserva un bloque y lo devuelve si no queda eso libre (solo en la RAM normal). */
#define GPU_RESERVE (14u << 20)  /* unas 15-20 superficies con 4 escenas cada una */
static SceUID sys_block(const char *name, int type, uint32_t sz) {
    SceUID uid = sceKernelAllocMemBlock(name, type, sz, NULL);
    if (uid >= 0 && (type == SCE_KERNEL_MEMBLOCK_TYPE_USER_RW || type == SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_GAME_RW)) {
        SceKernelFreeMemorySizeInfo fm; memset(&fm, 0, sizeof fm); fm.size = sizeof fm;
        if (sceKernelGetFreeMemorySize(&fm) == 0 && (int)fm.size_user < (int)GPU_RESERVE) { sceKernelFreeMemBlock(uid); return -1; }
    }
    return uid;
}
static int pool_grow(uint32_t need) {
    extern int vr_pool_add(uint8_t *a, uint8_t *b);
    /* sin memoria, cada intento son ~60 llamadas fallidas al sistema (15 ms): tras un fallo no se insiste en
       20000 peticiones si se pide lo mismo o mas (mientras, newlib) */
    static uint32_t fail_need = 0xFFFFFFFFu, wait;
    if (need >= fail_need && wait) { wait--; return 0; }
    /* por orden: RAM normal, memoria de juego (la que amplia DMR), fisica contigua y, por ultimo, la
       VRAM vista con cache por la CPU (CDRAM L1WBWA: 112 MB libres mientras no haya texturas) */
    static const struct { int type; const char *name; } T[] = {
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, "RAM"}, {SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_GAME_RW, "juego"},
        {SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, "phycont"}, {SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_L1WBWA_RW, "CDRAM"}};
    for (unsigned t = 0; t < sizeof T / sizeof T[0]; t++) {
        uint32_t sz = need + (1u << 20) > (16u << 20) ? ((need + (1u << 20)) + 0xFFFFFu) & ~0xFFFFFu : (16u << 20);
        for (; sz >= (2u << 20) && sz >= need + 64; sz -= (1u << 20)) {
            SceUID uid = sys_block("rivals_heap", T[t].type, sz);
            void *b = NULL;
            if (uid >= 0 && sceKernelGetMemBlockBase(uid, &b) >= 0 && vr_pool_add(b, (uint8_t *)b + sz)) {
                vr_log("  heap del juego: +%u KiB de %s\n", (unsigned)(sz >> 10), T[t].name);
                return 1;
            }
            if (uid >= 0) sceKernelFreeMemBlock(uid);
        }
    }
    /* por ultimo, la parte libre del heap de newlib: 16 MiB de los ~27 (el resto, para vitaGL y archivos) */
    static int nl;
    if (nl < 2 && need + 64 < (8u << 20)) {
        uint8_t *b = malloc(8u << 20); nl++;
        if (b && vr_pool_add(b, b + (8u << 20))) { vr_log("  heap del juego: +8192 KiB de newlib\n"); return 1; }
        free(b);
    }
    static int lg; if (lg++ < 20) vr_log("  heap del juego: lleno (pedia %u bytes)\n", (unsigned)need);
    fail_need = need; wait = 20000;
    return 0;
}
static uint32_t heap_alloc(uint32_t n, int zero) {
    uint8_t *p;
    if (n >= BIG) {
        /* RAM normal, memoria de juego, phycont y CDRAM con cache, por ese orden (como pool_grow) */
        static const int T[] = {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_GAME_RW,
                                SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_L1WBWA_RW};
        SceUID uid = -1; void *b = NULL;
        for (unsigned t = 0; t < 4 && uid < 0; t++) {
            uid = sys_block("rivals_big", T[t], (n + 16 + 0xFFFFFu) & ~0xFFFFFu);
            if (uid >= 0 && t) vr_log("  HeapAlloc grande en memoria de tipo %u\n", t);
        }
        if (uid < 0 || sceKernelGetMemBlockBase(uid, &b) < 0) {
            vr_log("HeapAlloc: sin bloque del sistema para %u bytes (%08x)\n", (unsigned)n, (unsigned)uid); return 0;
        }
        p = b; if (zero) memset(p, 0, n + 16);
        uint32_t t = 1, u = (uint32_t)uid; memcpy(p, &t, 4); memcpy(p + 4, &u, 4);
        vr_log("  HeapAlloc grande: %u KiB en un bloque del sistema\n", (unsigned)(n >> 10));
    } else if ((p = vr_pool_alloc(n + 16)) != NULL || (pool_grow(n + 16) && (p = vr_pool_alloc(n + 16)) != NULL)) {
        /* hueco de .text (pool.c) y, si se agota, bloques del sistema anadidos como zonas nuevas */
        if (zero) memset(p, 0, n + 16);
        uint32_t t = 2; memcpy(p, &t, 4);
    } else {
        p = zero ? calloc(1, n + 16) : malloc(n + 16);
        if (!p) { vr_log("HeapAlloc: sin memoria para %u bytes\n", (unsigned)n); return 0; }
        uint32_t t = 0; memcpy(p, &t, 4);
    }
    memcpy(p + 8, &n, 4);
    heap_live += n;
    { static int dumped; extern void vr_dump_calls(void);
      if (!dumped && heap_live > (150u << 20)) { dumped = 1; vr_log("heap vivo > 150 MB:\n"); vr_dump_calls(); } }
    if (n >= (1u << 20)) vr_log("  heap: +%u KiB en %p (vivo %u KiB)\n", (unsigned)(n >> 10), (void *)(p + 16), (unsigned)(heap_live >> 10));
    return W32(p + 16);
}
static uint32_t heap_size(uint32_t a) { uint32_t n; memcpy(&n, (uint8_t *)P(a) - 8, 4); return n; }
static void heap_free(uint32_t a) {
    uint8_t *p = (uint8_t *)P(a) - 16; uint32_t t, u; memcpy(&t, p, 4); memcpy(&u, p + 4, 4);
    { uint32_t n; memcpy(&n, p + 8, 4); heap_live -= n;
      if (n >= (1u << 20)) vr_log("  heap: -%u KiB en %p (vivo %u KiB)\n", (unsigned)(n >> 10), (void *)(p + 16), (unsigned)(heap_live >> 10)); }
    if (t == 1) sceKernelFreeMemBlock((SceUID)u); else if (t == 2) vr_pool_free(p); else free(p);
}
uint32_t vr_heap_alloc(uint32_t n, int zero) { return heap_alloc(n, zero); }
void vr_heap_free(uint32_t a) { heap_free(a); }
uint64_t imp_KERNEL32_GetProcessHeap(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetProcessHeap");
    RET(0, HEAP_HANDLE);
}
uint64_t imp_KERNEL32_HeapAlloc(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("HeapAlloc");
    RET(3, heap_alloc(ARG(2), (ARG(1) & 8u) != 0));  /* HEAP_ZERO_MEMORY */
}
uint64_t imp_KERNEL32_HeapFree(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("HeapFree");
    if (ARG(2)) heap_free(ARG(2));
    RET(3, 1);
}
uint64_t imp_KERNEL32_HeapSize(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("HeapSize");
    RET(3, ARG(2) ? heap_size(ARG(2)) : 0xFFFFFFFFu);
}
uint64_t imp_KERNEL32_HeapReAlloc(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("HeapReAlloc");
    uint32_t flags = ARG(1), a = ARG(2), n = ARG(3);
    if (!a) RET(4, heap_alloc(n, (flags & 8u) != 0));
    uint32_t old = heap_size(a);
    uint32_t b = heap_alloc(n, 0);
    if (!b) { last_error = 8; RET(4, 0); }
    memcpy(P(b), P(a), old < n ? old : n);
    if ((flags & 8u) && n > old) memset((uint8_t *)P(b) + old, 0, n - old);
    heap_free(a);
    RET(4, b);
}

/* Secciones criticas: un solo hilo por ahora. */
uint64_t imp_KERNEL32_EnterCriticalSection(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("EnterCriticalSection"); RET(1, 0);
}
uint64_t imp_KERNEL32_LeaveCriticalSection(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("LeaveCriticalSection"); RET(1, 0);
}
uint64_t imp_KERNEL32_InitializeCriticalSectionAndSpinCount(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("InitializeCriticalSectionAndSpinCount");
    memset(P(ARG(0)), 0, 24);  /* CRITICAL_SECTION de 32 bits */
    RET(2, 1);
}
uint64_t imp_KERNEL32_DeleteCriticalSection(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("DeleteCriticalSection"); RET(1, 0);
}
uint64_t imp_KERNEL32_SetUnhandledExceptionFilter(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("SetUnhandledExceptionFilter"); RET(1, 0);
}
uint64_t imp_KERNEL32_InitializeSListHead(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("InitializeSListHead");
    ST32(ARG(0), 0); ST32(ARG(0) + 4, 0);
    RET(1, 0);
}

/* Arranque del proceso: STARTUPINFO, consola, linea de ordenes y entorno. */
uint64_t imp_KERNEL32_GetStartupInfoW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetStartupInfoW");
    memset(P(ARG(0)), 0, 68); ST32(ARG(0), 68);
    RET(1, 0);
}
uint64_t imp_KERNEL32_GetStdHandle(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetStdHandle");
    int32_t n = (int32_t)ARG(0);  /* -10 entrada, -11 salida, -12 errores */
    RET(1, n >= -12 && n <= -10 ? (uint32_t)(0x100 + (-10 - n) * 4) : 0xFFFFFFFFu);
}
uint64_t imp_KERNEL32_GetFileType(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetFileType");
    uint32_t h = ARG(0);
    RET(1, h >= 0x100 && h <= 0x108 ? 2u : 1u);  /* FILE_TYPE_CHAR para la consola; DISK el resto */
}
static char cmd_a[] = "\"RivalsofAether.exe\"";
static uint16_t cmd_w[sizeof cmd_a];
static uint16_t env_w[2];
uint64_t imp_KERNEL32_GetCommandLineA(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCommandLineA");
    RET(0, W32(cmd_a));
}
uint64_t imp_KERNEL32_GetCommandLineW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCommandLineW");
    for (unsigned i = 0; i < sizeof cmd_a; i++) cmd_w[i] = (uint8_t)cmd_a[i];
    RET(0, W32(cmd_w));
}
uint64_t imp_KERNEL32_GetEnvironmentStringsW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetEnvironmentStringsW");
    RET(0, W32(env_w));  /* bloque vacio: dos ceros */
}
uint64_t imp_KERNEL32_FreeEnvironmentStringsW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("FreeEnvironmentStringsW"); RET(1, 1);
}

/* Paginas de codigos y texto: 1252 tratado como latin-1. */
uint64_t imp_KERNEL32_GetACP(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetACP"); RET(0, 1252);
}
uint64_t imp_KERNEL32_IsValidCodePage(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("IsValidCodePage");
    uint32_t cp = ARG(0);
    RET(1, cp == 1252 || cp == 65001 || cp == 437 || cp == 0);
}
uint64_t imp_KERNEL32_GetCPInfo(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetCPInfo");
    uint8_t *ci = P(ARG(1));  /* CPINFO: MaxCharSize, DefaultChar[2], LeadByte[12] */
    memset(ci, 0, 20);
    ST32(ARG(1), ARG(0) == 65001 ? 4u : 1u);
    ci[4] = '?';
    RET(2, 1);
}
/* MultiByteToWideChar(cp, flags, src, cb, dst, cch) */
uint64_t imp_KERNEL32_MultiByteToWideChar(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("MultiByteToWideChar");
    uint32_t cp = ARG(0), src = ARG(2), dst = ARG(4);
    int32_t cb = (int32_t)ARG(3), cch = (int32_t)ARG(5);
    const uint8_t *s = P(src);
    if (cb < 0) cb = (int32_t)strlen((const char *)s) + 1;
    int32_t n = 0;
    for (int32_t i = 0; i < cb; n++) {
        uint32_t c = s[i++];
        if (cp == 65001 && c >= 0xC0) {  /* UTF-8 */
            int k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= 0x3F >> k;
            while (k-- && i < cb) c = (c << 6) | (s[i++] & 0x3F);
            if (c > 0xFFFF) c = '?';
        }
        if (cch) {
            if (n >= cch) { last_error = 122; RET(6, 0); }  /* ERROR_INSUFFICIENT_BUFFER */
            ((uint16_t *)P(dst))[n] = (uint16_t)c;
        }
    }
    RET(6, n);
}
/* WideCharToMultiByte(cp, flags, src, cch, dst, cb, default, useddefault) */
uint64_t imp_KERNEL32_WideCharToMultiByte(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("WideCharToMultiByte");
    uint32_t cp = ARG(0), src = ARG(2), dst = ARG(4);
    int32_t cch = (int32_t)ARG(3), cb = (int32_t)ARG(5);
    const uint16_t *s = P(src);
    if (cch < 0) { cch = 0; while (s[cch]) cch++; cch++; }
    int32_t n = 0;
    uint8_t *d = cb ? (uint8_t *)P(dst) : NULL;
    for (int32_t i = 0; i < cch; i++) {
        uint32_t c = s[i];
        uint8_t tmp[3]; int k = 0;
        if (cp == 65001 && c >= 0x80) {
            if (c < 0x800) { tmp[k++] = (uint8_t)(0xC0 | (c >> 6)); tmp[k++] = (uint8_t)(0x80 | (c & 0x3F)); }
            else { tmp[k++] = (uint8_t)(0xE0 | (c >> 12)); tmp[k++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F)); tmp[k++] = (uint8_t)(0x80 | (c & 0x3F)); }
        } else tmp[k++] = c < 0x100 ? (uint8_t)c : '?';
        for (int j = 0; j < k; j++, n++) {
            if (d) { if (n >= cb) { last_error = 122; RET(8, 0); } d[n] = tmp[j]; }
        }
    }
    if (ARG(7)) ST32(ARG(7), 0);
    RET(8, n);
}
/* GetStringTypeW(tipo, src, cch, salida): CT_CTYPE1 para ASCII/latin-1 */
uint64_t imp_KERNEL32_GetStringTypeW(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx; FIRST("GetStringTypeW");
    const uint16_t *s = P(ARG(1));
    int32_t cch = (int32_t)ARG(2);
    uint16_t *o = P(ARG(3));
    if (cch < 0) { cch = 0; while (s[cch]) cch++; cch++; }
    for (int32_t i = 0; i < cch; i++) {
        uint32_t c = s[i]; uint16_t t = 0;
        if (c >= 'A' && c <= 'Z') t |= 0x101 | (c <= 'F' ? 0x80 : 0);
        else if (c >= 'a' && c <= 'z') t |= 0x102 | (c <= 'f' ? 0x80 : 0);
        else if (c >= '0' && c <= '9') t |= 0x84;
        else if (c == ' ') t |= 0x48;
        else if (c >= 9 && c <= 13) t |= 0x28;
        else if (c < 32 || c == 127) t |= 0x20;
        else if (c < 127) t |= 0x10;
        else if (c >= 0xC0 && c != 0xD7 && c != 0xF7) t |= 0x100 | (c < 0xDF ? 1 : 2);
        else if (c >= 0xA0) t |= 0x10;
        o[i] = t;
    }
    RET(4, 1);
}
