/* Decodificador de x86 de 32 bits (ver x86dec.h). Devuelve la longitud, o 0 si no la conoce. */
#include <string.h>
#include "x86dec.h"

typedef struct { const uint8_t *p; uint32_t va, n, left; reloc_fn rf; void *ctx; int bad; } rdr;
static uint32_t u8(rdr *r) { if (r->n >= r->left) { r->bad = 1; return 0; } return r->p[r->n++]; }
static uint32_t u16(rdr *r) { uint32_t a = u8(r); return a | u8(r) << 8; }
static uint32_t u32(rdr *r) { uint32_t a = u16(r); return a | u16(r) << 16; }
static uint32_t u32r(rdr *r, uint8_t *rel) { *rel = (uint8_t)r->rf(r->ctx, r->va + r->n); return u32(r); }
static void immn(rdr *r, opnd *o, int w) {
    memset(o, 0, sizeof *o); o->kind = K_IMM; o->base = o->index = -1;
    if (w == 8) o->v = u8(r); else if (w == 16) o->v = u16(r); else o->v = u32r(r, &o->reloc);
}
static void imms8(rdr *r, opnd *o, int w) {
    memset(o, 0, sizeof *o); o->kind = K_IMM; o->base = o->index = -1;
    o->v = (uint32_t)(int32_t)(int8_t)u8(r); if (w == 16) o->v &= 0xffff;
}
static void setr(opnd *o, int k, int reg) { memset(o, 0, sizeof *o); o->kind = (uint8_t)k; o->reg = (uint8_t)reg; o->base = o->index = -1; }

/* operando E del ModRM; regk: K_REG o K_XMM si es un registro */
static void modrm(rdr *r, x86ins *i, opnd *e, int regk, int fs) {
    uint8_t m = i->modrm, mod = m >> 6, rm = m & 7;
    setr(e, regk, rm);
    if (mod == 3) return;
    e->kind = K_MEM; e->reg = 0; e->scale = 0; e->fs = (uint8_t)fs;
    int base = rm;
    if (rm == 4) {
        uint32_t s = u8(r); e->scale = (uint8_t)(s >> 6); int ix = (s >> 3) & 7; base = s & 7;
        e->index = ix == 4 ? -1 : (int8_t)ix;
    }
    if (base == 5 && mod == 0) { e->base = -1; e->v = u32r(r, &e->reloc); return; }
    e->base = (int8_t)base;
    if (mod == 1) e->v = (uint32_t)(int32_t)(int8_t)u8(r);
    else if (mod == 2) e->v = u32r(r, &e->reloc);
}

int x86_decode(const uint8_t *p, uint32_t va, uint32_t left, reloc_fn rf, void *ctx, x86ins *o) {
    rdr R = {p, va, 0, left, rf, ctx, 0}, *r = &R;
    memset(o, 0, sizeof *o); o->a = va; o->d.base = o->d.index = o->s.base = o->s.index = o->t.base = o->t.index = -1;
    int os = 32, fs = 0; uint32_t b;
    for (;;) {
        b = u8(r);
        if (b == 0x66) { os = 16; o->pfx = o->pfx ? o->pfx : 1; }
        else if (b == 0xF2) { o->rep = 2; o->pfx = 3; }
        else if (b == 0xF3) { o->rep = 1; o->pfx = 2; }
        else if (b == 0xF0) o->lock = 1;
        else if (b == 0x64) fs = 1;
        else if (b == 0x2E || b == 0x3E || b == 0x26 || b == 0x36) {}
        else if (b == 0x65 || b == 0x67) return 0;
        else break;
        if (r->bad) return 0;
    }
    o->w = (uint8_t)os; o->op = O_SLOW; o->esc[0] = (uint8_t)b;
#define MRM() (o->modrm = (uint8_t)u8(r))
#define REGF ((o->modrm >> 3) & 7)
#define ISR ((o->modrm >> 6) == 3)
    if (b < 0x40 && (b & 7) < 6) {  /* ALU */
        int w = (b & 1) ? os : 8; o->op = O_ALU; o->sub = (uint8_t)(b >> 3); o->w = (uint8_t)w;
        switch (b & 7) {
        case 0: case 1: MRM(); modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
        case 2: case 3: MRM(); setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
        default: setr(&o->d, K_REG, EAX); immn(r, &o->s, w); o->imm8 = (uint8_t)o->s.v;
        }
        goto done;
    }
    switch (b) {
    case 0x40 ... 0x47: o->op = O_INC; setr(&o->d, K_REG, b & 7); break;
    case 0x48 ... 0x4F: o->op = O_DEC; setr(&o->d, K_REG, b & 7); break;
    case 0x50 ... 0x57: o->op = os == 32 ? O_PUSH : O_BAD; setr(&o->d, K_REG, b & 7); break;
    case 0x58 ... 0x5F: o->op = os == 32 ? O_POP : O_BAD; setr(&o->d, K_REG, b & 7); break;
    case 0x68: o->op = os == 32 ? O_PUSH : O_BAD; immn(r, &o->d, os); break;
    case 0x6A: o->op = O_PUSH; imms8(r, &o->d, 32); break;
    case 0x69: case 0x6B: MRM(); o->op = O_IMUL2; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs);
        if (b == 0x69) immn(r, &o->t, os); else imms8(r, &o->t, os); break;
    case 0x70 ... 0x7F: o->op = O_JCC; o->sub = b & 15; { int8_t k = (int8_t)u8(r); o->target = va + r->n + (int32_t)k; } break;
    case 0x80: case 0x81: case 0x83: { int w = b == 0x80 ? 8 : os; MRM(); o->op = O_ALU; o->sub = REGF; o->w = (uint8_t)w;
        modrm(r, o, &o->d, K_REG, fs); if (b == 0x81) immn(r, &o->s, w); else if (b == 0x80) immn(r, &o->s, 8); else imms8(r, &o->s, w); o->imm8 = (uint8_t)o->s.v; } break;
    case 0x84: case 0x85: MRM(); o->op = O_TEST; o->w = b & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
    case 0x86: case 0x87: MRM(); o->op = O_XCHG; o->w = b & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
    case 0x88: case 0x89: MRM(); o->op = O_MOV; o->w = b & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
    case 0x8A: case 0x8B: MRM(); o->op = O_MOV; o->w = b & 1 ? os : 8; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
    case 0x8D: MRM(); if (ISR) return 0; o->op = O_LEA; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, 0); break;
    case 0x8F: MRM(); o->op = O_POP; modrm(r, o, &o->d, K_REG, fs); break;
    case 0x90: o->op = O_NOP; break;
    case 0x91 ... 0x97: o->op = O_XCHG; setr(&o->d, K_REG, EAX); setr(&o->s, K_REG, b & 7); break;
    case 0x98: o->op = O_CWDE; break;
    case 0x99: o->op = O_CDQ; break;
    case 0x9B: o->op = O_NOP; break;
    case 0x9F: o->op = O_LAHF; break;
    case 0xA0: case 0xA1: case 0xA2: case 0xA3: { opnd m; setr(&m, K_MEM, 0); m.fs = (uint8_t)fs; m.v = u32r(r, &m.reloc); opnd x; setr(&x, K_REG, EAX);
        o->op = O_MOV; o->w = b & 1 ? os : 8; if (b < 0xA2) { o->d = x; o->s = m; } else { o->d = m; o->s = x; } } break;
    case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF: o->w = b & 1 ? os : 8; break;
    case 0xA8: case 0xA9: o->op = O_TEST; o->w = b & 1 ? os : 8; setr(&o->d, K_REG, EAX); immn(r, &o->s, o->w); break;
    case 0xB0 ... 0xB7: o->op = O_MOV; o->w = 8; setr(&o->d, K_REG, b & 7); immn(r, &o->s, 8); break;
    case 0xB8 ... 0xBF: o->op = O_MOV; setr(&o->d, K_REG, b & 7); immn(r, &o->s, os); break;
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: MRM(); o->op = O_SHIFT; o->w = b & 1 ? os : 8; o->sub = REGF;
        modrm(r, o, &o->d, K_REG, fs);
        if (b < 0xD0) { immn(r, &o->s, 8); o->imm8 = (uint8_t)o->s.v; } else if (b < 0xD2) { setr(&o->s, K_IMM, 0); o->s.v = 1; } else setr(&o->s, K_REG, ECX);
        break;
    case 0xC2: o->op = O_RET; immn(r, &o->s, 16); break;
    case 0xC3: o->op = O_RET; setr(&o->s, K_IMM, 0); break;
    case 0xC6: case 0xC7: MRM(); o->op = O_MOV; o->w = b & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); immn(r, &o->s, o->w); break;
    case 0xC9: o->op = O_LEAVE; break;
    case 0xCC: case 0xF4: o->op = O_INT3; break;
    case 0xCD: u8(r); o->op = O_INT3; break;
    case 0xE8: { o->op = O_CALL; uint32_t k = u32(r); o->target = va + r->n + k; } break;
    case 0xE9: { o->op = O_JMP; uint32_t k = u32(r); o->target = va + r->n + k; } break;
    case 0xEB: { o->op = O_JMP; int8_t k = (int8_t)u8(r); o->target = va + r->n + (int32_t)k; } break;
    case 0xE3: { o->op = O_JCC; o->sub = 16; int8_t k = (int8_t)u8(r); o->target = va + r->n + (int32_t)k; } break;  /* jecxz */
    case 0x9C: case 0x9D: case 0x9E: case 0xFC: case 0xFD: case 0xF8: case 0xF9: case 0xF5: case 0xD7: break;  /* pushf, popf, sahf, cld, std, clc, stc, cmc, xlat */
    case 0xF6: case 0xF7: { MRM(); int w = b & 1 ? os : 8; o->w = (uint8_t)w; modrm(r, o, &o->d, K_REG, fs);
        switch (REGF) { case 0: case 1: o->op = O_TEST; immn(r, &o->s, w); break; case 2: o->op = O_NOT; break; case 3: o->op = O_NEG; break;
        case 4: if (w == 32) o->op = O_MUL1; break; case 5: if (w == 32) o->op = O_IMUL1; break; } } break;
    case 0xFE: case 0xFF: { MRM(); o->w = b & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); int g = REGF;
        if (g == 0) o->op = O_INC; else if (g == 1) o->op = O_DEC; else if (b == 0xFE) return 0;
        else if (g == 2) o->op = O_CALLI; else if (g == 4) o->op = O_JMPI; else if (g == 6) o->op = O_PUSH; else return 0; } break;
    case 0xD8 ... 0xDF: MRM(); modrm(r, o, &o->d, K_REG, fs);
        if (!ISR && (b == 0xD9 || b == 0xDD) && REGF == 0) { o->op = O_FLD; o->w = b == 0xD9 ? 32 : 64; }
        if (!ISR && (b == 0xD9 || b == 0xDD) && REGF == 3) { o->op = O_FSTP; o->w = b == 0xD9 ? 32 : 64; }
        break;
    case 0x0F: {
        uint32_t c = u8(r); o->map = 1; o->esc[0] = (uint8_t)c;
        int P = o->pfx;  /* 0 nada, 1 66, 2 F3, 3 F2 */
        switch (c) {
        case 0x05: case 0x0B: o->op = O_INT3; break;
        case 0xA2: break;                                   /* cpuid */
        case 0x01: MRM(); if (o->modrm != 0xD0) return 0; break;  /* xgetbv */
        case 0x18: case 0x19: case 0x1F: case 0x0D: MRM(); modrm(r, o, &o->d, K_REG, fs); o->op = O_NOP; break;
        case 0x40 ... 0x4F: MRM(); o->op = O_CMOV; o->sub = c & 15; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
        case 0x80 ... 0x8F: { o->op = O_JCC; o->sub = c & 15; uint32_t k = u32(r); o->target = va + r->n + k; } break;
        case 0x90 ... 0x9F: MRM(); o->op = O_SETCC; o->sub = c & 15; o->w = 8; modrm(r, o, &o->d, K_REG, fs); break;
        case 0xA3: case 0xAB: case 0xB3: case 0xBB: MRM(); modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); if (c == 0xA3 && ISR) o->op = O_BT; break;
        case 0xBA: MRM(); modrm(r, o, &o->d, K_REG, fs); immn(r, &o->s, 8); o->imm8 = (uint8_t)o->s.v; if (REGF == 4 && os == 32) o->op = O_BT; break;
        case 0xA4: case 0xAC: MRM(); o->op = O_SHXD; o->sub = c == 0xAC; modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); immn(r, &o->t, 8); o->imm8 = (uint8_t)o->t.v; break;
        case 0xA5: case 0xAD: MRM(); modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
        case 0xAF: MRM(); o->op = O_IMUL2; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
        case 0xB0: case 0xB1: case 0xC0: case 0xC1: MRM(); o->w = c & 1 ? os : 8; modrm(r, o, &o->d, K_REG, fs); setr(&o->s, K_REG, REGF); break;
        case 0xB6: case 0xB7: case 0xBE: case 0xBF: MRM(); o->op = c < 0xB8 ? O_MOVZX : O_MOVSX; o->srcw = c & 1 ? 16 : 8; setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
        case 0xBC: case 0xBD: MRM(); setr(&o->d, K_REG, REGF); modrm(r, o, &o->s, K_REG, fs); break;
        case 0xAE: MRM(); modrm(r, o, &o->d, K_REG, fs); if (ISR) o->op = O_NOP; break;
        case 0xC8 ... 0xCF: setr(&o->d, K_REG, c & 7); break;  /* bswap */
        case 0x77: o->op = O_NOP; break;
        case 0x38: o->map = 2; o->esc[0] = (uint8_t)u8(r); MRM(); setr(&o->d, K_XMM, REGF); modrm(r, o, &o->s, K_XMM, fs); break;
        case 0x3A: o->map = 3; o->esc[0] = (uint8_t)u8(r); MRM(); setr(&o->d, K_XMM, REGF); modrm(r, o, &o->s, (o->esc[0] & 0xF8) == 0x20 && o->esc[0] != 0x21 ? K_REG : (o->esc[0] & 0xFC) == 0x14 ? K_REG : K_XMM, fs);
            immn(r, &o->t, 8); o->imm8 = (uint8_t)o->t.v; break;
        case 0x10: case 0x11: case 0x28: case 0x29: case 0x6F: case 0x7F: case 0xD6: case 0x7E: case 0x6E: case 0x12: case 0x13: case 0x16: case 0x17:
        case 0xE7: case 0x2B: case 0x14: case 0x15: case 0x2A: case 0x2C: case 0x2D: case 0x2E: case 0x2F: case 0x50 ... 0x6D: case 0x70 ... 0x76: case 0xC2: case 0xC4: case 0xC5: case 0xC6:
        case 0xD0 ... 0xD5: case 0xD7 ... 0xE6: case 0xE8 ... 0xFE: {
            MRM(); int gx = c == 0x50 || c == 0x2C || c == 0x2D || c == 0xC5 || c == 0xD7;  /* reg es general */
            int ge = c == 0x6E || c == 0xC4 || c == 0x2A || (c == 0x7E && P != 2);       /* E es general */
            setr(&o->d, gx ? K_REG : K_XMM, REGF); modrm(r, o, &o->s, ge ? K_REG : K_XMM, fs);
            if (c == 0xC2 || c == 0xC4 || c == 0xC5 || c == 0xC6 || (c >= 0x70 && c <= 0x73)) { immn(r, &o->t, 8); o->imm8 = (uint8_t)o->t.v; }
            int mmx = P == 0 && (c == 0x2A || c == 0x2C || c == 0x2D) ? 1 : (c >= 0x60 && c <= 0x7F && P == 0) || (c >= 0xD0 && P == 0);
            if (mmx) break;
            if (c == 0x10 || c == 0x11) { o->op = P == 3 ? O_MOVSD : P == 2 ? O_MOVSS : O_MOVAPS; o->store = c & 1; }
            else if (c == 0x28 || c == 0x29 || c == 0x6F || c == 0x7F || c == 0xE7 || c == 0x2B) { o->op = O_MOVAPS; o->store = c == 0x29 || c == 0x7F || c == 0xE7 || c == 0x2B; }
            else if ((c == 0x12 || c == 0x13) && P < 2 && !ISR) { o->op = O_MOVLP; o->store = c & 1; }
            else if ((c == 0x16 || c == 0x17) && P < 2 && !ISR) { o->op = O_MOVHP; o->store = c & 1; }
            else if (c == 0x6E || (c == 0x7E && P == 1)) { o->op = O_MOVD; o->store = c == 0x7E; }
            else if (c == 0xD6 || c == 0x7E) { o->op = O_MOVQ; o->store = c == 0xD6; }
            else if (c == 0x58 || c == 0x59 || c == 0x5C || c == 0x5E || c == 0x51) {
                o->sub = c == 0x58 ? 0 : c == 0x5C ? 1 : c == 0x59 ? 2 : c == 0x5E ? 3 : 4; o->op = P >= 2 ? O_ARITH : O_PARITH; o->w = P == 3 || P == 1 ? 64 : 32; }
            else if (c == 0x2E || c == 0x2F) { o->op = O_UCOM; o->w = P == 1 ? 64 : 32; }
            else if (c == 0x57 || c == 0xEF) { o->op = O_LOGIC; o->sub = 0; }
            else if (c == 0x54 || c == 0xDB) { o->op = O_LOGIC; o->sub = 1; }
            else if (c == 0x55 || c == 0xDF) { o->op = O_LOGIC; o->sub = 2; }
            else if (c == 0x56 || c == 0xEB) { o->op = O_LOGIC; o->sub = 3; }
            else if (c == 0x2A && P >= 2) { o->op = O_CVTSI; o->w = P == 3 ? 64 : 32; }
            else if (c == 0x2C && P >= 2) { o->op = O_CVTTS; o->w = P == 3 ? 64 : 32; }
            else if (c == 0x5A && P >= 2) { o->op = O_CVTFF; o->w = P == 3 ? 64 : 32; }
            else if (c == 0x5A) { o->op = O_CVTPP; o->w = P == 1 ? 64 : 32; }
            else if (c == 0x5B && P == 0) o->op = O_CVTDQ2PS;
            else if (c == 0xE6 && P == 2) o->op = O_CVTDQ2PD;
            else if (c == 0x62 || c == 0x14) { if (c == 0x62 || P == 0) o->op = O_UNPLDQ; else o->op = O_UNPLQDQ; }
            else if (c == 0x6C) o->op = O_UNPLQDQ;
            else if (c == 0x70 && P == 1) o->op = O_PSHUFD;
            } break;
        default: return 0;
        }
        } break;
    default: return 0;
    }
done:
    if (R.bad || o->op == O_BAD) return 0;
    if (o->op == O_XCHG && o->d.kind == K_REG && o->d.reg == o->s.reg && o->w != 8) o->op = O_NOP;
    o->len = (uint8_t)R.n;
    return (int)R.n;
}
