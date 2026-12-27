/* Interprete del subconjunto de Thumb-2/VFP/NEON que emite el traductor directo. Escrito a partir del manual de ARM, no del emisor. */
#pragma once
#include <stdint.h>
typedef struct {
    uint32_t r[16]; uint32_t n, z, c, v;
    union { double d[32]; float s[64]; uint32_t u[64]; uint64_t q[32]; uint8_t b[256]; } f;
    uint64_t steps; uint32_t bad; uint32_t fault;   /* fault: direccion no valida */
} arm;
enum { A_OK, A_BL, A_UNDEF, A_FAULT, A_ALIGN };
int arm_valid(uint32_t a, uint32_t n, int wr);  /* lo pone el banco */
int arm_step(arm *A);  /* A_BL: ha llegado a un bl/b.w (r[15] sin mover); lo decide el banco con arm_bl */
void arm_branch(arm *A);                        /* ejecuta de verdad ese bl/b.w */
