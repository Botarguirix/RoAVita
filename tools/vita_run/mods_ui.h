#ifndef MODS_UI_H
#define MODS_UI_H
#include <stdint.h>
#define MUI_W 640
#define MUI_H 400
#define MUI_ROW 96
int mui_font(const char *path);
void mui_draw(uint32_t *px, const char *title, const char (*row)[MUI_ROW], int n, int sel, const char *help);
#endif
