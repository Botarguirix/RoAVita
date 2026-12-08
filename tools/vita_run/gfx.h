/* Dibujo con vitaGL (gfx.c): lo que le pasa la capa de Direct3D 11 (com.c). */
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t w, h, fmt, bind;   /* D3D11_TEXTURE2D_DESC: formato DXGI y BindFlags */
    int backbuf;                /* es la pantalla */
    unsigned id, fbo;           /* textura y framebuffer de GL (0: aun no) */
    uint32_t page;              /* huella de la pagina convertida (texconv.py), o 0 */
    uint32_t used;              /* ultimo fotograma en que se uso */
    int linear, wrap;
    int slot;                   /* trozo de la zona de paginas */
    int pend; float pc[4];      /* borrado por hacer y su color */
    int known; float box[4];    /* superficie borrada a transparente: rectangulo donde se ha dibujado despues */
} gtex;

typedef struct {
    const uint8_t *verts; uint32_t stride, count;
    int o_pos, o_col, o_tex;    /* desplazamientos en el vertice (-1: no lo lleva) */
    const float *mvp, *wv;      /* mundo-vista-proyeccion y mundo-vista */
    int textured, fog, atest;
    float fog_start, fog_rcp, fog_col[3], aref;
    struct gshader *sh;         /* shader del juego (NULL: el basico) y sus constantes */
    const uint8_t *ucb; uint32_t ucb_size;
} gdraw;

void vr_gfx_init(void);
gtex *vr_gfx_tex_new(uint32_t w, uint32_t h, uint32_t fmt, uint32_t bind, int backbuf);
void vr_gfx_tex_free(gtex *t);
void vr_gfx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch);
void vr_gfx_target(gtex *t);
void vr_gfx_texture(int unit, gtex *t);
struct gshader *vr_gfx_shader(const void *dxbc, uint32_t n);  /* por su huella (shdrconv.py); NULL si no es del juego */
void vr_gfx_viewport(const float *v);       /* D3D11_VIEWPORT */
void vr_gfx_scissor(const int32_t *r);      /* D3D11_RECT */
void vr_gfx_raster(const uint32_t *d);      /* D3D11_RASTERIZER_DESC */
void vr_gfx_blend(const uint32_t *d);       /* D3D11_BLEND_DESC */
void vr_gfx_sampler(const uint32_t *d);     /* D3D11_SAMPLER_DESC */
void vr_gfx_topology(uint32_t t);
void vr_gfx_clear(gtex *t, const float *rgba);
void vr_gfx_draw(const gdraw *d);
void vr_gfx_present(void);
