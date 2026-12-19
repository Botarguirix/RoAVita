/* Runtime nativo (roadmap 9.3): versiones en C de las funciones del runtime de YYC mas llamadas.
   Ver docs/RUNTIME_NATIVO.md. x86c.py sustituye `call 0x...` por rtn_XXXX(esp, ecx, edx), donde
   esp apunta a los argumentos ya empujados (sin direccion de vuelta). Devuelven eax | edx << 32
   igual que la funcion original (eax exacto; edx solo donde la original lo deja definido); el traductor suma RTN_POP_XXXX a esp (ret N de thiscall).
   Cuerpos en rt_native.c. Solo el camino comun es nativo: los casos raros (errores, string a numero, objetos con GC,
   arrays) llaman a la original rt_XXXX con el mismo convenio que una llamada traducida. */
#pragma once
#include "x86rt.h"

/* RValue: { val (8 B); flags (+8); kind (+0xC, 24 bits bajos) }
   RefDynamicArrayOfRValue: { refcount; pArray (filas {int32 length; RValue *data}); owner (+8); ?; rows (+0x10) }
   Indice de array 2D: i*32000 + j (ldiv, que trunca hacia cero) */
#define RV_KIND(rv) (LD32((rv) + 0xC) & 0xFFFFFFu)
enum { K_REAL = 0, K_STRING = 1, K_ARRAY = 2, K_PTR = 3, K_INT32 = 7, K_INT64 = 10, K_BOOL = 13, K_ITER = 14 };

extern uint64_t rt_401680(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_401870(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_5557a60(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_55575c0(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_5556250(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_408350(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_453880(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_5577260(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_408290(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_5555f00(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_4084b0(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_408d20(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_441fd0(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_408070(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_408610(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_441c20(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_441ea0(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_441d70(uint32_t, uint32_t, uint32_t);
extern uint64_t rt_554a750(uint32_t, uint32_t, uint32_t);

/* Ganchos del gestor de memoria del runtime (MemoryManagerMutex, YYFree, operator delete).
   sp: un esp emulado por debajo del cual se puede usar la pila del juego (el arnes de PC llama
   ahi a las funciones originales traducidas; un gestor nativo lo ignora). */
void yy_mm_lock(uint32_t sp);
void yy_mm_unlock(uint32_t sp);
void yy_free(uint32_t sp, uint32_t p);
void yy_delete(uint32_t sp, uint32_t p);
/* operator new (0x57AF765, malloc) y MemoryManager::Alloc(size, file, line, 0) (0x559C640): direcciones del juego */
uint32_t yy_new(uint32_t sp, uint32_t size);
uint32_t yy_alloc(uint32_t sp, uint32_t size);

#define RTN_POP_401680 0
#define RTN_POP_401870 4
#define RTN_POP_5557a60 0
#define RTN_POP_55575c0 0
#define RTN_POP_5556250 0
#define RTN_POP_408350 4
#define RTN_POP_453880 0
#define RTN_POP_5577260 0
#define RTN_POP_408290 4
#define RTN_POP_5555f00 0
#define RTN_POP_4084b0 4
#define RTN_POP_408d20 4
#define RTN_POP_441fd0 4
#include <math.h>
#define RTN_POP_408070 0
#define RTN_POP_408610 0
#define RTN_POP_441c20 0
#define RTN_POP_441ea0 0
#define RTN_POP_441d70 0
#define RTN_POP_554a750 0

uint64_t rtn_401680_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_401870_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_5557a60_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_55575c0_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_5556250_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_408350_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_453880_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_5577260_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_408290_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_5555f00_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_4084b0_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_408d20_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_441fd0_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_408070_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_408610_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_441c20_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_441ea0_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_441d70_slow(uint32_t esp, uint32_t ecx, uint32_t edx);
uint64_t rtn_554a750_slow(uint32_t esp, uint32_t ecx, uint32_t edx);

/* Por defecto todo es una llamada a rt_native.c: medido el 30-11, es lo que da menos ARM
   (-6 % frente a lo traducido; con REAL en linea +8 %, todo en linea +71 %).
   Con RTN_INLINE_REAL, el caso REAL de las conversiones va en linea (para medir en la Vita). */
#if !defined(RTN_INLINE_REAL)
#define rtn_5557a60 rtn_5557a60_slow
#define rtn_55575c0 rtn_55575c0_slow
#define rtn_5556250 rtn_5556250_slow
#else
static inline uint64_t rtn_5557a60(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    if (RV_KIND(rv) == K_REAL) { FPUSH(LDD(rv)); return (uint64_t)edx << 32; }
    return rtn_5557a60_slow(esp, ecx, edx);
}
static inline uint64_t rtn_55575c0(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    if (RV_KIND(rv) == K_REAL) return CVTT(LDD(rv)) | ((uint64_t)rv << 32);
    return rtn_55575c0_slow(esp, ecx, edx);
}
static inline uint64_t rtn_5556250(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t rv = LD32(esp);
    if (RV_KIND(rv) == K_REAL) return (LDD(rv) > 0.5) | ((uint64_t)rv << 32);
    return rtn_5556250_slow(esp, ecx, edx);
}
#endif
#define rtn_401680 rtn_401680_slow
/* la misma, marcada como poco probable: el codigo GML solo la llama si el temporal tiene algo que soltar, y asi el
   compilador aparta esa parte del camino habitual */
uint64_t rtn_401680_c(uint32_t esp, uint32_t ecx, uint32_t edx) X86_AS(rtn_401680_slow) __attribute__((cold));
#define rtn_401870 rtn_401870_slow
#define rtn_408350 rtn_408350_slow
#define rtn_453880 rtn_453880_slow
#if !defined(RTN_INLINE_REAL)
#define rtn_5577260 rtn_5577260_slow
#else
/* YYCompareVal con dos REAL en linea; lo demas (y NaN, que puede ser inf - inf) en rt_native.c */
static inline uint64_t rtn_5577260(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint32_t a = LD32(esp), b = LD32(esp + 4);
    if (RV_KIND(a) == K_REAL && RV_KIND(b) == K_REAL) {
        double d = LDD(a) - LDD(b), prec = LDD(esp + 8);
        if (d == d) { int32_t r = prec >= fabs(d) ? 0 : (0.0 <= d ? 1 : -1); return (uint32_t)r | ((uint64_t)(uint32_t)r << 32); }
    }
    return rtn_5577260_slow(esp, ecx, edx);
}
#endif
#define rtn_408290 rtn_408290_slow
#define rtn_5555f00 rtn_5555f00_slow
#define rtn_4084b0 rtn_4084b0_slow
#define rtn_408d20 rtn_408d20_slow
#define rtn_441fd0 rtn_441fd0_slow
#define rtn_408070 rtn_408070_slow
#define rtn_408610 rtn_408610_slow
#define rtn_441c20 rtn_441c20_slow
#define rtn_441ea0 rtn_441ea0_slow
#define rtn_441d70 rtn_441d70_slow
#define rtn_554a750 rtn_554a750_slow

/* 0x56ac1a0: el runner pregunta si debe reiniciar el juego a traves del cliente de Steam (si
   SteamAPI_InitSafe fallo y el juego exige Steam: "Steam must be running to play this game"). En el
   port nunca: en la Vita no hay Steam (roadmap 3.8) y el juego sigue con Steam desactivado. En el
   arnes de PC no cambia nada (alli Steam arranca y la original ya devuelve 0). */
static inline uint64_t rtn_56ac1a0(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)esp; (void)ecx; (void)edx; return 0; }
#define RTN_POP_56ac1a0 0

/* Mutex::Lock (0x5628550, devuelve al = 1) y Unlock (0x5628560), thiscall sin argumentos. En la Vita el juego
   corre en un solo hilo (imports_threads.c no arranca los demas): no hacen nada. En el PC, las originales. */
uint64_t f_5628550(uint32_t, uint32_t, uint32_t); uint64_t f_5628560(uint32_t, uint32_t, uint32_t);
#ifdef __vita__
static inline uint64_t rtn_5628550(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)esp; (void)ecx; return 1u | ((uint64_t)edx << 32); }
static inline uint64_t rtn_5628560(uint32_t esp, uint32_t ecx, uint32_t edx) { (void)esp; (void)ecx; return (uint64_t)edx << 32; }
#else
static inline uint64_t rtn_5628550(uint32_t esp, uint32_t ecx, uint32_t edx) { return f_5628550(esp - 4, ecx, edx); }
static inline uint64_t rtn_5628560(uint32_t esp, uint32_t ecx, uint32_t edx) { return f_5628560(esp - 4, ecx, edx); }
#endif
#define RTN_POP_5628550 0
#define RTN_POP_5628560 0
/* 0x5641bc0 CSprite::preparar siluetas(fotograma), thiscall ret 4: ver rt_native.c */
uint64_t rtn_5641bc0(uint32_t esp, uint32_t ecx, uint32_t edx);
#define RTN_POP_5641bc0 4
/* 0x5672630(primitiva, textura, paso, n): reserva de vertices del motor (rt_text.c) */
uint64_t rtn_5672630(uint32_t esp, uint32_t ecx, uint32_t edx);
#define RTN_POP_5672630 0
/* gml_Script_get_controller_type_direct(mando): pasa a minusculas y busca palabras en la descripcion del
   mando, varias veces por fotograma. Se recuerda el resultado y se recalcula una de cada 128 veces. */
uint64_t rtn_ce5390(uint32_t esp, uint32_t ecx, uint32_t edx);
#define RTN_POP_ce5390 0

/* gml_Script_read_<personaje>_values: init_dev_mode copia con ellos los ataques de cada personaje para
   el modo desarrollador (~92 MB de heap medidos en H2). En el port no se ejecutan (g_no_devmode = 1);
   con 0 se llama a la traduccion original (arnes de PC, H2_DEVMODE=1, para comparar).
   YYRValue &f(self, other, result, argc, args): devuelve result con el real 0. */
extern int g_no_devmode;
#define RTN_DEVMODE(a)     uint64_t f_##a(uint32_t, uint32_t, uint32_t);     static inline uint64_t rtn_##a(uint32_t esp, uint32_t ecx, uint32_t edx) {         if (!g_no_devmode) return f_##a(esp - 4, ecx, edx);         uint32_t r = LD32(esp + 8); STD(r, 0.0); ST32(r + 0xC, K_REAL); return r;     }
RTN_DEVMODE(2e7c500)
RTN_DEVMODE(2e7d490)
RTN_DEVMODE(2e7f4e0)
RTN_DEVMODE(2e809a0)
RTN_DEVMODE(2e82590)
RTN_DEVMODE(2e83db0)
RTN_DEVMODE(2e85690)
RTN_DEVMODE(2e86d20)
RTN_DEVMODE(2e89790)
RTN_DEVMODE(2e8aad0)
RTN_DEVMODE(2e8bf50)
RTN_DEVMODE(2e8d0b0)
RTN_DEVMODE(2e8e050)
RTN_DEVMODE(2e8f120)
RTN_DEVMODE(2e90270)
RTN_DEVMODE(2e92630)
RTN_DEVMODE(2eef830)
RTN_DEVMODE(2ef1bf0)
#define RTN_POP_2e7c500 0
#define RTN_POP_2e7d490 0
#define RTN_POP_2e7f4e0 0
#define RTN_POP_2e809a0 0
#define RTN_POP_2e82590 0
#define RTN_POP_2e83db0 0
#define RTN_POP_2e85690 0
#define RTN_POP_2e86d20 0
#define RTN_POP_2e89790 0
#define RTN_POP_2e8aad0 0
#define RTN_POP_2e8bf50 0
#define RTN_POP_2e8d0b0 0
#define RTN_POP_2e8e050 0
#define RTN_POP_2e8f120 0
#define RTN_POP_2e90270 0
#define RTN_POP_2e92630 0
#define RTN_POP_2eef830 0
#define RTN_POP_2ef1bf0 0
