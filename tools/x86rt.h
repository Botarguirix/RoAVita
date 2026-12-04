/* Runtime minimo del codigo x86 traducido (Vita: punteros de 32 bits, little endian). */
#pragma once
#include <stdint.h>
#include <string.h>

typedef union { double d[2]; float f[4]; uint32_t u[4]; uint64_t q[2]; } X128;
typedef uint64_t (*xfn)(uint32_t, uint32_t, uint32_t);

/* X86_TLS: vacio por defecto; el arnes de PC (tools/h2) compila con -DX86_TLS=__thread porque el
   runtime de GameMaker ejecuta codigo del juego en varios hilos (cada uno con su pila y su SEH). */
#ifndef X86_TLS
#define X86_TLS
#endif
extern X86_TLS uint32_t g_esp;     /* esp tras volver de una funcion traducida */
extern X86_TLS double g_st0;       /* st(0): valor double devuelto por una llamada */
extern uint32_t g_delta;           /* imagen cargada en (direccion original + g_delta); ver imgload.c */
extern X86_TLS uint32_t g_fs[16];  /* bloque fs: [0] cadena SEH, [6] el propio bloque, [12] PEB */
extern X86_TLS uint32_t g_fpucw;   /* palabra de control x87 (redondeo de fistp); MSVC la deja en 0x27F */
extern X86_TLS uint32_t g_r[10];  /* registros y flags que se pasan a una continuacion (X86C_CONT de x86c.py) */
#define X86_PUT_REGS() (g_r[0] = eax, g_r[1] = ebx, g_r[2] = esi, g_r[3] = edi, g_r[4] = ebp, \
    g_r[5] = zf, g_r[6] = cf, g_r[7] = sf, g_r[8] = of, g_r[9] = pf)
#define X86_GET_REGS() (eax = g_r[0], ebx = g_r[1], esi = g_r[2], edi = g_r[3], ebp = g_r[4], \
    zf = g_r[5], cf = g_r[6], sf = g_r[7], of = g_r[8], pf = g_r[9])
extern X86_TLS uint32_t g_ebp;
/* Rastro de depuracion (arnes de PC, -DX86_TRACE_ON): ultimas 64 funciones traducidas en las que
   se entro, por hilo. En la Vita no se compila. */
#ifdef X86_TRACE_ON
extern X86_TLS uint32_t g_trace[64], g_trace_n;
#define X86_TRACE(a) (g_trace[g_trace_n++ & 63u] = (a))
#else
#define X86_TRACE(a) ((void)0)
#endif    /* ebp que deja una auxiliar de prologo (FRAME_HELPERS de x86c.py) */
extern uint32_t g_mxcsr;           /* MXCSR (stmxcsr/ldmxcsr): se guarda pero no cambia el redondeo */
extern volatile int g_x86_lock;    /* cerrojo global de las instrucciones lock/xchg con memoria */
#define X86_ATOMIC_BEGIN() while (__atomic_exchange_n(&g_x86_lock, 1, __ATOMIC_ACQUIRE)) {}
#define X86_ATOMIC_END() __atomic_store_n(&g_x86_lock, 0, __ATOMIC_RELEASE)
xfn dispatch(uint32_t guest_code_addr);
void TRAP(uint32_t at);
void UNIMPL(uint32_t at);

#define D(a) ((uint32_t)(a) + g_delta)
#define FS(o) ((uint32_t)(uintptr_t)&g_fs[0] + (o))
#define P(a) ((void *)(uintptr_t)(uint32_t)(a))

static inline uint32_t LD8(uint32_t a) { return *(volatile uint8_t *)P(a); }
static inline uint32_t LD16(uint32_t a) { uint16_t v; memcpy(&v, P(a), 2); return v; }
static inline uint32_t LD32(uint32_t a) { uint32_t v; memcpy(&v, P(a), 4); return v; }
static inline uint64_t LD64(uint32_t a) { uint64_t v; memcpy(&v, P(a), 8); return v; }
static inline double LDD(uint32_t a) { double v; memcpy(&v, P(a), 8); return v; }
static inline float LDF(uint32_t a) { float v; memcpy(&v, P(a), 4); return v; }
static inline X128 LDX(uint32_t a) { X128 v; memcpy(&v, P(a), 16); return v; }
static inline void ST8(uint32_t a, uint32_t v) { *(volatile uint8_t *)P(a) = (uint8_t)v; }
static inline void ST16(uint32_t a, uint32_t v) { uint16_t x = (uint16_t)v; memcpy(P(a), &x, 2); }
static inline void ST32(uint32_t a, uint32_t v) { memcpy(P(a), &v, 4); }
static inline void ST64(uint32_t a, uint64_t v) { memcpy(P(a), &v, 8); }
static inline void STD(uint32_t a, double v) { memcpy(P(a), &v, 8); }
static inline void STF(uint32_t a, float v) { memcpy(P(a), &v, 4); }
static inline void STX(uint32_t a, X128 v) { memcpy(P(a), &v, 16); }
static inline uint32_t PF(uint32_t r) { return !__builtin_parity(r & 0xffu); }
/* cvttsd2si / cvtsd2si: fuera de rango o NaN devuelve 0x80000000 como en x86 */
static inline uint32_t CVTT(double v) { return (v > -2147483649.0 && v < 2147483648.0) ? (uint32_t)(int32_t)v : 0x80000000u; }
/* fistp: redondeo segun g_fpucw (RC, bits 10-11) o truncar (fisttp); fuera de rango o NaN:
   el entero minimo ("indefinido" de x87) */
#define FROUND 0
#define FTRUNC 1
static inline int64_t FIST(double v, int bits, int mode) {
    int rc = mode == FTRUNC ? 3 : (g_fpucw >> 10) & 3;
    double r = rc == 0 ? __builtin_nearbyint(v) : rc == 1 ? __builtin_floor(v) : rc == 2 ? __builtin_ceil(v) : __builtin_trunc(v);
    double lim = bits == 64 ? 9223372036854775808.0 : bits == 32 ? 2147483648.0 : 32768.0;
    if (!(r >= -lim && r < lim)) return bits == 64 ? INT64_MIN : bits == 32 ? INT32_MIN : INT16_MIN;
    return (int64_t)r;
}
/* cpuid: una CPU fija y conservadora, igual en el PC y en la Vita: Intel con SSE2 y nada mas
   (sin SSE3/AVX/OSXSAVE), para que la CRT elija sus rutinas SSE2, que el traductor sabe hacer. */
static inline void CPUID(uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    uint32_t leaf = *a;
    if (leaf == 0) { *a = 1; *b = 0x756e6547u; *d = 0x49656e69u; *c = 0x6c65746eu; }  /* "GenuineIntel" */
    else if (leaf == 1) { *a = 0x000006F6u; *b = 0; *c = 0; *d = 0x07808111u; }  /* FPU TSC CX8 CMOV MMX FXSR SSE SSE2 */
    else { *a = *b = *c = *d = 0; }
}
static inline uint32_t CVTR(double v) { return (v > -2147483649.0 && v < 2147483648.0) ? (uint32_t)(int32_t)__builtin_nearbyint(v) : 0x80000000u; }
