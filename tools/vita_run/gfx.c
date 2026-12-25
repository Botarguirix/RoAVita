/* Etapa 2 (roadmap 3.3): Direct3D 11 -> vitaGL. com.c reconoce los metodos que importan y llama aqui.
   Lo que usa el juego (medido en el PC con tools/h2/h2_d3dlog.c): un bufer de vertices dinamico, Draw sin
   indices, tres formatos de vertice, el shader basico de GameMaker (con y sin textura) y 14 shaders del
   juego. Primera version: todo se dibuja con el shader basico (transformacion, color, textura, niebla y
   prueba de alfa); los del juego de momento solo aportan su matriz.
   Texturas: las paginas de data.win no se suben al crearse (1,1 GB): se reconocen por su huella y, cuando
   se usan, se leen ya convertidas a 8 bits con paleta de ux0:data/rivals/tex (texconv.py), con un tope de
   memoria (se suelta la que lleva mas tiempo sin usarse). Las pequenas y las superficies van en RGBA.
   Orientacion: en D3D la fila 0 de una textura es la de arriba (y = +1). Al dibujar en una superficie se
   invierte la y para que quede igual y se pueda muestrear con las mismas coordenadas. */
#include <vitaGL.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include "vr.h"
#include "gfxq_names.h"
#include "gfx.h"
#include "fontmod.h"

#define SCREEN_H 544
#define VRAM_POOL (98u << 20)     /* CDRAM para vitaGL; el resto, para el heap del juego */
#define PAGE_ZONE (48u << 20)     /* parte de la CDRAM para las paginas de textura */

static int ready;
static uint32_t frame;
static uint64_t t_last;

/* vitaGL no mira los errores de la GPU y se cae despues: aqui quedan en el registro (build.sh: --wrap) */
static int user_free(void) {
    SceKernelFreeMemorySizeInfo fm; memset(&fm, 0, sizeof fm); fm.size = sizeof fm;
    return sceKernelGetFreeMemorySize(&fm) == 0 ? (int)fm.size_user / 1024 : 0;
}
int __real_sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *p, SceGxmRenderTarget **rt);
int __wrap_sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *p, SceGxmRenderTarget **rt) {
    int a = user_free(), r = __real_sceGxmCreateRenderTarget(p, rt);
    if (r && p->scenesPerFrame > 1) { SceGxmRenderTargetParams q = *p; q.scenesPerFrame = 1; r = __real_sceGxmCreateRenderTarget(&q, rt); }  /* sin RAM: el mas barato */
    vr_log("  destino de GPU %ux%u: %08x, RAM libre %d -> %d KiB\n", (unsigned)p->width, (unsigned)p->height, (unsigned)r, a, user_free());
    return r;
}
#ifdef GFX_EXP  /* cronometro de la GPU (EXP=1): cada escena de vitaGL avisa al acabar (query_fence); un hilo del nucleo 2 mira cuando.
   Lo que tarda una escena: desde que acabo la anterior (o desde que se envio, si la GPU ya estaba libre) hasta su aviso. */
#include <psp2/kernel/threadmgr.h>
static volatile struct { uint32_t t, dim; } gt_q[256]; static volatile uint32_t gt_sent; static uint32_t gt_dim, gt_disp; static volatile uint32_t *gt_addr;
static struct { uint32_t dim, n, us, max; } gt_tab[24]; static volatile uint32_t gt_busy; static SceUID gt_th = -1;
static int gt_run(SceSize a, void *p) {
    (void)a; (void)p; uint32_t done = *gt_addr, last = sceKernelGetProcessTimeLow();
    for (;;) {
        uint32_t d = *gt_addr, now = sceKernelGetProcessTimeLow();
        if (d != done) {
            uint32_t n = d - done;
            for (uint32_t k = 1; k <= n && n < 200; k++) {  /* si acaban varias entre dos miradas, se reparten el rato */
                uint32_t t = gt_q[(done + k) & 255].t, dim = gt_q[(done + k) & 255].dim, st = (int32_t)(t - last) > 0 ? t : last, us = (int32_t)(now - st) > 0 ? (now - st) / (n - k + 1) : 0, j = 0;
                while (j < 23 && gt_tab[j].dim && gt_tab[j].dim != dim) j++;
                gt_tab[j].dim = dim; gt_tab[j].n++; gt_tab[j].us += us; if (us > gt_tab[j].max) gt_tab[j].max = us;
                gt_busy += us; last = st + us;
            }
            done = d; last = now;
        }
        sceKernelDelayThread(40);
    }
    return 0;
}
int __real_sceGxmEndScene(SceGxmContext *c, const SceGxmNotification *v, const SceGxmNotification *f);
int __wrap_sceGxmEndScene(SceGxmContext *c, const SceGxmNotification *v, const SceGxmNotification *f) {
    if (f && f->address) {
        gt_q[f->value & 255].dim = gt_dim | gt_disp << 15; gt_q[f->value & 255].t = sceKernelGetProcessTimeLow(); gt_sent = f->value;
        if (gt_th < 0) { gt_addr = f->address; gt_th = sceKernelCreateThread("gpu_tiempo", gt_run, 0x10000100 - 20, 16384, 0, VR_CPU_AUX, NULL); sceKernelStartThread(gt_th, 0, NULL); }
    }
    return __real_sceGxmEndScene(c, v, f);
}
void vr_gpu_dump(uint32_t f) {
    vr_log("  GPU: %.2f ms por imagen;", gt_busy / 1000.0 / f); gt_busy = 0;
    for (int j = 0; j < 24; j++) if (gt_tab[j].n) { vr_log(" %ux%u%s x%.1f %.2f (max %.1f)", (unsigned)(gt_tab[j].dim >> 16), (unsigned)(gt_tab[j].dim & 0x7FFF), gt_tab[j].dim & 0x8000 ? " pantalla" : "", (double)gt_tab[j].n / f, gt_tab[j].us / 1000.0 / f, gt_tab[j].max / 1000.0); }
    memset(gt_tab, 0, sizeof gt_tab); vr_log("%c", 10);
}
#endif
int __real_sceGxmBeginScene(SceGxmContext *c, unsigned int f, const SceGxmRenderTarget *rt, const SceGxmValidRegion *v, SceGxmSyncObject *vs,
                            SceGxmSyncObject *fs, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds);
int __wrap_sceGxmBeginScene(SceGxmContext *c, unsigned int f, const SceGxmRenderTarget *rt, const SceGxmValidRegion *v, SceGxmSyncObject *vs,
                            SceGxmSyncObject *fs, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds) {
    static int n; int r = __real_sceGxmBeginScene(c, f, rt, v, vs, fs, cs, ds);
#ifdef GFX_EXP
    { unsigned x0, y0, x1, y1; sceGxmColorSurfaceGetClip(cs, &x0, &y0, &x1, &y1); gt_dim = (x1 + 1) << 16 | (y1 + 1); gt_disp = fs != NULL; }
#endif
    if (r && n++ < 20) vr_log("sceGxmBeginScene: error %08x (destino %p, color %p, profundidad %p)\n", (unsigned)r, (const void *)rt, (const void *)cs, (const void *)ds);
    return r;
}

/* --- shader basico --- */
/* La niebla casi nunca se usa y se pagaba en cada pixel: sin ella va otra version, con el mismo resultado. */
static const char VS[] =
    "attribute vec3 p; attribute vec4 c; attribute vec2 t;\n"
    "uniform mat4 m; uniform vec4 wz; uniform vec2 fg; uniform float fy;\n"
    "varying vec4 vc; varying vec2 vt; varying float vf;\n"
    "void main() { vec4 o = m * vec4(p, 1.0); o.y = o.y * fy; gl_Position = o; vc = c; vt = t;\n"
    "  vf = (dot(wz, vec4(p, 1.0)) - fg.x) * fg.y; }\n";
static const char VS_N[] =
    "attribute vec3 p; attribute vec4 c; attribute vec2 t;\n"
    "uniform mat4 m; uniform float fy;\n"
    "varying vec4 vc; varying vec2 vt;\n"
    "void main() { vec4 o = m * vec4(p, 1.0); o.y = o.y * fy; gl_Position = o; vc = c; vt = t; }\n";
#define FRAG(test) \
    "precision mediump float;\n" \
    "uniform sampler2D s; uniform vec4 fc; uniform float ar;\n" \
    "varying vec4 vc; varying vec2 vt; varying float vf;\n" \
    "void main() { vec4 k = texture2D(s, vt) * vc;\n" test \
    "  k.rgb = mix(k.rgb, fc.rgb, clamp(vf, 0.0, 1.0) * fc.a); gl_FragColor = k; }\n"
#define FRAG_N(test) \
    "precision mediump float;\n" \
    "uniform sampler2D s; uniform float ar;\n" \
    "varying vec4 vc; varying vec2 vt;\n" \
    "void main() { vec4 k = texture2D(s, vt) * vc;\n" test "  gl_FragColor = k; }\n"
typedef struct { GLuint id; GLint m, wz, fg, fy, s, fc, ar; int use_c, use_t; } prog;
static prog P_plain, P_test, P_fog, P_ftest;  /* sin y con prueba de alfa (discard es caro en esta GPU) */
static GLuint white;

static GLuint shader(GLenum k, const char *src) {
    GLuint s = glCreateShader(k); GLint ok = 0;
    glShaderSource(s, 1, &src, NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[400] = ""; glGetShaderInfoLog(s, sizeof b, NULL, b); vr_log("shader: no compila: %s\n", b); }
    return s;
}
static void program(prog *q, const char *vs, const char *fs) {
    q->id = glCreateProgram();
    glAttachShader(q->id, shader(GL_VERTEX_SHADER, vs)); glAttachShader(q->id, shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(q->id, 0, "p"); glBindAttribLocation(q->id, 1, "c"); glBindAttribLocation(q->id, 2, "t");
    glLinkProgram(q->id);
    GLint ok = 0; glGetProgramiv(q->id, GL_LINK_STATUS, &ok);
    q->m = glGetUniformLocation(q->id, "m"); q->wz = glGetUniformLocation(q->id, "wz"); q->fg = glGetUniformLocation(q->id, "fg");
    q->fy = glGetUniformLocation(q->id, "fy"); q->s = glGetUniformLocation(q->id, "s"); q->fc = glGetUniformLocation(q->id, "fc");
    q->ar = glGetUniformLocation(q->id, "ar");
    vr_log("programa %u: enlace %d, uniformes m%d wz%d fg%d fy%d s%d fc%d ar%d\n", (unsigned)q->id, ok, q->m, q->wz, q->fg, q->fy, q->s, q->fc, q->ar);
}

static void pages_init(void);
static void mem_log(const char *w) {
    struct mallinfo mi = mallinfo(); unsigned k = 64;
    for (; k; k--) { void *volatile p = malloc(k << 20); if (p) { free(p); break; } }
    vr_log("memoria %s: vitaGL CDRAM %u KiB, RAM %u KiB libres; newlib usado %u KiB, mayor bloque %u MiB\n", w,
           ready ? (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10) : 0, ready ? (unsigned)(vglMemFree(VGL_MEM_RAM) >> 10) : 0, (unsigned)(mi.uordblks >> 10), k);
}

void vr_gfx_init(void) {
    mem_log("antes de vitaGL");
    vglSetupRenderTargetScenesNum(2, 4);  /* con 1, volver a una superficie en el mismo fotograma espera a la GPU (14-19 ms) */
    vglSetCircularPoolSize(12u << 20);  /* vertices sueltos, entre 3 fotogramas */
    vglSetParamBufferSize(6u << 20);  /* escenas pequenas: el juego dibuja pocos miles de vertices */
    /* devuelve GL_TRUE si ha tenido que cambiar la resolucion, no si ha ido bien */
    vglSetShaderCachePath("ux0:data/rivals/shaders");
    vglInitWithCustomSizes(0, 960, SCREEN_H, 8u << 20, VRAM_POOL, 0, 0, SCE_GXM_MULTISAMPLE_NONE);
    ready = 1;
    mem_log("con vitaGL");
    program(&P_plain, VS_N, FRAG_N("")); program(&P_test, VS_N, FRAG_N("  if (k.a <= ar) discard;\n"));
    program(&P_fog, VS, FRAG("")); program(&P_ftest, VS, FRAG("  if (k.a <= ar) discard;\n"));
    const uint32_t w = 0xFFFFFFFFu;
    glGenTextures(1, &white); glBindTexture(GL_TEXTURE_2D, white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, &w);
    glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glClearColor(0.05f, 0.05f, 0.25f, 1.0f);
    for (int i = 0; i < 3; i++) { glClear(GL_COLOR_BUFFER_BIT); vglSwapBuffers(GL_FALSE); }
    pages_init();
    mem_log("con shaders");
}

/* --- texturas --- */
/* Las paginas van comprimidas en un solo archivo (texpack.py: una de 4 MB son 0,1-0,5 MB de lectura) y las que se usan,
   en una zona fija de la CDRAM repartida en trozos de potencia de dos: asi no se fragmenta. Antes cada pagina
   pedia su memoria; una de 4 MB no cabia seguida y, en cada intento, se soltaban las que si hacian falta.
   (Tener el paquete entero en RAM no cabe: con 4 personajes el juego usa toda la memoria, tambien la contigua.) */
#define UNIT (256u << 10)
#define NUNIT (PAGE_ZONE / UNIT)
#define BUF (5u << 20)
static uint8_t *page_buf, *zone, *zpal; static gtex *owner[NUNIT];
static SceUID pack = -1; static struct { uint32_t page, w, h, off, n; } pidx[128]; static uint32_t npidx;
static uint32_t zcol[NUNIT][256];  /* copia de las paletas: leer la CDRAM es lento */
static uint32_t page_ids[256]; /* pagina de data.win -> huella (datacut.py) */
static void *block(const char *nm, int type, uint32_t sz) {
    void *b = NULL; SceUID u = sceKernelAllocMemBlock(nm, type, sz, NULL);
    return u >= 0 && sceKernelGetMemBlockBase(u, &b) >= 0 ? b : NULL;
}
static void pages_init(void) {
    page_buf = block("rivals_pagina", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, BUF);
    zone = vglAlloc(PAGE_ZONE + 64, VGL_MEM_VRAM); zpal = vglAlloc(NUNIT * 1024 + 64, VGL_MEM_VRAM);
    if (!page_buf || !zone || !zpal) { vr_log("gfx: sin memoria para las paginas\n"); zone = NULL; return; }
    zone = (uint8_t *)(((uintptr_t)zone + 63) & ~63u); zpal = (uint8_t *)(((uintptr_t)zpal + 63) & ~63u);
    SceUID f = sceIoOpen("ux0:data/rivals/tex/paginas.bin", SCE_O_RDONLY, 0); int n = 0;
    if (f >= 0) { n = sceIoRead(f, page_ids, sizeof page_ids); sceIoClose(f); }
    uint32_t hd[2] = {0, 0}; pack = sceIoOpen("ux0:data/rivals/tex/paginas.rvz", SCE_O_RDONLY, 0);
    if (pack >= 0 && sceIoRead(pack, hd, 8) == 8 && hd[0] == 0x315A5652u && hd[1] <= 128 && sceIoRead(pack, pidx, hd[1] * 20) == (int)hd[1] * 20) npidx = hd[1];
    vr_log("paginas de textura en la lista: %d; en el paquete: %u; zona en %p\n", n / 4, (unsigned)npidx, zone);
}
/* LZ4 (un bloque); devuelve los bytes escritos, o 0 si los datos estan mal. Las zonas lisas salen con memset. */
static uint32_t unlz4(const uint8_t *s, uint32_t n, uint8_t *out, uint32_t cap) {
    const uint8_t *e = s + n; uint8_t *d = out, *de = out + cap;
    while (s < e) {
        uint32_t tk = *s++, l = tk >> 4, m = tk & 15, b;
        if (l == 15) do { if (s >= e) return 0; b = *s++; l += b; } while (b == 255);
        if (l > (uint32_t)(e - s) || l > (uint32_t)(de - d)) return 0;
        memcpy(d, s, l); d += l; s += l;
        if (s >= e) break;
        if (e - s < 2) return 0;
        uint32_t o = s[0] | (uint32_t)s[1] << 8; s += 2;
        if (m == 15) do { if (s >= e) return 0; b = *s++; m += b; } while (b == 255);
        m += 4;
        if (!o || o > (uint32_t)(d - out) || m > (uint32_t)(de - d)) return 0;
        if (o == 1) { memset(d, d[-1], m); d += m; }
        else while (m) { uint32_t k = m < o ? m : o; memcpy(d, d - o, k); d += k; m -= k; if (o < 4096) o += k; }  /* lo repetido crece: cada copia, el doble */
    }
    return (uint32_t)(d - out);
}
static int npad;  /* marcas bajo las superficies (pad_mark) */
static int npages;

static uint32_t fingerprint(const uint8_t *px, uint32_t w, uint32_t h) {  /* igual que texconv.py */
    uint32_t x = (2166136261u ^ w) * 16777619u; x = (x ^ h) * 16777619u;
    for (uint32_t i = 0, n = w * h; i < n; i += 61) { uint32_t v; memcpy(&v, px + 4 * i, 4); x = (x ^ v) * 16777619u; }
    return x;
}
gtex *vr_gfx_tex_new(uint32_t w, uint32_t h, uint32_t fmt, uint32_t bind, int backbuf) {
    gtex *t = calloc(1, sizeof *t);
    if (!t) { vr_log("gfx: sin memoria para una textura\n"); return NULL; }
    t->w = w; t->h = h; t->fmt = fmt; t->bind = bind; t->backbuf = backbuf;
    return t;
}
static void drop(gtex *t) {
    if (t->id) { glDeleteTextures(1, &t->id); t->id = 0; }
    if (t->page) { int had = 0; for (uint32_t i = 0; i < NUNIT; i++) if (owner[i] == t) { owner[i] = NULL; had = 1; } npages -= had; }
}
static void params(gtex *t) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    t->linear = 0; t->wrap = 0;
}
static void clear_now(gtex *t);
static struct { gtex *src, *dst; } al; static void al_flush(void); static uint32_t n_al[2];
/* Si el juego dibuja sobre src sin borrarla habria que copiar; pero dst se machaca entera en cada imagen antes de leerla. Visto
   30 veces seguidas (al_ok), no se copia y dst queda sin valor (al_old, al_bad). Si algun dia la lee antes: aviso y 600 copias mas. */
static gtex *al_old; static int al_ok, al_bad;
static void al_over(const gtex *t) { if (t == al_old && t) { al_ok++; al_old = NULL; } }
static void al_read(const gtex *t) { if (t == al_old && t) { if (al_bad) vr_log("  copia que si hacia falta: superficie %ux%u\n", (unsigned)t->w, (unsigned)t->h); al_ok = -600; al_old = NULL; } }
/* Dibujos aplazados: los primeros tras borrar una superficie esperan a que el juego vuelva a ella. En las selecciones se pinta
   el fondo, se va a otra superficie y se vuelve: eran dos escenas en vez de una, y abrir y cerrar una cuesta 1,4 ms de GPU. */
#define DF_N 4
#define DF_MEM 65536
static struct { gtex *rt; int n; uint32_t used; uint8_t *mem; struct { gdraw d; gtex *t; float m[32]; int vp[4], sc[4], so, lin, wrap; uint32_t bl[8], topo; } q[DF_N]; } df; static uint32_t n_df;
static void df_flush(void);
static int df_uses(const gtex *t) { if (df.n && t == df.rt) return 1; for (int i = 0; i < df.n; i++) if (df.q[i].t == t) return 1; return 0; }
void vr_gfx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch) {
    if (!ready || !t || !src || (t->fmt != 28 && t->fmt != 87)) return;
    if (df_uses(t)) df_flush();
    al_read(t);
    if (al.dst && (t == al.src || t == al.dst)) al_flush();
    if (t->pend) clear_now(t);
    t->known = 0;
    static int n; int lg = n++ < 130;
    if (!w || !h || x + w > t->w || y + h > t->h || t->backbuf) {
        static int m; if (m++ < 20) vr_log("  subida fuera de limites: %u,%u %ux%u en una textura de %ux%u (pantalla %d)\n", (unsigned)x, (unsigned)y, (unsigned)w, (unsigned)h, (unsigned)t->w, (unsigned)t->h, t->backbuf);
        return;
    }
    if (w == t->w && h == t->h && pitch == w * 4 && w >= 256 && h >= 128) {
        const uint8_t *a = src, *z = a + 4 * (w * h - 1);  /* pagina lisa de datacut.py: 5A C3 <numero> */
        if (a[0] == 0x5A && a[1] == 0xC3 && !memcmp(a, z, 4) && !memcmp(a, a + 4 * (w * (h / 2) + w / 2), 4) && page_ids[a[2]]) {
            drop(t); t->page = page_ids[a[2]]; return;
        }
        uint32_t f = fingerprint(src, w, h); char p[64];
        snprintf(p, sizeof p, "ux0:data/rivals/tex/%08x.rvt", (unsigned)f);
        FILE *o = fopen(p, "rb");
        if (o) { fclose(o); drop(t); t->page = f; return; }
        if (lg) vr_log("  textura %ux%u huella %08x: no es una pagina convertida\n", (unsigned)w, (unsigned)h, (unsigned)f);
    }
    if (t->w * t->h > 1024u * 1024u) { vr_log("  textura %ux%u demasiado grande: no se sube\n", (unsigned)w, (unsigned)h); return; }
    GLenum ext = t->fmt == 87 ? GL_BGRA : GL_RGBA;
    if (!t->id) {
        glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->w, t->h, 0, ext, GL_UNSIGNED_BYTE, (w == t->w && h == t->h && pitch == w * 4) ? src : NULL);
        params(t);
        if (w == t->w && h == t->h && pitch == w * 4) return;
    } else glBindTexture(GL_TEXTURE_2D, t->id);
    if (pitch == w * 4) glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, ext, GL_UNSIGNED_BYTE, src);
    else for (uint32_t i = 0; i < h; i++) glTexSubImage2D(GL_TEXTURE_2D, 0, x, y + i, w, 1, ext, GL_UNSIGNED_BYTE, (const uint8_t *)src + i * pitch);
}
#define VRAM_SPARE (6u << 20)  /* CDRAM que se deja para superficies */
/* hay un hueco seguido de n bytes en la CDRAM? Libre no basta: se fragmenta, y vitaGL se cae si no le dan sitio */
static int vram_fits(uint32_t n) {
    void *p = vglMemFree(VGL_MEM_VRAM) > n ? vglAlloc(n, VGL_MEM_VRAM) : NULL;
    if (!p) return 0;
    uint32_t a = (uint32_t)(uintptr_t)p; vglFree(p);
    return a >= 0x60000000u && a < 0x70000000u;  /* si vitaGL lo dio en otra memoria, tampoco vale */
}
/* sitio para n trozos (potencia de dos, alineado): el que tenga dentro lo que lleva mas tiempo sin usarse. Las
   grandes desde el principio y las pequenas desde el final. -1: todo se ha usado hace nada (la GPU va detras). */
static int zone_take(uint32_t n) {
    int best = -1; uint32_t bu = frame < 4 ? 0 : frame - 3;
    for (uint32_t j = 0; j < NUNIT; j += n) {
        uint32_t i = n >= 16 ? j : NUNIT - n - j, u = 0;
        for (uint32_t k = i; k < i + n; k++) if (owner[k] && owner[k]->used + 1 > u) u = owner[k]->used + 1;
        if (u < bu || (best < 0 && !u)) { bu = u; best = (int)i; if (!u) break; }
    }
    if (best >= 0) for (int k = best; k < best + (int)n; k++) if (owner[k]) drop(owner[k]);
    return best;
}
static void page_load(gtex *t) {
    uint32_t sz = t->w * t->h, n = sz > UNIT ? sz / UNIT : 1, got = 0; const uint8_t *pal = NULL;
    if (!zone || 1024 + sz > 4u * 1024u * 1024u + 1024u) return;
    uint64_t t0 = sceKernelGetProcessTimeWide(), tr = t0; int k = zone_take(n);
    if (k < 0) { static int m; if (m++ < 40) vr_log("  pagina %08x: no cabe, %d en uso\n", (unsigned)t->page, npages); return; }
    for (uint32_t i = 0; i < npidx; i++) if (pidx[i].page == t->page && pidx[i].w == t->w && pidx[i].h == t->h && pidx[i].n < BUF - sz - 1024) {
        uint8_t *z = page_buf + ((BUF - pidx[i].n - 1024) & ~63u); sceIoLseek32(pack, (int)pidx[i].off, SCE_SEEK_SET);  /* al final del bufer: no se pisan */
        if (sceIoRead(pack, z, 1024 + pidx[i].n) == (int)(1024 + pidx[i].n)) { tr = sceKernelGetProcessTimeWide(); pal = z; got = unlz4(z + 1024, pidx[i].n, page_buf, sz); }
        break;
    }
    if (got != sz) {  /* sin paquete: la pagina suelta, de la tarjeta */
        char p[64]; snprintf(p, sizeof p, "ux0:data/rivals/tex/%08x.rvt", (unsigned)t->page);
        SceUID o = sceIoOpen(p, SCE_O_RDONLY, 0); uint32_t r = 0;
        if (o >= 0) { sceIoLseek32(o, 12, SCE_SEEK_SET); pal = page_buf + sz; r = (uint32_t)sceIoRead(o, page_buf + sz, 1024) + (uint32_t)sceIoRead(o, page_buf, sz); sceIoClose(o); }
        if (r != 1024 + sz) { vr_log("  pagina %08x: no se puede leer\n", (unsigned)t->page); t->page = 0; return; }
    }
    uint64_t t1 = sceKernelGetProcessTimeWide();
    for (int i = 0; i < 256; i++) if (page_ids[i] == t->page && fm_page_used(i)) { uint32_t pc[256]; memcpy(pc, pal, 1024); fm_patch(i, page_buf, t->w, t->h, pc); break; }  /* fuente de MODS */
    memcpy(zone + (uint32_t)k * UNIT, page_buf, sz); memcpy(zpal + k * 1024, pal, 1024); memcpy(zcol[k], pal, 1024); t->slot = k;
    for (uint32_t i = 0; i < n; i++) owner[(uint32_t)k + i] = t;
    npages++; t->used = frame;
    static const uint32_t dummy[64]; glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 8, 8, 0, GL_RGBA, GL_UNSIGNED_BYTE, dummy);  /* para vitaGL; la GPU lee de la zona */
    SceGxmTexture *g = vglGetGxmTexture(GL_TEXTURE_2D);
    sceGxmTextureInitLinear(g, zone + (uint32_t)k * UNIT, SCE_GXM_TEXTURE_FORMAT_P8_ABGR, t->w, t->h, 0); sceGxmTextureSetPalette(g, zpal + k * 1024);
    params(t);
    vr_log("  pagina %08x %ux%u cargada en %u+%u+%u ms (en uso %d, hueco %d; CDRAM libre %u KiB)\n", (unsigned)t->page, (unsigned)t->w, (unsigned)t->h,
           (unsigned)((tr - t0) / 1000), (unsigned)((t1 - tr) / 1000), (unsigned)((sceKernelGetProcessTimeWide() - t1) / 1000), npages, k, (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10));
}

/* --- estado --- */
static gtex *cur_rt, *cur_tex[3];
/* Recorte: en vitaGL cada glScissor o glEnable/glDisable(GL_SCISSOR_TEST), aunque no cambie nada, repinta una mascara de la
   pantalla entera antes del dibujo siguiente (update_scissor_test): 60 us de GPU por dibujo. Solo se llama si cambia. */
static void sci(int on, int x, int y, int w, int h) {
    static int c[5] = {-1};
    if (c[0] == on && (!on || (c[1] == x && c[2] == y && c[3] == w && c[4] == h))) return;
    if (on) { if (c[0] != 1) glEnable(GL_SCISSOR_TEST); glScissor(x, y, w, h); } else glDisable(GL_SCISSOR_TEST);
    c[0] = on; c[1] = x; c[2] = y; c[3] = w; c[4] = h;
}
static void sci_cur(void);
static int vp[4], sc[4], scissor_on, cur_linear, cur_wrap;
static uint32_t blend[8] = {0, 5, 6, 1, 5, 6, 1, 15};
static uint32_t topo = 4;

/* superficies soltadas: el juego las tira y las vuelve a crear iguales; se reutilizan enteras (textura,
   framebuffer y destino de la GPU) en vez de pedir otra vez la memoria */
static struct { unsigned id, fbo; uint32_t w, h; int linear, wrap; } spare[8]; static int nspare;

static void spare_free(void) {
    if (!nspare) return;
    npad = 0;  /* las marcas ya no valen: su memoria va a otra cosa */
    nspare--; glDeleteFramebuffers(1, &spare[nspare].fbo); glDeleteTextures(1, &spare[nspare].id);
}
/* Copiar una superficie entera en otra igual (el juego lo hace en cada imagen: 2 ms de GPU) no copia nada: se apunta (al) y
   quien lea dst lee src. Si luego src se borra entera, se cambian las texturas (al_swap) y listo; si se dibuja encima de
   cualquiera de las dos, se hace la copia de verdad (al_flush). */
static void al_swap(void) {
    gtex *a = al.src, *b = al.dst; unsigned id = a->id, fbo = a->fbo; int l = a->linear, w = a->wrap;
    a->id = b->id; a->fbo = b->fbo; a->linear = b->linear; a->wrap = b->wrap; b->id = id; b->fbo = fbo; b->linear = l; b->wrap = w;
    b->pend = b->known = 0; a->known = 0; al.src = al.dst = NULL;
}
void vr_gfx_tex_free(gtex *t) {
    if (!t) return;
    if (df.n && t == df.rt) df.n = 0; else if (df_uses(t)) df_flush();
    if (al.dst && t == al.src) al_swap();
    if (t == al.dst) al.src = al.dst = NULL;
    if (t == al_old) al_old = NULL;
    if (cur_rt == t) cur_rt = NULL;
    for (int i = 0; i < 3; i++) if (cur_tex[i] == t) cur_tex[i] = NULL;
    if (t->fbo && t->id && nspare < 8) {
        spare[nspare].id = t->id; spare[nspare].fbo = t->fbo; spare[nspare].w = t->w; spare[nspare].h = t->h;
        spare[nspare].linear = t->linear; spare[nspare].wrap = t->wrap; nspare++;
        free(t); return;
    }
    if (t->fbo) { npad = 0; glBindFramebuffer(GL_FRAMEBUFFER, 0); glDeleteFramebuffers(1, &t->fbo); }
    drop(t); free(t);
}
/* SURF_PAD: vitagl.sh deja 32 filas de margen tras cada superficie. Van marcadas para ver si algo escribe ahi
   (pisaba las etiquetas del gestor de memoria de vitaGL y tiraba el juego al empezar una partida). */
static struct { uint8_t *p; uint32_t w, h, n; } pad[32];
static void pad_mark(const gtex *t, void *data) {
    if (npad >= 32 || !data) return;
    pad[npad].w = t->w; pad[npad].h = t->h; pad[npad].n = ((t->w + 7) & ~7u) * 4 * 32; pad[npad].p = (uint8_t *)data + ((t->w + 7) & ~7u) * 4 * t->h;
    memset(pad[npad].p, 0xA5, pad[npad].n); npad++;
}
static void pad_check(void) {
    static int lg;
    for (int i = 0; i < npad && lg < 30; i++) {
        uint32_t bad = 0, last = 0; const uint32_t *q = (const uint32_t *)pad[i].p;
        for (uint32_t k = 0; k < pad[i].n / 4; k++) if (q[k] != 0xA5A5A5A5u) { bad++; last = k; }
        if (bad) { lg++; vr_log("  MARGEN pisado en la superficie %ux%u: %u palabras, hasta la fila %u de mas (valor %08x)\n", (unsigned)pad[i].w, (unsigned)pad[i].h, (unsigned)bad, (unsigned)(last / ((pad[i].w + 7) & ~7u)), (unsigned)q[last]); memset(pad[i].p, 0xA5, pad[i].n); }
    }
}
static int target(gtex *t) {  /* 0 si no se puede dibujar ahi */
    if (!t) return 0;
    if (t->backbuf) { glBindFramebuffer(GL_FRAMEBUFFER, 0); return 1; }
    if (!t->fbo && !t->id)
        for (int i = 0; i < nspare; i++) if (spare[i].w == t->w && spare[i].h == t->h) {
            t->id = spare[i].id; t->fbo = spare[i].fbo; t->linear = spare[i].linear; t->wrap = spare[i].wrap;
            spare[i] = spare[--nspare]; break;
        }
    if (!t->fbo) {
        if (!t->id) {
            if (!vram_fits(4 * (t->w + 8) * t->h + 65536)) { spare_free(); static int m; if (m++ < 20) vr_log("  superficie %ux%u: no cabe\n", (unsigned)t->w, (unsigned)t->h); return 0; }
            glGenTextures(1, &t->id); glBindTexture(GL_TEXTURE_2D, t->id);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t->w, t->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL); params(t);
            pad_mark(t, vglGetTexDataPointer(GL_TEXTURE_2D));
        }
        glGenFramebuffers(1, &t->fbo); glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->id, 0);
        static int n;
        if (n++ < 40) vr_log("  superficie %ux%u en %p: estado %x, CDRAM libre %u KiB\n", (unsigned)t->w, (unsigned)t->h, (glBindTexture(GL_TEXTURE_2D, t->id), vglGetTexDataPointer(GL_TEXTURE_2D)),
                             (unsigned)glCheckFramebufferStatus(GL_FRAMEBUFFER), (unsigned)(vglMemFree(VGL_MEM_VRAM) >> 10));
    }
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    return 1;
}
/* rectangulo de D3D (origen arriba) al de GL: la pantalla va con la y hacia arriba y centrada en 544 */
static int ry(const gtex *t, int y, int h) { return t->backbuf ? SCREEN_H - (SCREEN_H - (int)t->h) / 2 - y - h : y; }

static void sci_cur(void) {  /* el del juego; si abarca todo el destino, ninguno */
    int all = !cur_rt->backbuf && sc[0] <= 0 && sc[1] <= 0 && sc[0] + sc[2] >= (int)cur_rt->w && sc[1] + sc[3] >= (int)cur_rt->h;
    if (scissor_on && !all) sci(1, sc[0], ry(cur_rt, sc[1], sc[3]), sc[2], sc[3]); else sci(0, 0, 0, 0, 0);
}
void vr_gfx_target(gtex *t) { cur_rt = t; }
void vr_gfx_texture(int unit, gtex *t) { if (unit < 3) cur_tex[unit] = t; }
void vr_gfx_viewport(const float *v) { for (int i = 0; i < 4; i++) vp[i] = (int)v[i]; }
void vr_gfx_scissor(const int32_t *r) { sc[0] = r[0]; sc[1] = r[1]; sc[2] = r[2] - r[0]; sc[3] = r[3] - r[1]; }
void vr_gfx_raster(const uint32_t *d) { scissor_on = d[7] != 0; }  /* ScissorEnable */
void vr_gfx_blend(const uint32_t *d) { memcpy(blend, d + 2, 32); }
void vr_gfx_sampler(const uint32_t *d) { cur_linear = (d[0] & 0x14) == 0x14; cur_wrap = d[1] == 1; }
void vr_gfx_topology(uint32_t t) { topo = t; }

/* Los borrados se dejan para cuando se use la superficie: la GPU gastaba 3,5 ms por imagen en borrar las cuatro del humo,
   ya vacias. */
static uint32_t n_noclear;
static void clear_now(gtex *t) {
    t->pend = 0; if (!target(t)) return;
    sci(0, 0, 0, 0, 0); glColorMask(1, 1, 1, 1);
    glViewport(0, ry(t, 0, t->h), t->w, t->h);
    glClearColor(t->pc[0], t->pc[1], t->pc[2], t->pc[3]); glClear(GL_COLOR_BUFFER_BIT);
}
void vr_gfx_clear(gtex *t, const float *c) {
    if (!ready || !t) return;
    if (df.n && t == df.rt) df.n = 0;  /* se borra entera: lo aplazado no se llega a ver */
    if (al.dst && t == al.src) { al_swap(); n_al[1]++; }
    if (t == al.dst) al.src = al.dst = NULL;
    al_over(t);
    int zero = !t->backbuf && c[0] == 0 && c[1] == 0 && c[2] == 0 && c[3] == 0;
    if (zero && t->known && t->box[0] >= t->box[2]) { n_noclear++; return; }  /* ya esta vacia (o a punto) */
    t->known = zero; t->box[0] = t->box[1] = 1e9f; t->box[2] = t->box[3] = -1e9f;
    memcpy(t->pc, c, 16); t->pend = 1;
    if (t->backbuf) clear_now(t);
}
static GLenum factor(uint32_t f) {
    static const GLenum F[12] = {GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                                 GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE};
    return f < 12 ? F[f] : GL_ONE;
}
static GLenum eq(uint32_t o) { return o == 2 ? GL_FUNC_SUBTRACT : o == 3 ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD; }

/* --- shaders del juego (shdrconv.py): se compilan la primera vez que se usan --- */
#define COLOR_REPLACE 0x13dfe30bu   /* shColorReplaceBlendExt: colores de los luchadores */
typedef struct { char name[32]; int off, n, cols, is_int; GLint loc; } guni;
struct gshader { uint32_t hash; int state, skip, nu, ns; guni u[24]; struct { char name[32]; int unit; GLint loc; } s[4]; prog p; };  /* state: 0 sin compilar, 1 bien, -1 no */
static struct gshader gsh[24]; static int ngsh;
/* Version propia del cambio de color sin los efectos especiales (special == 0): el HSV de los colores de
   entrada y salida se calcula una vez en la CPU (ih, oh) y no en cada pixel. oh.w lleva la mezcla. */
static const char FAST_FS[] =
    "precision highp float;\n"
    "uniform sampler2D s; uniform vec4 ih[9]; uniform vec4 oc[9]; uniform vec4 oh[9]; uniform vec4 tl[9];\n"
    "varying vec4 v_vColour; varying vec2 v_vTexcoord;\n"
    "vec3 hsv(vec3 c) { float M = max(c.r, max(c.g, c.b)); float C = M - min(c.r, min(c.g, c.b)); vec3 r = vec3(0.0, 0.0, M);\n"
    "  if (C > 0.0) { float h; if (M == c.b) h = (c.r - c.g) / C + 4.0; else if (M == c.g) h = (c.b - c.r) / C + 2.0; else h = (c.g - c.b) / C;\n"
    "    r.x = fract(h / 6.0); r.y = C / M; } return r; }\n"
    "vec3 rgb(vec3 c) { vec3 k = clamp(abs(fract(vec3(c.x, c.x + 0.6666667, c.x + 0.3333333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);\n"
    "  return c.z * mix(vec3(1.0, 1.0, 1.0), k, c.y); }\n"
    "void main() { vec4 px = texture2D(s, v_vTexcoord); vec4 r = px;\n"
    "  if (px.a > 0.0) { vec4 h = vec4(hsv(px.rgb), px.a);\n"
    "    for (int i = 0; i < 9; i++) { vec4 d = h - ih[i]; d.x = d.x - floor(d.x + 0.5); vec4 e = tl[i] - abs(d);\n"
    "      if (min(min(e.x, e.y), min(e.z, e.w)) >= 0.0) {\n"
    "        vec4 m = vec4(rgb(vec3(fract(oh[i].x + d.x), clamp(oh[i].y + d.y, 0.0, 1.0), clamp(oh[i].z + d.z, 0.0, 1.0))), clamp(oc[i].a + d.a, 0.0, 1.0));\n"
    "        r = mix(oc[i], m, oh[i].w); r.a = min(r.a, px.a); } } }\n"
    "  gl_FragColor = v_vColour * r; }\n";
static prog P_fast; static GLint F_ih, F_oc, F_oh, F_tl; static int fast_state;

static int gprogram(prog *q, const char *name, const char *fs, int pos2) {  /* vertices: las variables que use el fragmento */
    char vs[900]; uint64_t t0 = sceKernelGetProcessTimeWide();
    int tc = strstr(fs, "v_vTexcoord") != NULL, tc2 = strstr(fs, "v_texcoord") != NULL, co = strstr(fs, "v_vColour") != NULL, po = strstr(fs, "v_vPosition") != NULL;
    snprintf(vs, sizeof vs, "attribute vec3 p; attribute vec4 c; attribute vec2 t; uniform mat4 m; uniform float fy;\n%s%s%s%s"
             "void main() { vec4 o = m * vec4(p, 1.0); o.y = o.y * fy; gl_Position = o;%s%s%s%s }\n",
             co ? "varying vec4 v_vColour;\n" : "", tc ? "varying vec2 v_vTexcoord;\n" : "", tc2 ? "varying vec2 v_texcoord;\n" : "",
             !po ? "" : pos2 ? "varying vec2 v_vPosition;\n" : "varying vec3 v_vPosition;\n",
             co ? " v_vColour = c;" : "", tc ? " v_vTexcoord = t;" : "", tc2 ? " v_texcoord = t;" : "", !po ? "" : pos2 ? " v_vPosition = p.xy;" : " v_vPosition = p;");
    GLint a = 0, b = 0, ok = 0; GLuint v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs);
    glGetShaderiv(v, GL_COMPILE_STATUS, &a); glGetShaderiv(f, GL_COMPILE_STATUS, &b);
    if (a && b) {
        q->id = glCreateProgram(); glAttachShader(q->id, v); glAttachShader(q->id, f);
        glBindAttribLocation(q->id, 0, "p"); if (co) glBindAttribLocation(q->id, 1, "c"); if (tc || tc2) glBindAttribLocation(q->id, 2, "t");
        glLinkProgram(q->id); glGetProgramiv(q->id, GL_LINK_STATUS, &ok);
        q->m = glGetUniformLocation(q->id, "m"); q->fy = glGetUniformLocation(q->id, "fy");
        q->use_c = co; q->use_t = tc || tc2;
    }
    vr_log("  shader %s: vertices %d, fragmentos %d, enlace %d, %u ms\n", name, a, b, ok, (unsigned)((sceKernelGetProcessTimeWide() - t0) / 1000));
    return ok ? 1 : -1;
}
static int gsh_read(struct gshader *g, char *b, int max) {  /* deja en b el GLSL y en g las constantes; 0 si no esta */
    char p[64]; snprintf(p, sizeof p, "ux0:data/rivals/shdr/%08x.txt", (unsigned)g->hash);
    SceUID f = sceIoOpen(p, SCE_O_RDONLY, 0); if (f < 0) return 0;
    int n = sceIoRead(f, b, max - 1); sceIoClose(f); if (n <= 0) return 0;
    b[n] = 0; char *q = b; int pos2 = 0; g->nu = g->ns = g->skip = 0;
    while (*q && strncmp(q, "---", 3)) {
        guni *u = &g->u[g->nu]; char ty = 0, d;
        if (*q == 'u' && g->nu < 24 && sscanf(q, "u %31s %d %c %d %d", u->name, &u->off, &ty, &u->cols, &u->n) == 5) { u->is_int = ty == 'i'; g->nu++; }
        else if (*q == 's' && g->ns < 4) { if (sscanf(q, "s %31s %d", g->s[g->ns].name, &g->s[g->ns].unit) == 2) g->ns++; }
        else if (*q == 'x') g->skip = 1;
        else if (*q == 'p' && sscanf(q, "p %c", &d) == 1) pos2 = d == '2';
        q = strchr(q, '\n'); if (!q) return 0;
        q++;
    }
    if (!*q || !(q = strchr(q, '\n'))) return 0;
    memmove(b, q + 1, strlen(q + 1) + 1);
    return 1 + pos2;
}
struct gshader *vr_gfx_shader(const void *dxbc, uint32_t n) {
    uint32_t x = 2166136261u; const uint8_t *b = dxbc;
    for (uint32_t i = 0; i < n; i++) x = (x ^ b[i]) * 16777619u;
    for (int i = 0; i < ngsh; i++) if (gsh[i].hash == x) return &gsh[i];
    if (ngsh >= 24) return NULL;
    char p[64]; snprintf(p, sizeof p, "ux0:data/rivals/shdr/%08x.txt", (unsigned)x);
    SceUID f = sceIoOpen(p, SCE_O_RDONLY, 0);
    vr_log("  shader %08x: %s\n", (unsigned)x, f < 0 ? "sin fuente (se usa el basico)" : "del juego");
    if (f < 0) return NULL;
    sceIoClose(f); gsh[ngsh].hash = x; return &gsh[ngsh++];
}
static void gsh_compile(struct gshader *g) {
    if (g->hash == 0x707a4d4eu) { g->state = -1; return; }  /* shader_yuv (videos, sin usar): vitaGL se cierra al enlazarlo */
    static char b[20000]; int r = gsh_read(g, b, sizeof b); char nm[12]; snprintf(nm, sizeof nm, "%08x", (unsigned)g->hash);
    g->state = r ? gprogram(&g->p, nm, b, r == 2) : -1;
    if (g->state < 0) return;
    for (int i = 0; i < g->nu; i++) g->u[i].loc = glGetUniformLocation(g->p.id, g->u[i].name);
    for (int i = 0; i < g->ns; i++) g->s[i].loc = glGetUniformLocation(g->p.id, g->s[i].name);
}
static void fast_compile(void) {
    fast_state = gprogram(&P_fast, "cambio de color", FAST_FS, 0);
    if (fast_state > 0) { F_ih = glGetUniformLocation(P_fast.id, "ih"); F_oc = glGetUniformLocation(P_fast.id, "oc");
        F_oh = glGetUniformLocation(P_fast.id, "oh"); F_tl = glGetUniformLocation(P_fast.id, "tl"); }
}
/* todos durante la carga: compilar al empezar un combate, con la memoria ya repartida, cerro el juego (07-12) */
static void gsh_compile_all(void) {
    static int done; if (done == ngsh) return;
    uint64_t t = sceKernelGetProcessTimeWide(); int n = 0; done = ngsh;
    if (!fast_state) fast_compile();
    for (int i = 0; i < ngsh; i++) if (!gsh[i].state) { gsh_compile(&gsh[i]); n++; }
    vr_log("shaders preparados: %d en %u ms\n", n, (unsigned)((sceKernelGetProcessTimeWide() - t) / 1000));
}
static void to_hsv(const float *c, float *o) {
    float M = c[0] > c[1] ? c[0] : c[1], m = c[0] < c[1] ? c[0] : c[1], h = 0;
    if (c[2] > M) M = c[2];
    if (c[2] < m) m = c[2];
    float C = M - m;
    if (C > 0) { h = M == c[2] ? (c[0] - c[1]) / C + 4 : M == c[1] ? (c[2] - c[0]) / C + 2 : (c[1] - c[2]) / C; h /= 6; if (h < 0) h += 1; }
    o[0] = h; o[1] = C > 0 ? C / M : 0; o[2] = M; o[3] = c[3];
}
/* Cambio de color de los luchadores sin shader: las paginas tienen 256 colores, asi que se calcula en la CPU la paleta
   ya cambiada, una vez por personaje y pagina, y se dibuja normal. Por pixel era lo que mas gastaba la GPU (hasta 70 ms
   por fotograma). Misma cuenta que FAST_FS. NULL: no hay sitio, que lo haga el shader. */
#define NPAL 128
static uint8_t *pal_get(const gtex *t, const uint8_t *ucb) {
    static uint8_t *mem; static struct { uint32_t key, page, used; } e[NPAL]; uint32_t key = 2166136261u; int k = 0;
    if (!mem) { mem = vglAlloc(NPAL * 1024 + 64, VGL_MEM_VRAM); if (!mem) return NULL; mem = (uint8_t *)(((uintptr_t)mem + 63) & ~63u); }
    for (int i = 0; i < 576; i += 4) { uint32_t v; memcpy(&v, ucb + i, 4); key = (key ^ v) * 16777619u; key ^= key >> 15; }
    for (int i = 0; i < NPAL; i++) { if (e[i].key == key && e[i].page == t->page) { e[i].used = frame; return mem + i * 1024; } if (e[i].used < e[k].used) k = i; }
    if (e[k].used && e[k].used + 4 >= frame) return NULL;
    e[k].key = key; e[k].page = t->page; e[k].used = frame;
    float bl[36], in[36], out[36], tl[36], ih[36], oh[36]; uint32_t np[256];
    memcpy(bl, ucb, 144); memcpy(in, ucb + 144, 144); memcpy(out, ucb + 288, 144); memcpy(tl, ucb + 432, 144);
    for (int i = 0; i < 9; i++) { to_hsv(in + 4 * i, ih + 4 * i); to_hsv(out + 4 * i, oh + 4 * i); }
    for (int c = 0; c < 256; c++) {
        uint32_t v = zcol[t->slot][c]; np[c] = v; if (!(v >> 24)) continue;
        float px[4], h[4], r[4]; int hit = -1; for (int j = 0; j < 4; j++) px[j] = (float)(v >> 8 * j & 255) / 255.0f;
        to_hsv(px, h); float d[4], dd[4];
        for (int i = 0; i < 9; i++) {
            int ok = 1; for (int j = 0; j < 4; j++) { dd[j] = h[j] - ih[4 * i + j]; if (!j) dd[0] -= __builtin_floorf(dd[0] + 0.5f); if (!(__builtin_fabsf(dd[j]) <= tl[4 * i + j] + 0.001f)) { ok = 0; break; } }
            if (ok) { hit = i; memcpy(d, dd, 16); }  /* manda el ultimo que coincide */
        }
        if (hit < 0) continue;
        float H = oh[4 * hit] + d[0], S = oh[4 * hit + 1] + d[1], V = oh[4 * hit + 2] + d[2], A = out[4 * hit + 3] + d[3]; H -= __builtin_floorf(H);
        S = S < 0 ? 0 : S > 1 ? 1 : S; V = V < 0 ? 0 : V > 1 ? 1 : V; r[3] = A < 0 ? 0 : A > 1 ? 1 : A;
        for (int j = 0; j < 3; j++) { float q = H + (j == 1 ? 0.6666667f : j == 2 ? 0.3333333f : 0); q = __builtin_fabsf((q - __builtin_floorf(q)) * 6 - 3) - 1; q = q < 0 ? 0 : q > 1 ? 1 : q; r[j] = V * (1 + (q - 1) * S); }
        np[c] = 0; for (int j = 0; j < 4; j++) {
            float o = out[4 * hit + j], q = o + (r[j] - o) * bl[4 * hit]; if (j == 3 && q > px[3]) q = px[3];
            q = q < 0 ? 0 : q > 1 ? 1 : q; np[c] |= (uint32_t)(q * 255.0f + 0.5f) << 8 * j;
        }
    }
    memcpy(mem + k * 1024, np, 1024);
    static uint32_t n; if (++n % 64 == 1) vr_log("  paletas de personaje calculadas: %u\n", (unsigned)n);
    return mem + k * 1024;
}
/* Superficies borradas a transparente: se apunta donde se dibuja y, al copiarlas, solo se copia ese trozo (las cuatro del
   humo y el polvo ocupan la pantalla entera con casi nada dentro). */
static void box_add(gtex *t, const gdraw *d) {
    if (!t->known) return;
    if (d->count > 600) { t->box[0] = t->box[1] = -1e9f; t->box[2] = t->box[3] = 1e9f; return; }
    const float *m = d->mvp;
    for (uint32_t i = 0; i < d->count; i++) {
        float p[3]; memcpy(p, d->verts + i * d->stride + d->o_pos, 12);
        float x = (p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12] + 1) * 0.5f * (float)vp[2] + (float)vp[0], y = (1 - p[0] * m[1] - p[1] * m[5] - p[2] * m[9] - m[13]) * 0.5f * (float)vp[3] + (float)vp[1];
        if (x - 2 < t->box[0]) t->box[0] = x - 2;
        if (y - 2 < t->box[1]) t->box[1] = y - 2;
        if (x + 2 > t->box[2]) t->box[2] = x + 2;
        if (y + 2 > t->box[3]) t->box[3] = y + 2;
    }
}
static int box_crop(gdraw *d, const gtex *t) {  /* 1: no hay nada que copiar */
    static uint8_t b[6 * 64] __attribute__((aligned(8))); float q[2][2], z[2][2]; int lo[2] = {0, 0}, hi[2] = {0, 0}; const uint32_t st = d->stride;
    if (!t->known || d->sh || !blend[0] || blend[1] != 5 || (blend[2] != 6 && blend[2] != 2) || (blend[5] != 6 && blend[5] != 2) || blend[3] != 1 || cur_wrap || topo != 4 || d->o_tex < 0) return 0;
    if (t->box[0] >= t->box[2]) return 1;
    if (d->count != 6 || st > 64) return 0;
    memcpy(b, d->verts, 6 * st);
#define VP(i, a) (*(float *)(b + (i) * st + d->o_pos + 4 * (a)))
#define VT(i, a) (*(float *)(b + (i) * st + d->o_tex + 4 * (a)))
    for (int a = 0; a < 2; a++) {
        for (int i = 1; i < 6; i++) { if (VT(i, a) < VT(lo[a], a)) lo[a] = i; if (VT(i, a) > VT(hi[a], a)) hi[a] = i; }
        z[a][0] = VT(lo[a], a); z[a][1] = VT(hi[a], a); q[a][0] = VP(lo[a], a); q[a][1] = VP(hi[a], a);
        if (!(z[a][0] < z[a][1])) return 0;
        for (int i = 0; i < 6; i++) if (!((VT(i, a) == z[a][0] && VP(i, a) == q[a][0]) || (VT(i, a) == z[a][1] && VP(i, a) == q[a][1]))) return 0;  /* girado: entero */
    }
    for (int a = 0; a < 2; a++) {
        float n = (float)(a ? t->h : t->w), u0 = __builtin_floorf(t->box[a]) / n, u1 = __builtin_ceilf(t->box[a + 2]) / n, k = (q[a][1] - q[a][0]) / (z[a][1] - z[a][0]);
        if (u0 < z[a][0]) u0 = z[a][0];
        if (u1 > z[a][1]) u1 = z[a][1];
        if (u0 >= u1) return 1;
        for (int i = 0; i < 6; i++) { int up = VT(i, a) == z[a][1]; float u = up ? u1 : u0; if (u != (up ? z[a][1] : z[a][0])) { VP(i, a) = q[a][0] + (u - z[a][0]) * k; VT(i, a) = u; } }
    }
    d->verts = b; return 0;
}
/* prepara el programa del juego; NULL: usar el basico; *skip: no dibujar */
static const prog *gsh_use(const gdraw *d, int *skip) {
    struct gshader *g = d->sh; int special = 1;
    if (g->hash == COLOR_REPLACE && d->ucb && d->ucb_size >= 720) memcpy(&special, d->ucb + 688, 4);
    if (g->hash == COLOR_REPLACE && d->ucb && d->ucb_size >= 720 && (!special || g->state < 0)) {
        if (!fast_state) fast_compile();
        if (fast_state < 0) return NULL;
        float bl[36], in[36], out[36], tl[36], ih[36], oh[36];
        memcpy(bl, d->ucb, 144); memcpy(in, d->ucb + 144, 144); memcpy(out, d->ucb + 288, 144); memcpy(tl, d->ucb + 432, 144);
        for (int i = 0; i < 9; i++) { to_hsv(in + 4 * i, ih + 4 * i); to_hsv(out + 4 * i, oh + 4 * i); oh[4 * i + 3] = bl[4 * i]; }
        for (int i = 0; i < 36; i++) tl[i] += 0.001f;  /* margen: la CPU y la GPU redondean distinto */
        glUseProgram(P_fast.id);
        glUniform4fv(F_ih, 9, ih); glUniform4fv(F_oc, 9, out); glUniform4fv(F_oh, 9, oh); glUniform4fv(F_tl, 9, tl);
        return &P_fast;
    }
    if (!g->state) gsh_compile(g);
    if (g->state < 0) { *skip = g->skip; return NULL; }
    glUseProgram(g->p.id);
    for (int i = 0; i < g->nu; i++) {
        const guni *u = &g->u[i]; float v[36]; int32_t k;
        if (u->loc == -1 || !d->ucb || u->n > 9 || (uint32_t)(u->off + 16 * u->n) > d->ucb_size) continue;
        if (u->is_int) { memcpy(&k, d->ucb + u->off, 4); glUniform1i(u->loc, k); continue; }
        for (int e = 0; e < u->n; e++) memcpy(v + e * u->cols, d->ucb + u->off + 16 * e, 4 * (size_t)u->cols);  /* en D3D cada elemento ocupa 16 bytes */
        if (u->cols == 1) glUniform1fv(u->loc, u->n, v); else if (u->cols == 2) glUniform2fv(u->loc, u->n, v);
        else if (u->cols == 3) glUniform3fv(u->loc, u->n, v); else glUniform4fv(u->loc, u->n, v);
    }
    for (int i = 0; i < g->ns; i++) if (g->s[i].unit < 3) {
        int k = g->s[i].unit;
        if (k) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_2D, cur_tex[k] && cur_tex[k]->id ? cur_tex[k]->id : white); glActiveTexture(GL_TEXTURE0); }
        if (g->s[i].loc != -1) glUniform1i(g->s[i].loc, k);
    }
    return &g->p;
}

static uint32_t n_draw, n_skip;
#ifdef RELLENO
__attribute__((used, noinline)) void relleno(void) { __asm__ volatile(".rept 1500\n nop\n .endr"); }
#endif
#ifdef GFX_EXP  /* experimento (EXP=1 build.sh): cada periodo del medidor quita algo, para ver que gasta la GPU */
int vr_exp, vr_list; static int xs_clip, xs_noblend; static const char *const EXP[] = {"normal", "sin cuadros pequenos", "cuadros pequenos sin area", "cuadros pequenos sin textura", "cuadros pequenos sin mezcla", "textos sin area", "todo sin area"};
const char *vr_exp_name(void) { return EXP[vr_exp % 7]; }
static int exp_skip(gdraw *d, const gtex *t) {
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, area = 0, px[3] = {0}, py[3] = {0};
    for (uint32_t i = 0; i < d->count; i++) {
        float p[3]; memcpy(p, d->verts + i * d->stride + d->o_pos, 12); const float *m = d->mvp;
        float x = (p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12]) * 0.5f * vp[2], y = (p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13]) * 0.5f * vp[3];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
        px[i % 3] = x; py[i % 3] = y;
        if (i % 3 == 2) { float a = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]); area += (a < 0 ? -a : a) / 2; }
    }
    if (vr_list) vr_log("    en %ux%u%s: %u vertices, area %u px, caja %dx%d, textura %ux%u%s, shader %08x, mezcla %u (%u,%u), alfa %d%s", cur_rt ? (unsigned)cur_rt->w : 0, cur_rt ? (unsigned)cur_rt->h : 0,
        cur_rt && cur_rt->backbuf ? " (pantalla)" : "", (unsigned)d->count, (unsigned)area, (int)(x1 - x0), (int)(y1 - y0), t ? (unsigned)t->w : 0, t ? (unsigned)t->h : 0, t && t->fbo ? " (superficie)" : "",
        d->sh ? (unsigned)d->sh->hash : 0, (unsigned)blend[0], (unsigned)blend[1], (unsigned)blend[2], d->atest, "\n");
    int small = d->count <= 100 && area < 100000; xs_clip = xs_noblend = 0;
    switch (vr_exp % 7) {
    case 1: return small;
    case 2: xs_clip = small; return 0;
    case 3: return small ? 2 : 0;
    case 4: xs_noblend = small; return 0;
    case 5: xs_clip = d->count > 100; return 0;
    case 6: xs_clip = 1; return 0;
    }
    return 0;
}
#endif
/* Triangulos con alfa 0 en sus tres vertices: con mezcla SRC_ALPHA no se ven, pero la GPU los pinta. En Practica,
   un aviso ya desvanecido seguia costando ~20 ms (1066 letras, 8,9 millones de pixeles). 1: no queda nada. */
static int drop_invisible(gdraw *d) {
    static uint8_t *buf; enum { MAX = 200000 };
    if (!blend[0] || blend[1] != 5 || (blend[2] != 6 && blend[2] != 2) || topo != 4 || d->sh || d->o_col < 0) return 0;
    const uint8_t *c = d->verts + d->o_col + 3; uint32_t n = d->count / 3, st = d->stride, bad = 0;
    for (uint32_t i = 0; i < n; i++, c += 3 * st) bad += !(c[0] | c[st] | c[2 * st]);
    if (!bad) return 0;
    if (bad == n) return 1;
    if (bad < 40 || (n - bad) * 3 * st > MAX || (!buf && !(buf = malloc(MAX)))) return 0;
    uint8_t *o = buf; c = d->verts + d->o_col + 3;
    for (uint32_t i = 0; i < n; i++, c += 3 * st) if (c[0] | c[st] | c[2 * st]) { memcpy(o, d->verts + i * 3 * st, 3 * st); o += 3 * st; }
    d->verts = buf; d->count = (n - bad) * 3;
    return 0;
}
/* Textos con contorno: el juego pinta cada letra hasta 80 veces en su sitio, y en el menu local eso eran 17 pantallas de
   pixeles por imagen (47 ms de GPU). Si el mismo dibujo se repite 3 imagenes, se pinta una vez en un trozo de una superficie
   propia (color ya multiplicado por alfa, misma mezcla) y se copia ese trozo. Uno nuevo por imagen como mucho: cada cambio de
   destino parte la escena. 1: dibujado. */
#define TC_W 1024
#define TC_H 512
static uint32_t tc_hash(uint32_t h, const void *p, uint32_t n) { const uint8_t *b = p; for (; n >= 4; n -= 4, b += 4) { uint32_t v; memcpy(&v, b, 4); h = (h ^ v) * 16777619u; h ^= h >> 15; } return h; }
static void tc_quad(GLuint tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, float a, float fy) {
    static const float ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float v[4][9] = {{x0, y0, 0, a, a, a, a, u0, v0}, {x1, y0, 0, a, a, a, a, u1, v0}, {x0, y1, 0, a, a, a, a, u0, v1}, {x1, y1, 0, a, a, a, a, u1, v1}};
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); glUseProgram(P_plain.id);
    glUniformMatrix4fv(P_plain.m, 1, GL_FALSE, ID); glUniform1f(P_plain.fy, fy); glUniform1i(P_plain.s, 0);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, v[0]); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 36, v[0] + 3);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 36, v[0] + 7); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
uint32_t vr_tc_n[2];  /* copias y textos guardados */
static void draw_gl(const gdraw *d, gtex *t, uint8_t *np);
static int text_cache(const gdraw *d, gtex *t) {
    static struct { uint32_t key, last, seen; int16_t x, y, w, h, bx, by; } e[48]; static gtex *at; static int px, py, ph, off; static uint32_t made, wiped;
    if (off || d->count < 360 || topo != 4 || d->sh || d->atest || d->fog || !t || !t->page || d->o_col < 0 || d->o_tex < 0 || cur_rt->backbuf || cur_wrap) return 0;
    if (!blend[0] || blend[1] != 5 || blend[2] != 6 || blend[3] != 1 || blend[6] != 1 || (blend[4] != 2 && blend[4] != 5) || blend[5] != 6 || (blend[7] & 15) != 15) return 0;
    const float *m = d->mvp; if (m[3] != 0 || m[7] != 0 || m[15] != 1 || vp[2] <= 0 || vp[3] <= 0) return 0;
    uint32_t key = tc_hash(2166136261u ^ t->page, d->verts, d->count * d->stride); int k = -1, old = 0;
    key = tc_hash(key, m, 64); key = tc_hash(key, vp, sizeof vp); key ^= (uint32_t)cur_linear + d->count * 2u;
    for (int i = 0; i < 48; i++) { if (e[i].key == key && e[i].seen) { k = i; break; } if (e[i].last < e[old].last) old = i; }
    if (k < 0) { memset(&e[old], 0, sizeof e[old]); e[old].key = key; e[old].seen = 1; e[old].last = frame; return 0; }
    if (e[k].seen == 0xFFFF) { e[k].last = frame; return 0; }  /* no merece la pena */
    if (!e[k].w) {
        if (e[k].last != frame) e[k].seen = e[k].last + 1 == frame ? e[k].seen + 1 : 1;
        e[k].last = frame;
        if (e[k].seen < 3 || made == frame) return 0;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, area = 0, X[3], Y[3]; int solid = 1;
        for (uint32_t i = 0; i < d->count; i++) {
            const uint8_t *b = d->verts + i * d->stride; float p[3]; memcpy(p, b + d->o_pos, 12); solid &= b[d->o_col + 3] == 255;
            float x = (p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12] + 1) * 0.5f * (float)vp[2] + (float)vp[0], y = (1 - p[0] * m[1] - p[1] * m[5] - p[2] * m[9] - m[13]) * 0.5f * (float)vp[3] + (float)vp[1];
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            X[i % 3] = x; Y[i % 3] = y;
            if (i % 3 == 2) area += __builtin_fabsf((X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0])) / 2;
        }
        int bx = (int)__builtin_floorf(x0) - 1, by = (int)__builtin_floorf(y0) - 1, w = (int)__builtin_ceilf(x1) + 1 - bx, h = (int)__builtin_ceilf(y1) + 1 - by;  /* w, h: lo que se copia; en la superficie, con 2 puntos vacios alrededor (al copiar se colaba la columna del vecino) */
        if (area < 60000 || w + 4 > TC_W || h > TC_H / 2 || area < 4.0f * (float)w * (float)h || (blend[4] == 5 && !solid)) { e[k].seen = 0xFFFF; return 0; }
        if (!at) at = vr_gfx_tex_new(TC_W, TC_H, 28, 0x28, 0);
        if (px + w + 4 > TC_W) { px = 0; py += ph; ph = 0; }
        if (py + h + 4 > TC_H) {  /* lleno: se empieza de nuevo, como mucho cada 2 segundos */
            if (frame - wiped < 120) return 0;
            wiped = frame; px = py = ph = 0; for (int i = 0; i < 48; i++) if (i != k) memset(&e[i], 0, sizeof e[i]);
        }
        at->pend = 0; if (!target(at)) { off = 1; target(cur_rt); vr_log("textos guardados: sin sitio\n"); return 0; }
        gtex *rt = cur_rt; int v0[4], s0 = scissor_on, sc0[4]; uint32_t b0[8];
        memcpy(v0, vp, sizeof v0); memcpy(sc0, sc, sizeof sc0); memcpy(b0, blend, sizeof b0);
        sci(0, 0, 0, 0, 0); glDisable(GL_BLEND); glColorMask(1, 1, 1, 1); glViewport(px, py, w + 4, h + 4); tc_quad(white, -1, 1, 1, -1, 0, 0, 1, 1, 0, -1);
        cur_rt = at; vp[0] += px + 2 - bx; vp[1] += py + 2 - by; scissor_on = 1; sc[0] = px + 2; sc[1] = py + 2; sc[2] = w; sc[3] = h; blend[4] = 2;
        draw_gl(d, t, NULL);
        cur_rt = rt; memcpy(vp, v0, sizeof v0); memcpy(sc, sc0, sizeof sc0); scissor_on = s0; memcpy(blend, b0, sizeof b0);
        target(cur_rt); e[k].x = px + 2; e[k].y = py + 2; e[k].w = w; e[k].h = h; e[k].bx = bx; e[k].by = by; px += w + 4; if (h + 4 > ph) ph = h + 4;
        made = frame; if (vr_tc_n[1]++ < 30) vr_log("  texto guardado: %u vertices, %dx%d, repinta %d pantallas/100\n", (unsigned)d->count, w, h, (int)(area / 5184));
    }
    e[k].last = frame; vr_tc_n[0]++; at->used = frame;
    sci_cur();
    glViewport(0, 0, cur_rt->w, cur_rt->h); glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); glColorMask(1, 1, 1, 1);
    float W = 2.0f / (float)cur_rt->w, H = 2.0f / (float)cur_rt->h;
    tc_quad(at->id, (float)e[k].bx * W - 1, 1 - (float)e[k].by * H, (float)(e[k].bx + e[k].w) * W - 1, 1 - (float)(e[k].by + e[k].h) * H,
            (float)e[k].x / TC_W, (float)e[k].y / TC_H, (float)(e[k].x + e[k].w) / TC_W, (float)(e[k].y + e[k].h) / TC_H, 1, -1);
    return 1;
}
static void al_flush(void) {
    gtex *a = al.src, *b = al.dst; al.src = al.dst = NULL; b->pend = b->known = 0;
    if (!target(b)) return;
    sci(0, 0, 0, 0, 0); glDisable(GL_BLEND); glColorMask(1, 1, 1, 1); glViewport(0, 0, b->w, b->h); tc_quad(a->id, -1, 1, 1, -1, 0, 0, 1, 1, 1, -1);
}
static int full_copy(const gdraw *d, const gtex *t) {
#ifdef GFX_EXP
    if (t && t->fbo && !t->backbuf && cur_rt && !cur_rt->backbuf && t->w == 960 && cur_rt->w == 960 && d->count == 6) {
        static int k; if (k++ % 3000 == 0) { const float *v = (const float *)(d->verts + d->o_pos), *u = (const float *)(d->verts + d->o_tex), *m = d->mvp;
            vr_log("  copia? mezcla %u mascara %u recorte %d (%d,%d %dx%d) sh %d niebla %d alfa %d topo %u fmt %u/%u vp %d,%d %dx%d v0 %f,%f uv %f,%f col %08x m %f %f %f %f %f %f\n", (unsigned)blend[0], (unsigned)blend[7], scissor_on, sc[0], sc[1], sc[2], sc[3], d->sh != NULL, d->fog, d->atest,
                (unsigned)topo, (unsigned)t->fmt, (unsigned)cur_rt->fmt, vp[0], vp[1], vp[2], vp[3], (double)v[0], (double)v[1], (double)u[0], (double)u[1], d->o_col >= 0 ? (unsigned)*(const uint32_t *)(d->verts + d->o_col) : 0, (double)m[0], (double)m[5], (double)m[12], (double)m[13], (double)m[3], (double)m[15]); }
    }
#endif  /* 1: el dibujo es t tal cual sobre toda cur_rt */
    if (blend[0] || (blend[7] & 15) != 15 || (scissor_on && (sc[0] > 0 || sc[1] > 0 || sc[0] + sc[2] < (int)cur_rt->w || sc[1] + sc[3] < (int)cur_rt->h)) || d->sh || d->fog || d->atest || d->o_tex < 0 || !((topo == 4 && d->count == 6) || (topo == 5 && d->count == 4))) return 0;
    if (!t || !t->fbo || t->backbuf || t == cur_rt || cur_rt->backbuf || t->w != cur_rt->w || t->h != cur_rt->h || t->fmt != cur_rt->fmt || vp[0] || vp[1] || vp[2] != (int)t->w || vp[3] != (int)t->h) return 0;
    const float *m = d->mvp; float X[6], Y[6], area = 0; int n = (int)d->count;
    if (m[3] != 0 || m[7] != 0 || m[15] != 1) return 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *v = d->verts + i * d->stride; float p[3], q[2]; uint32_t c = 0xFFFFFFFFu; memcpy(p, v + d->o_pos, 12); memcpy(q, v + d->o_tex, 8);
        if (d->o_col >= 0) memcpy(&c, v + d->o_col, 4);
        float x = X[i] = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], y = Y[i] = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
        if (c != 0xFFFFFFFFu || __builtin_fabsf(__builtin_fabsf(x) - 1) > 1e-4f || __builtin_fabsf(__builtin_fabsf(y) - 1) > 1e-4f || __builtin_fabsf(q[0] - (x + 1) * 0.5f) > 1e-4f || __builtin_fabsf(q[1] - (1 - y) * 0.5f) > 1e-4f) return 0;
    }
    for (int i = 0; i + 2 < n; i += topo == 4 ? 3 : 1) area += __builtin_fabsf((X[i + 1] - X[i]) * (Y[i + 2] - Y[i]) - (X[i + 2] - X[i]) * (Y[i + 1] - Y[i]));
    return area > 7.99f;  /* cada triangulo, el doble de su area: 4 + 4 */
}
static void draw_now(const gdraw *d);
static void df_flush(void) {
    int n = df.n, v0[4], s0[4], so = scissor_on, li = cur_linear, wr = cur_wrap; uint32_t b0[8], tp = topo; gtex *rt = cur_rt, *t0 = cur_tex[0];
    if (!n) return;
    memcpy(v0, vp, sizeof v0); memcpy(s0, sc, sizeof s0); memcpy(b0, blend, sizeof b0); df.n = 0; cur_rt = df.rt;
    for (int i = 0; i < n; i++) {
        cur_tex[0] = df.q[i].t; memcpy(vp, df.q[i].vp, sizeof vp); memcpy(sc, df.q[i].sc, sizeof sc); memcpy(blend, df.q[i].bl, sizeof blend);
        scissor_on = df.q[i].so; cur_linear = df.q[i].lin; cur_wrap = df.q[i].wrap; topo = df.q[i].topo; draw_now(&df.q[i].d);
    }
    memcpy(vp, v0, sizeof v0); memcpy(sc, s0, sizeof s0); memcpy(blend, b0, sizeof b0); scissor_on = so; cur_linear = li; cur_wrap = wr; topo = tp; cur_rt = rt; cur_tex[0] = t0;
}
static int df_add(const gdraw *d) {
    uint32_t sz = (d->count * d->stride + 15) & ~15u; gtex *t = d->textured ? cur_tex[0] : NULL;
    if (df.n >= DF_N || d->sh || (d->textured && (!t || !t->page)) || (df.n ? df.used : 0) + sz > DF_MEM) return 0;
    if (!df.mem && !(df.mem = malloc(DF_MEM))) return 0;
    if (!df.n) { df.used = 0; df.rt = cur_rt; }
    int i = df.n++; uint8_t *v = df.mem + df.used; df.used += sz; n_df++;
    memcpy(v, d->verts, d->count * d->stride); memcpy(df.q[i].m, d->mvp, 64); if (d->wv) memcpy(df.q[i].m + 16, d->wv, 64);
    df.q[i].d = *d; df.q[i].d.verts = v; df.q[i].d.mvp = df.q[i].m; df.q[i].d.wv = d->wv ? df.q[i].m + 16 : NULL; df.q[i].d.ucb = NULL; df.q[i].d.ucb_size = 0;
    df.q[i].t = t; memcpy(df.q[i].vp, vp, sizeof vp); memcpy(df.q[i].sc, sc, sizeof sc); memcpy(df.q[i].bl, blend, sizeof blend);
    df.q[i].so = scissor_on; df.q[i].lin = cur_linear; df.q[i].wrap = cur_wrap; df.q[i].topo = topo; return 1;
}
void vr_gfx_draw(const gdraw *d) {
    if (!ready) return;
    if (!d->count || !d->verts || topo < 1 || topo > 5 || !d->mvp) { n_skip++; return; }
    if (df.n) {
        if (cur_rt == df.rt) { if (df_add(d)) return; df_flush(); }
        else if ((d->textured && cur_tex[0] == df.rt) || (d->sh && (cur_tex[1] == df.rt || cur_tex[2] == df.rt))) df_flush();
    } else if (cur_rt && !cur_rt->backbuf && cur_rt->pend && df_add(d)) return;
    draw_now(d);
}
static void draw_now(const gdraw *d) {
    gdraw vis = *d; d = &vis;
    if (drop_invisible(&vis)) return;
    gtex *t = d->textured ? cur_tex[0] : NULL;
    if (al_old) { for (int i = 0; i < (d->sh ? 3 : 1); i++) if (cur_tex[i] && (i || t)) al_read(cur_tex[i]); if (cur_rt == al_old) { if (full_copy(d, t)) al_over(cur_rt); else al_read(cur_rt); } }
    if (al.dst) {
        if (t == al.dst && cur_rt != al.src) t = al.src;
        if (cur_rt == al.src) {
            if (t == al.dst || (d->sh && (cur_tex[1] == al.dst || cur_tex[2] == al.dst))) { al_ok = -600; al_flush(); }
            else if (al_old) al_flush();  /* de una en una */
            else { al_old = al.dst; al_bad = al_ok >= 30; if (al_bad) { al.src = al.dst = NULL; al_old->known = 0; n_al[1]++; } else al_flush(); }
        }
        else if ((d->sh && (cur_tex[1] == al.dst || cur_tex[2] == al.dst)) || (cur_rt == al.dst && !full_copy(d, t))) { al_flush(); t = d->textured ? cur_tex[0] : NULL; }
    }
    if (d->sh) for (int i = 1; i < 3; i++) if (cur_tex[i]) { cur_tex[i]->used = frame; if (!cur_tex[i]->id && cur_tex[i]->page) page_load(cur_tex[i]); }
    if (t && !t->id && t->page) page_load(t);
    if (t && t->pend && !t->id) clear_now(t);
    if (d->textured && (!t || !t->id)) { n_skip++; return; }
    uint8_t *np = NULL; extern int vr_opt_fx(void);
    if (d->sh && d->sh->hash == COLOR_REPLACE && t && t->page && d->ucb && d->ucb_size >= 720) {
        int special; memcpy(&special, d->ucb + 688, 4);
        if ((!special || d->sh->state < 0 || vr_opt_fx()) && (np = pal_get(t, d->ucb))) { vis.sh = NULL; vis.atest = vis.fog = 0; }
    }
    if (d->atest && d->aref < 0.002f && blend[0] && blend[1] == 5 && (blend[2] == 6 || blend[2] == 2) && (blend[5] == 6 || blend[5] == 2)) vis.atest = 0;  /* con alfa 0 la mezcla ya no cambia nada */
    if (t && box_crop(&vis, t)) return;
    for (int i = 0; i < 3; i++) if (cur_tex[i] && cur_tex[i] != cur_rt && (i ? d->sh != NULL : t != NULL)) {
        if (cur_tex[i]->pend) clear_now(cur_tex[i]);
    }
    if (cur_rt && full_copy(d, t)) { if (al.dst && al.dst != cur_rt) al_flush(); al.src = t; al.dst = cur_rt; cur_rt->pend = cur_rt->known = 0; t->used = frame; n_al[0]++; n_draw++; return; }
    if (cur_rt && cur_rt->pend) clear_now(cur_rt);
    if (!target(cur_rt)) { n_skip++; return; }
    box_add(cur_rt, d);
#ifdef GFX_EXP
    gdraw dx = *d; d = &dx;
    xs_clip = xs_noblend = 0;
    { int k = vr_list || vr_exp % 7 ? exp_skip(&dx, t) : 0; if (k == 1) { n_skip++; return; } if (k == 2) { t = NULL; np = NULL; } }
#endif
    if (!np && text_cache(d, t)) { n_draw++; return; }
    draw_gl(d, t, np);
}
static void draw_gl(const gdraw *d, gtex *t, uint8_t *np) {
    static const GLenum T[6] = {0, GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP};
    glViewport(vp[0], ry(cur_rt, vp[1], vp[3]), vp[2], vp[3]);
    sci_cur();
    if (blend[0]) {
        glEnable(GL_BLEND); glBlendFuncSeparate(factor(blend[1]), factor(blend[2]), factor(blend[4]), factor(blend[5]));
        glBlendEquationSeparate(eq(blend[3]), eq(blend[6]));
    } else glDisable(GL_BLEND);
#ifdef GFX_EXP
    if (xs_clip) sci(1, 0, 0, 8, 8);
    if (xs_noblend) glDisable(GL_BLEND);
#endif
    glColorMask(blend[7] & 1, (blend[7] >> 1) & 1, (blend[7] >> 2) & 1, (blend[7] >> 3) & 1);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t ? t->id : white);
    if (t) {
        t->used = frame;
        if (t->linear != cur_linear) { GLint f = cur_linear ? GL_LINEAR : GL_NEAREST; t->linear = cur_linear;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f); }
        if (t->wrap != cur_wrap) { GLint f = cur_wrap ? GL_REPEAT : GL_CLAMP_TO_EDGE; t->wrap = cur_wrap;
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, f); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, f); }
    }
    int skip = 0; const prog *g = d->sh ? gsh_use(d, &skip) : NULL;
    if (skip) { n_skip++; return; }
    const prog *q = g ? g : d->fog ? (d->atest ? &P_ftest : &P_fog) : d->atest ? &P_test : &P_plain;
    if (!g) glUseProgram(q->id);
    glUniformMatrix4fv(q->m, 1, GL_FALSE, d->mvp);
    if (!g && d->fog) glUniform4f(q->wz, d->wv ? d->wv[2] : 0, d->wv ? d->wv[6] : 0, d->wv ? d->wv[10] : 0, d->wv ? d->wv[14] : 0);
    if (!g && d->fog) glUniform2f(q->fg, d->fog_start, d->fog_rcp);
    glUniform1f(q->fy, cur_rt->backbuf ? 1.0f : -1.0f);
    if (!g) glUniform1i(q->s, 0);
    if (!g && d->fog) glUniform4f(q->fc, d->fog_col[0], d->fog_col[1], d->fog_col[2], d->fog ? 1.0f : 0.0f);
    if (!g && d->atest) glUniform1f(q->ar, d->aref);
    int use_c = !g || g->use_c, use_t = !g || g->use_t;
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, d->stride, d->verts + d->o_pos);
    if (!use_c) glDisableVertexAttribArray(1);
    else if (d->o_col >= 0) { glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, d->stride, d->verts + d->o_col); }
    else { glDisableVertexAttribArray(1); glVertexAttrib4f(1, 1, 1, 1, 1); }
    if (!use_t) glDisableVertexAttribArray(2);
    else if (d->o_tex >= 0) { glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, d->stride, d->verts + d->o_tex); }
    else { glDisableVertexAttribArray(2); glVertexAttrib2f(2, 0, 0); }
    if (np) { glBindTexture(GL_TEXTURE_2D, t->id); sceGxmTextureSetPalette(vglGetGxmTexture(GL_TEXTURE_2D), np); }
    glDrawArrays(T[topo], 0, d->count);
    if (np) sceGxmTextureSetPalette(vglGetGxmTexture(GL_TEXTURE_2D), zpal + t->slot * 1024);
    n_draw++;
}

static const uint8_t FONT[59][5] = {{0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5F, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7F, 0x14, 0x7F, 0x14}, {0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62}, {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00}, {0x00, 0x1C, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1C, 0x00}, {0x14, 0x08, 0x3E, 0x08, 0x14}, {0x08, 0x08, 0x3E, 0x08, 0x08}, {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02}, {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4B, 0x31}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1E}, {0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00}, {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14}, {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06}, {0x32, 0x49, 0x79, 0x41, 0x3E}, {0x7E, 0x11, 0x11, 0x11, 0x7E}, {0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22}, {0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41}, {0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A}, {0x7F, 0x08, 0x08, 0x08, 0x7F}, {0x00, 0x41, 0x7F, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41}, {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x04, 0x08, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E}, {0x7F, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7F, 0x01, 0x01}, {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F}, {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}};
/* rectangulo de pantalla (en puntos) con la textura t; l: brillo */
static void ui_quad(GLuint t, float x, float y, float w, float h, float l) {
    static const float ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float v[4][9], x0 = -1 + 2 * x / 960.f, x1 = x0 + 2 * w / 960.f, y0 = 1 - 2 * y / SCREEN_H, y1 = y0 - 2 * h / SCREEN_H;
    for (int k = 0; k < 4; k++) { float q[9] = {k & 1 ? x1 : x0, k & 2 ? y1 : y0, 0, l, l, l, 1, (float)(k & 1), (float)(k >> 1)}; memcpy(v[k], q, sizeof q); }
    glViewport(0, 0, 960, SCREEN_H); sci(0, 0, 0, 0, 0); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glBlendEquation(GL_FUNC_ADD); glColorMask(1, 1, 1, 1);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); glUseProgram(P_plain.id);
    glUniformMatrix4fv(P_plain.m, 1, GL_FALSE, ID); glUniform1f(P_plain.fy, 1); glUniform1i(P_plain.s, 0);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, v[0]); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 36, v[0] + 3);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 36, v[0] + 7); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static GLuint ui_tex(int w, int h, const void *px) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); return t;
}
/* menu MODS (port_opts.c, mods_ui.c): el juego esta parado; la ultima imagen se guarda al abrirlo y se repite al 55 % debajo del panel */
static void mods_draw(void) {
    extern uint32_t *vr_mods_px; extern volatile int vr_mods_open, vr_mods_ver, vr_mods_up; static GLuint shot, panel;
    if (!vr_mods_open) { if (shot) { glDeleteTextures(1, &shot); glDeleteTextures(1, &panel); shot = panel = 0; } return; }
    if (!shot) {
        uint8_t *b = malloc(960 * SCREEN_H * 4);
        if (b) { glReadPixels(0, 0, 960, SCREEN_H, GL_RGBA, GL_UNSIGNED_BYTE, b); for (int i = 3; i < 960 * SCREEN_H * 4; i += 4) b[i] = 255; }
        shot = ui_tex(960, SCREEN_H, b); free(b);
    }
    int ver = vr_mods_ver;
    if (!panel) panel = ui_tex(640, 400, vr_mods_px); else if (vr_mods_up != ver) { glBindTexture(GL_TEXTURE_2D, panel); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 400, GL_RGBA, GL_UNSIGNED_BYTE, vr_mods_px); }
    vr_mods_up = ver;
    ui_quad(shot, 0, SCREEN_H, 960, -SCREEN_H, 0.55f);  /* glReadPixels da la imagen de abajo arriba */
    ui_quad(panel, 160, 72, 640, 400, 1);
}
/* texto de las opciones del port (port_opts.c): se pinta en una textura de 256x80 y sale al doble, arriba a la izquierda */
static void ui_draw(void) {
    extern char vr_ui_text[400]; extern volatile int vr_ui_ver; static int ver; static GLuint tex; static uint32_t px[256 * 80]; static int rows;
    if (!vr_ui_text[0]) return;
    if (!tex || ver != vr_ui_ver) {
        ver = vr_ui_ver; memset(px, 0, sizeof px); int x = 2, y = 2, wide = 0; rows = 0;
        for (const char *c = vr_ui_text; *c; c++) { if (*c == '\n') { if (x > wide) wide = x; x = 2; y += 9; } else x += 6; }
        rows = y; if (wide > 254) wide = 254;
        for (int j = 0; j < rows && j < 80; j++) for (int i = 0; i < wide + 2; i++) px[j * 256 + i] = 0xB0000000u;
        x = 2; y = 2;
        for (const char *c = vr_ui_text; *c; c++) {
            if (*c == '\n') { x = 2; y += 9; continue; }
            int k = *c - ' '; if (k >= 0 && k < 59 && x < 250 && y < 72) for (int i = 0; i < 5; i++) for (int j = 0; j < 7; j++) if (FONT[k][i] >> j & 1) px[(y + j) * 256 + x + i] = 0xFFFFFFFFu;
            x += 6;
        }
        if (!tex) tex = ui_tex(256, 80, px);
        else { glBindTexture(GL_TEXTURE_2D, tex); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 80, GL_RGBA, GL_UNSIGNED_BYTE, px); }
    }
    { extern int red_on; extern int red_who; if (red_who) ui_quad(tex, 60, 278, 512, 160, 1); /* en la seleccion, bajo los personajes */ else if (red_on) ui_quad(tex, 354, 84, 512, 160, 1); else ui_quad(tex, 60, 6, 512, 160, 1); }  /* aviso de red: centrado y mas abajo, que PSVshell tapa la esquina */
}
void vr_gfx_present(void) {
    if (!ready) return;
    { static int seen; if (seen != vr_font_ver) { seen = vr_font_ver;  /* otra fuente en MODS: las paginas con letras se vuelven a leer */
        for (int i = 0; i < 256; i++) if (page_ids[i] && fm_page_used(i)) for (uint32_t u = 0; u < NUNIT; u++) if (owner[u] && owner[u]->page == page_ids[i]) drop(owner[u]); } }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    mods_draw(); ui_draw();
    { extern volatile int vr_dialog; vglSwapBuffers(vr_dialog ? GL_TRUE : GL_FALSE); }  /* con el dialogo del sistema encima (red_vita.c) */
    frame++;
#ifdef GFX_EXP
    { static uint64_t last; uint64_t now = sceKernelGetProcessTimeWide(); vr_list = now - last > 30000000u && now > 100000000u; if (vr_list) { last = now; vr_log("  lista de dibujos del fotograma %u:\n", (unsigned)frame); } }
#endif
    if (frame < 600) gsh_compile_all();
    if (frame % 120 == 0) pad_check();
    if (frame % 8 == 0 && vglMemFree(VGL_MEM_VRAM) < VRAM_SPARE) spare_free();
    if (frame <= 3 || frame % 60 == 0) {
        uint64_t t = sceKernelGetProcessTimeWide();
        vr_log("fotograma %u a los %u ms (%u ms desde el aviso anterior): %u dibujos, %u saltados, %u borrados de menos, error GL %x; copias enteras %u, ahorradas %u, aplazados %u\n", (unsigned)frame,
               (unsigned)(t / 1000), (unsigned)((t - t_last) / 1000), (unsigned)n_draw, (unsigned)n_skip, (unsigned)n_noclear, (unsigned)glGetError(), (unsigned)n_al[0], (unsigned)n_al[1], (unsigned)n_df);
        t_last = t; n_draw = n_skip = n_noclear = n_al[0] = n_al[1] = n_df = 0;
    }
}
