/* Traductor directo x86 -> Thumb-2 (roadmap 8.2b, fase 1): una funcion cada vez. Ver docs/TRADUCTOR.md. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "x86dec.h"

/* destinos fuera de la funcion: clase << 28 | indice */
#define X_FUNC 0x10000000u  /* funcion traducida; con X_SKIP, sin su push {lr} (salto de cola) */
#define X_HELP 0x20000000u  /* auxiliar en ensamblador (dasm.S) */
#define X_NAT  0x30000000u  /* funcion nativa */
#define X_KIND(e) ((e) & 0x70000000u)
#define X_IDX(e) ((e) & 0x00ffffffu)
#define X_SKIP 0x80000000u
enum { H_ENTRY, H_NAT, H_RTN0, H_RTN4, H_SLOW, H_ICALL, H_CVTT, H_TRAP, H_FLD64, H_FLD32, H_FSTP64, H_FSTP32, H_N };

typedef struct { uint32_t off, ext; } fixup;  /* bl/b.w en off (bytes desde el principio del cuerpo) */

typedef struct {
    const uint8_t *file; uint32_t size, base, text_lo, text_hi, text_off;
    const uint8_t *relbits;                    /* un bit por byte de .text */
    int (*func_at)(uint32_t a);                /* indice de la funcion que empieza en a, o -1 */
    int (*nat_at)(uint32_t a, int call);       /* funcion nativa que la sustituye, o -1 */
    uint32_t (*thunk)(uint32_t a);             /* destino de un jmp suelto, o 0 */
    int (*rd32)(uint32_t va, uint32_t *v);     /* palabra de la imagen original */
} gctx;

typedef struct {
    uint8_t *code; uint32_t len; fixup *fx; uint32_t nfx;
    uint32_t nins, nslow, nunh, narm, npool;   /* instrucciones x86, por el interprete, sin tratar, ARM, bytes de constantes */
    uint32_t unh[24], slowop[4][256], bytes_op[64], n_op[64];
} tresult;

int translate(const gctx *g, uint32_t lo, uint32_t hi, int gml, tresult *r);  /* 0 si va bien; r->code y r->fx: memoria interna */
uint32_t x86_of(uint32_t off); const x86ins *x86_ins(uint32_t k); uint32_t x86_bloque(uint32_t k);  /* sobre la ultima funcion traducida */
extern const char *const UNH[24]; extern void *(*x_realloc)(void *, size_t);
