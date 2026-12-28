/* Conversor para la consola (roadmap 8.2b, fase 3): el .exe del usuario -> ejecutable de la Vita, sin compilador. Ver docs/TRADUCTOR.md. */
#pragma once
#include <stdint.h>
enum { CV_EXE, CV_COPIA, CV_TRADUCE, CV_COMPRUEBA, CV_FASES };
typedef struct {
    const char *exe, *fun, *nat, *plantilla, *salida, *estado;  /* plantilla NULL: solo el codigo, para comparar en el PC */
    int (*avance)(int fase, uint32_t hecho, uint32_t total);    /* distinto de 0: parar (se puede reanudar) */
    char error[160];
} conv;
int convierte(conv *c);  /* 0 bien, 1 error (c->error), 2 parado */
void sha256(const char *path, uint8_t out[32], int (*avance)(int, uint32_t, uint32_t), int fase);
typedef struct { uint32_t h[8]; uint64_t n; uint8_t b[64]; } sha;
void sha_ini(sha *s); void sha_mas(sha *s, const uint8_t *p, uint32_t n); void sha_fin(sha *s, uint8_t *o);
