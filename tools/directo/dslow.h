#pragma once
#include "x86rt.h"
typedef struct { uint32_t r[16]; uint32_t cpsr, df, pad[2]; X128 x[8]; } dstate;  /* r: registros de ARM (r13 = esp del juego) */
int dslow(dstate *s, uint32_t w, uint32_t ea);  /* 0 si la hizo; 1 desconocida; 2 division por cero */
