/* Fuente del juego elegida en el menu MODS (fontmod.c) */
#pragma once
#include <stdint.h>
#define FM_MAX 48
int fm_init(const char *datawin, const char *own_dir, const char *user_dir);  /* fuentes de data.win que se pueden cambiar */
int fm_count(void);            /* entradas de la lista (0: Original) */
const char *fm_name(int i);
int fm_select(int i);          /* 0: no se pudo leer */
int fm_current(void);
int fm_page_used(int page);    /* la pagina n de data.win lleva letras que hay que cambiar */
void fm_patch(int page, uint8_t *idx, uint32_t w, uint32_t h, const uint32_t *pal);
extern volatile int vr_font_ver;
