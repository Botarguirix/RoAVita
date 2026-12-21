/* Dibujo en otro nucleo: el juego (nucleo 0) solo apunta ordenes en una cola y un hilo (nucleo 1) las ejecuta
   con vitaGL (gfx.c). Cada orden lleva copiado lo que necesita (vertices, matrices, constantes), porque el juego
   reutiliza sus buferes enseguida. Como mucho va un fotograma por delante.
   Las subidas grandes de texturas esperan a que el hilo las haga, para no copiarlas. */
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/processmgr.h>
#include <stdlib.h>
#include "vr.h"
#include "gfx.h"
#include "gfxq_names.h"
void gx_tex_free(gtex *t);
void gx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch);
void gx_target(gtex *t);
void gx_texture(int unit, gtex *t);
void gx_viewport(const float *v);
void gx_scissor(const int32_t *r);
void gx_raster(const uint32_t *d);
void gx_blend(const uint32_t *d);
void gx_sampler(const uint32_t *d);
void gx_topology(uint32_t t);
void gx_clear(gtex *t, const float *c);
void gx_draw(const gdraw *d);
void gx_present(void);
#undef vr_gfx_tex_free
#undef vr_gfx_tex_upload
#undef vr_gfx_target
#undef vr_gfx_texture
#undef vr_gfx_viewport
#undef vr_gfx_scissor
#undef vr_gfx_raster
#undef vr_gfx_blend
#undef vr_gfx_sampler
#undef vr_gfx_topology
#undef vr_gfx_clear
#undef vr_gfx_draw
#undef vr_gfx_present

enum { Q_WRAP, Q_FREE, Q_UPLOAD, Q_TARGET, Q_TEX, Q_VIEW, Q_SCISSOR, Q_RASTER, Q_BLEND, Q_SAMPLER, Q_TOPO, Q_CLEAR, Q_DRAW, Q_PRESENT };
typedef struct { uint32_t op, size; } qh;                          /* size: bytes de la orden, cabecera incluida */
typedef struct { gtex *t; uint32_t x, y, w, h, pitch; const void *src; } qup;
#define QSZ (4u << 20)
static uint8_t *q; static volatile uint32_t head, tail;            /* posiciones que solo crecen; indice: % QSZ */
static volatile int idle; static SceUID s_work, s_frame; SceUID vr_gfx_tid = -1;
#define BAR() __asm__ volatile("dmb" ::: "memory")

uint32_t vr_ops[16][2];
uint32_t vr_q_us[2];  /* microsegundos del hilo: sin trabajo y presentando (espera a la GPU) */
static void run(uint32_t op, uint8_t *b) {
    switch (op) {
    case Q_FREE: gx_tex_free(*(gtex **)b); break;
    case Q_UPLOAD: { qup *u = (qup *)b; gx_tex_upload(u->t, u->x, u->y, u->w, u->h, u->src ? u->src : u + 1, u->pitch); break; }
    case Q_TARGET: gx_target(*(gtex **)b); break;
    case Q_TEX: gx_texture(((int *)b)[0], ((gtex **)b)[1]); break;
    case Q_VIEW: gx_viewport((float *)b); break;
    case Q_SCISSOR: gx_scissor((int32_t *)b); break;
    case Q_RASTER: gx_raster((uint32_t *)b); break;
    case Q_BLEND: gx_blend((uint32_t *)b); break;
    case Q_SAMPLER: gx_sampler((uint32_t *)b); break;
    case Q_TOPO: gx_topology(*(uint32_t *)b); break;
    case Q_CLEAR: gx_clear(*(gtex **)b, (float *)(b + 4)); break;
    case Q_DRAW: gx_draw((gdraw *)b); break;
    case Q_PRESENT: { uint32_t t = sceKernelGetProcessTimeLow(); gx_present(); vr_q_us[1] += sceKernelGetProcessTimeLow() - t; } sceKernelSignalSema(s_frame, 1); break;
    }
}
static int worker(SceSize a, void *p) {
    (void)a; (void)p;
    for (;;) {
        if (tail == head) {
            idle = 1; BAR();
            if (tail == head) { SceUInt to = 3000; uint32_t t = sceKernelGetProcessTimeLow(); sceKernelWaitSema(s_work, 1, &to); vr_q_us[0] += sceKernelGetProcessTimeLow() - t; }
            idle = 0; continue;
        }
        BAR(); qh *h = (qh *)(q + tail % QSZ);
        if (h->op != Q_WRAP) { uint32_t t = sceKernelGetProcessTimeLow(), o = h->op; run(o, (uint8_t *)(h + 1)); t = sceKernelGetProcessTimeLow() - t;
            static gtex *rt; static uint32_t key; 
            if (o == Q_TARGET) { gtex *n = *(gtex **)(h + 1); if (n != rt) { rt = n; vr_ops[14][0]++; } }
            key = o; vr_ops[key][0]++; vr_ops[key][1] += t; if (o == Q_DRAW && t > 1000) { gdraw *g = (gdraw *)(h + 1); static uint32_t lg; vr_ops[15][0]++; vr_ops[15][1] += t; if (lg++ % 97 == 0) vr_log("  dibujo lento: %u us, destino %ux%u, %u vertices, shader %d\n", (unsigned)t, rt ? (unsigned)rt->w : 0, rt ? (unsigned)rt->h : 0, (unsigned)g->count, g->sh != 0); } }
        BAR(); tail += h->size;
    }
    return 0;
}
static void kick(void) { BAR(); if (idle) { idle = 0; sceKernelSignalSema(s_work, 1); } }
static void *put(uint32_t n) {  /* sitio para una orden con n bytes de datos, siempre seguidos */
    uint32_t sz = (n + sizeof(qh) + 15u) & ~15u, left = QSZ - head % QSZ, need = sz > left ? sz + left : sz;
    while (QSZ - (head - tail) < need) { kick(); sceKernelDelayThread(100); }
    if (sz > left) { qh *w = (qh *)(q + head % QSZ); w->op = Q_WRAP; w->size = left; BAR(); head += left; }
    qh *h = (qh *)(q + head % QSZ); h->size = sz; return h + 1;
}
static void end(void *p, uint32_t op) { qh *h = (qh *)p - 1; h->op = op; BAR(); head += h->size; }
static void drain(void) { while (tail != head) { kick(); sceKernelDelayThread(100); } }
static void put_copy(uint32_t op, const void *d, uint32_t n) { void *p = put(n); memcpy(p, d, n); end(p, op); }

void vr_gfxq_init(void) {
    void *b = NULL; SceUID m = sceKernelAllocMemBlock("rivals_cola", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, QSZ + 4096, NULL);  /* vitaGL copia algo mas alla del ultimo vertice */
    if (m < 0 || sceKernelGetMemBlockBase(m, &b) < 0) vr_log("gfxq: sin memoria\n");
    q = b; s_work = sceKernelCreateSema("rv_trabajo", 0, 0, 1 << 20, NULL); s_frame = sceKernelCreateSema("rv_fotograma", 0, 1, 2, NULL);
    vr_gfx_tid = sceKernelCreateThread("dibujo", worker, 0x10000100 - 8, 1u << 20, 0, SCE_KERNEL_CPU_MASK_USER_1, NULL);
    sceKernelStartThread(vr_gfx_tid, 0, NULL);
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_0);
}
void vr_gfx_tex_free(gtex *t) { if (t) put_copy(Q_FREE, &t, 4); }
void vr_gfx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch) {
    if (!t || !src || !w || !h) return;
    uint32_t n = pitch * (h - 1) + 4u * w; qup u = {t, x, y, w, h, pitch, NULL};
    if (n > 65536) { u.src = src; put_copy(Q_UPLOAD, &u, sizeof u); drain(); return; }
    uint8_t *p = put(sizeof u + n); memcpy(p, &u, sizeof u); memcpy(p + sizeof u, src, n); end(p, Q_UPLOAD);
}
void vr_gfx_target(gtex *t) { put_copy(Q_TARGET, &t, 4); }
void vr_gfx_texture(int unit, gtex *t) { uint32_t d[2] = {(uint32_t)unit, W32(t)}; put_copy(Q_TEX, d, 8); }
void vr_gfx_viewport(const float *v) { put_copy(Q_VIEW, v, 16); }
void vr_gfx_scissor(const int32_t *r) { put_copy(Q_SCISSOR, r, 16); }
void vr_gfx_raster(const uint32_t *d) { put_copy(Q_RASTER, d, 40); }
void vr_gfx_blend(const uint32_t *d) { put_copy(Q_BLEND, d, 40); }
void vr_gfx_sampler(const uint32_t *d) { put_copy(Q_SAMPLER, d, 8); }
void vr_gfx_topology(uint32_t t) { put_copy(Q_TOPO, &t, 4); }
void vr_gfx_clear(gtex *t, const float *c) { uint32_t d[5] = {W32(t)}; memcpy(d + 1, c, 16); put_copy(Q_CLEAR, d, 20); }
void vr_gfx_draw(const gdraw *d) {
    if (!d->count || !d->verts || !d->mvp) return;
    uint32_t nv = (d->count * d->stride + 3u) & ~3u, nu = d->ucb ? (d->ucb_size + 3u) & ~3u : 0;
    if (nv > QSZ / 4) return;
    uint8_t *p = put(sizeof *d + 128 + nu + nv), *o = p + sizeof *d; gdraw *g = (gdraw *)p; *g = *d;
    memcpy(o, d->mvp, 64); g->mvp = (float *)o; o += 64;
    if (d->wv) { memcpy(o, d->wv, 64); g->wv = (float *)o; }
    o += 64;
    if (nu) { memcpy(o, d->ucb, d->ucb_size); g->ucb = o; o += nu; }
    memcpy(o, d->verts, d->count * d->stride); g->verts = o;
    end(p, Q_DRAW); kick();
}
void vr_gfx_idle(void) { drain(); }  /* hasta que el hilo haya hecho todo lo pedido (menu MODS) */
void vr_gfx_present(void) { sceKernelWaitSema(s_frame, 1, NULL); end(put(0), Q_PRESENT); kick(); }
