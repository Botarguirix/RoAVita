/* Capa nativa de la Vita (tools/vita_run): lo comun a los imports_*.c.
   Convenio de cada imp_<DLL>_<funcion>(esp, ecx, edx): stdcall, argumentos en la pila emulada desde
   esp + 4; deja g_esp = esp + 4 + 4 * nargs y devuelve eax (edx en los 32 bits altos). */
#pragma once
#include <stdint.h>
#include <string.h>
#include "x86rt.h"
/* Nucleo de los hilos auxiliares (sonido, carga de sonido, medidor, tiempo de GPU). Con -DNUCLEO3 van al 4.o nucleo (el 3),
   que solo existe con el plugin CapUnlocker cargado (*KERNEL); sin el, el 2. Logica: nucleo 0; dibujo: nucleo 1. */
#ifdef NUCLEO3
#define VR_CPU_AUX 0x80000
#else
#define VR_CPU_AUX SCE_KERNEL_CPU_MASK_USER_2
#endif

void vr_log(const char *fmt, ...);
extern volatile int vr_where;  /* capa en marcha, para el medidor (prof.c) */
extern uint32_t vr_img_base;
extern uint32_t vr_last_error;

#define ARG(i) LD32(esp + 4u + 4u * (i))
#define RET(n, v) do { g_esp = esp + 4u + 4u * (n); return (uint32_t)(v); } while (0)
#define FIRST(name) do { static int once_; if (!once_) { once_ = 1; vr_log("  importacion %s\n", name); } } while (0)
#define W32(p) ((uint32_t)(uintptr_t)(p))
#define IMP(dll, fn) uint64_t imp_##dll##_##fn(uint32_t esp, uint32_t ecx, uint32_t edx)
#define UNUSED_REGS (void)ecx; (void)edx

/* Identificadores (HANDLE) de Windows: 0x1000 + 4 * i. Archivo, busqueda, evento, hilo... */
enum { VH_FREE, VH_FILE, VH_FIND, VH_EVENT, VH_THREAD, VH_TIMER, VH_OTHER };
typedef struct { int type; int fd; void *p; uint32_t a, b; } vr_handle;
uint32_t vr_handle_new(int type);
vr_handle *vr_handle_get(uint32_t h, int type);  /* NULL si no es de ese tipo */
void vr_handle_free(uint32_t h);

/* heap del juego (imports_kernel32.c): hueco de .text y bloques del sistema */
uint32_t vr_heap_alloc(uint32_t n, int zero);
void vr_heap_free(uint32_t a);

/* Texto de Windows (UTF-16 en la pila emulada) a char (latin-1 truncado), y al reves */
void vr_w2a(uint32_t w, char *out, int max);
void vr_a2w(const char *a, uint32_t w, int max);
/* Ruta de Windows a ruta de la Vita: C:\Rivals\x -> ux0:data/rivals/x; el resto de C:\ y las
   relativas a ux0:data/rivals/...; barras invertidas a '/' */
void vr_path(const char *win, char *out, int max);
