/* Datos del juego para la Vita, hechos en la propia consola (roadmap 8.2b, fase 4). Ver docs/TRADUCTOR.md. */
#pragma once
#include <stdint.h>
enum { DT_LEE, DT_TEX, DT_SON, DT_CORTA, DT_FASES };
typedef struct { const char *ent, *sal; /* carpetas, acabadas en / (en la consola, la misma) */ int (*avance)(int fase, uint32_t hecho, uint32_t total); char error[200]; } datos_c;
int datos(datos_c *c);  /* 0 bien, 1 error (c->error), 2 parado: la siguiente vez sigue */
