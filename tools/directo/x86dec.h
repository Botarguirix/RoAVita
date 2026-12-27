/* Decodificador de x86 de 32 bits para el traductor directo (roadmap 8.2b, fase 1). C sin dependencias: tiene que valer en la Vita. */
#pragma once
#include <stdint.h>

enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
/* operaciones que el emisor conoce; el resto sale como O_SLOW (un interprete de una instruccion, dslow.c) */
enum { O_BAD, O_SLOW, O_ALU, O_TEST, O_MOV, O_MOVZX, O_MOVSX, O_LEA, O_PUSH, O_POP, O_INC, O_DEC, O_NEG, O_NOT, O_SHIFT, O_IMUL2, O_MUL1,
       O_IMUL1, O_CDQ, O_CWDE, O_XCHG, O_LEAVE, O_NOP, O_CALL, O_CALLI, O_JMP, O_JMPI, O_JCC, O_RET, O_SETCC, O_CMOV, O_SHXD, O_BT, O_INT3, O_LAHF,
       /* SSE: x = registro del campo reg, operando E = registro o memoria */
       O_MOVSD, O_MOVSS, O_MOVAPS, O_MOVLP, O_MOVHP, O_MOVD, O_MOVQ, O_ARITH, O_PARITH, O_UCOM, O_LOGIC, O_CVTSI, O_CVTTS, O_CVTFF, O_CVTPP, O_CVTDQ2PS,
       O_CVTDQ2PD, O_UNPLDQ, O_UNPLQDQ, O_PSHUFD,
       /* x87 frecuentes */
       O_FLD, O_FSTP };
enum { AADD, AOR, AADC, ASBB, AAND, ASUB, AXOR, ACMP };
enum { SROL, SROR, SRCL, SRCR, SSHL, SSHR, SSAL, SSAR };
enum { K_NONE, K_REG, K_XMM, K_MEM, K_IMM };

typedef struct {
    uint8_t kind, reg;         /* K_REG / K_XMM */
    int8_t base, index;        /* K_MEM: -1 = no hay */
    uint8_t scale, reloc, fs;  /* reloc: el desplazamiento (o inmediato) es una direccion de la imagen */
    uint32_t v;                /* desplazamiento o inmediato */
} opnd;

typedef struct {
    uint32_t a;          /* direccion */
    uint8_t len, op, sub, w;  /* w: ancho en bits de la operacion (8, 16, 32, 64) */
    uint8_t srcw, lock, rep, store;   /* store: el operando E es el destino */
    uint8_t esc[3], modrm, imm8, pfx, map;  /* para O_SLOW */
    opnd d, s, t;        /* destino, origen, tercero (inmediato) */
    uint32_t target;     /* saltos y llamadas directas */
} x86ins;

/* reloc(ctx, va): 1 si la palabra de 32 bits de `va` esta en la tabla .reloc */
typedef int (*reloc_fn)(void *ctx, uint32_t va);
int x86_decode(const uint8_t *p, uint32_t va, uint32_t left, reloc_fn rf, void *ctx, x86ins *o);
