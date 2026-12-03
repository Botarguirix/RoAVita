/* Carga y reubicacion de la imagen del exe (ver imgload.c). */
#pragma once
#include <stdint.h>

typedef uint8_t *(*img_alloc_fn)(uint32_t size);
typedef struct {
    uint8_t *base;      /* donde quedo la imagen */
    uint32_t size;      /* SizeOfImage */
    uint32_t base0;     /* direccion para la que se enlazo (0x400000) */
    uint32_t entry;     /* punto de entrada, sin reubicar */
    uint32_t nrelocs;   /* reubicaciones aplicadas */
    uint32_t text_lo, text_hi;  /* .text, sin reubicar */
} img_info;

extern uint32_t g_delta;
/* 0 si va bien; <0: archivo no valido, sin memoria, secciones fuera de rango, reubicacion rara */
int img_load(const uint8_t *file, uint32_t size, img_alloc_fn alloc, img_info *out);
