/* Direct3D 11 / DXGI "nulo" de la Vita (roadmap 3.3, primer paso): objetos COM que responden como
   un dispositivo real pero no dibujan nada, para que el juego pase su inicializacion grafica y
   llegue a su bucle principal sin imagen. Despues (etapa 2) los metodos de dibujo iran a vitaGL.
   Un solo interprete para los 1216 metodos de las 71 interfaces (tablas de gen_com.py):
   - crea los objetos de salida (IFoo **, o void ** con su REFIID) y guarda en ellos la descripcion
     con la que se crearon (GetDesc la devuelve) y el objeto del que salen (GetResource, GetParent);
   - casos especiales por nombre: QueryInterface, AddRef/Release, Map (memoria real), GetData,
     enumeracion de adaptadores/salidas/modos (una pantalla de 960x544 a 60 Hz), GetBuffer de la
     cadena de intercambio y Present (cuenta fotogramas). */
#include <stdlib.h>
#include <stdio.h>
#include "vr.h"
#include "com.h"
#include "gfx.h"

typedef struct {
    uint32_t vtbl, refs;
    int iface;
    uint32_t parent;
    uint32_t desc_size;
    uint8_t desc[300];
    uint8_t *map; uint32_t map_size;
    gtex *tx;             /* texturas: su lado de vitaGL (gfx.c) */
    int o_pos, o_col, o_tex;             /* InputLayout: desplazamientos en el vertice (-1: no lo lleva) */
    struct gshader *sh;                  /* shader de pixeles del juego (gfx.c) */
    int game, textured;                  /* shaders: del juego (GLSL) o de GameMaker; si muestrea textura */
} comobj;

static uint32_t **vtbls;
static int *slot_iface;
static uint8_t *slot_logged;
static uint32_t g_device, g_context;
static uint32_t frames;
enum { SP_NONE, SP_QI, SP_ADDREF, SP_RELEASE, SP_GETDEVICE, SP_GETCONTEXT, SP_GETRESOURCE, SP_CHECKFMT, SP_MSAA,
       SP_FEATLEVEL, SP_MAP, SP_UNMAP, SP_GETDATA, SP_ENUM, SP_MODELIST, SP_CLOSEST, SP_GETBUFFER, SP_PRESENT,
       SP_FULLSCREEN, SP_CTXGET, SP_CLEARRTV,
       SP_TEX2D, SP_VS, SP_PS, SP_LAYOUT, SP_VIEW, SP_UPDATE, SP_SETVB, SP_SETLAYOUT, SP_TOPO, SP_SETVS, SP_SETPS, SP_VSCB, SP_PSCB,
       SP_SRV, SP_SAMPLER, SP_TARGET, SP_BLEND, SP_RASTER, SP_VIEWPORT, SP_SCISSOR, SP_DRAW, SP_RESIZE };
static const struct { const char *m; int sp; } BYNAME[] = {  /* metodos que dibujan (gfx.c) */
    {"ClearRenderTargetView", SP_CLEARRTV}, {"CreateTexture2D", SP_TEX2D}, {"CreateVertexShader", SP_VS}, {"CreatePixelShader", SP_PS},
    {"CreateInputLayout", SP_LAYOUT}, {"CreateShaderResourceView", SP_VIEW}, {"CreateRenderTargetView", SP_VIEW}, {"CreateDepthStencilView", SP_VIEW},
    {"UpdateSubresource", SP_UPDATE}, {"IASetVertexBuffers", SP_SETVB}, {"IASetInputLayout", SP_SETLAYOUT}, {"IASetPrimitiveTopology", SP_TOPO},
    {"VSSetShader", SP_SETVS}, {"PSSetShader", SP_SETPS}, {"VSSetConstantBuffers", SP_VSCB}, {"PSSetConstantBuffers", SP_PSCB},
    {"PSSetShaderResources", SP_SRV}, {"PSSetSamplers", SP_SAMPLER}, {"OMSetRenderTargets", SP_TARGET}, {"OMSetBlendState", SP_BLEND},
    {"RSSetState", SP_RASTER}, {"RSSetViewports", SP_VIEWPORT}, {"RSSetScissorRects", SP_SCISSOR}, {"Draw", SP_DRAW}, {"ResizeBuffers", SP_RESIZE}};
/* lo que hay puesto en el contexto */
static struct { uint32_t vb, stride, off, layout, vs, ps, vcb[2], pcb; } cx;
static uint8_t *slot_special;

static int iface_by_name(const char *n) { for (int i = 0; i < com_niface; i++) if (!strcmp(com_ifaces[i].name, n)) return i; return -1; }
static int iface_by_iid(uint32_t g) {
    for (int i = 0; i < com_niface; i++) if (!memcmp(&com_ifaces[i].iid, P(g), 16)) return i;
    return -1;
}
static int special_of(const char *ifn, const char *m) {
    if (!strcmp(m, "QueryInterface")) return SP_QI;
    if (!strcmp(m, "AddRef")) return SP_ADDREF;
    if (!strcmp(m, "Release")) return SP_RELEASE;
    if (!strcmp(m, "GetDevice")) return SP_GETDEVICE;
    if (!strcmp(m, "GetImmediateContext") || !strcmp(m, "GetImmediateContext1")) return SP_GETCONTEXT;
    if (!strcmp(m, "GetResource")) return SP_GETRESOURCE;
    if (!strcmp(m, "CheckFormatSupport")) return SP_CHECKFMT;
    if (!strcmp(m, "CheckMultisampleQualityLevels")) return SP_MSAA;
    if (!strcmp(m, "GetFeatureLevel")) return SP_FEATLEVEL;
    if (!strcmp(m, "Map") && strstr(ifn, "Context")) return SP_MAP;
    if (!strcmp(m, "Unmap") && strstr(ifn, "Context")) return SP_UNMAP;
    if (!strcmp(m, "GetData") && strstr(ifn, "Context")) return SP_GETDATA;
    if (!strncmp(m, "EnumAdapters", 12) || !strcmp(m, "EnumOutputs")) return SP_ENUM;
    if (!strncmp(m, "GetDisplayModeList", 18)) return SP_MODELIST;
    if (!strncmp(m, "FindClosestMatchingMode", 23)) return SP_CLOSEST;
    if (!strcmp(m, "GetBuffer") && strstr(ifn, "SwapChain")) return SP_GETBUFFER;
    if (!strncmp(m, "Present", 7) && strstr(ifn, "SwapChain")) return SP_PRESENT;
    if (!strcmp(m, "GetFullscreenState")) return SP_FULLSCREEN;
    for (unsigned i = 0; i < sizeof BYNAME / sizeof BYNAME[0]; i++) if (!strcmp(m, BYNAME[i].m)) return BYNAME[i].sp;
    if (strstr(ifn, "Context") && !strncmp(m, "Get", 3) && strcmp(m, "GetType") && strcmp(m, "GetContextFlags")) return SP_CTXGET;
    return SP_NONE;
}
static void com_init(void) {
    if (vtbls) return;
    vtbls = calloc((size_t)com_niface, sizeof *vtbls);
    slot_iface = calloc((size_t)com_nslot, sizeof *slot_iface);
    slot_logged = calloc((size_t)com_nslot, 1);
    slot_special = calloc((size_t)com_nslot, 1);
    for (int i = 0; i < com_niface; i++) {
        const com_iface *f = &com_ifaces[i];
        vtbls[i] = malloc(4u * (size_t)f->n);
        for (int k = 0; k < f->n; k++) {
            int s = f->first + k;
            vtbls[i][k] = COM_BASE + 16u * (uint32_t)s;
            slot_iface[s] = i;
            slot_special[s] = (uint8_t)special_of(f->name, com_methods[s].name);
        }
    }
    vr_log("COM nulo: %d interfaces, %d metodos\n", com_niface, com_nslot);
}
static uint32_t obj_new(int iface, uint32_t parent) {
    comobj *o = calloc(1, sizeof *o);
    o->vtbl = W32(vtbls[iface]); o->refs = 1; o->iface = iface; o->parent = parent;
    return W32(o);
}
static comobj *OBJ(uint32_t a) { return (comobj *)P(a); }
/* objetos que el juego crea y suelta sin parar (estados, vistas, superficies): se liberan al llegar a 0.
   Una vista cuenta como referencia a su recurso. */
static void obj_release(uint32_t a);
static int freeable(const comobj *o) {
    const char *n = com_ifaces[o->iface].name;
    return strstr(n, "State") || strstr(n, "View") || !strcmp(n, "ID3D11Texture2D") || !strcmp(n, "ID3D11Buffer");
}
static void obj_destroy(uint32_t a) {
    comobj *o = OBJ(a); uint32_t res = strstr(com_ifaces[o->iface].name, "View") ? o->parent : 0;
    if (o->tx) vr_gfx_tex_free(o->tx);
    if (o->map) vr_heap_free(W32(o->map));
    if (cx.vb == a) cx.vb = 0;
    for (int i = 0; i < 2; i++) if (cx.vcb[i] == a) cx.vcb[i] = 0;
    if (cx.pcb == a) cx.pcb = 0;
    free(o);
    if (res) obj_release(res);
}
static void obj_release(uint32_t a) { comobj *o = OBJ(a); if (o->refs && !--o->refs && freeable(o)) obj_destroy(a); }
static gtex *tex_of(uint32_t v) { return v && OBJ(v)->parent ? OBJ(OBJ(v)->parent)->tx : NULL; }  /* de una vista */
static int has(uint32_t p, uint32_t n, const char *s) {  /* texto dentro de un shader compilado */
    size_t k = strlen(s); const char *b = P(p);
    for (uint32_t i = 0; i + k <= n; i++) if (b[i] == s[0] && !memcmp(b + i, s, k)) return 1;
    return 0;
}
static const uint8_t *cbuf(uint32_t b, uint32_t need) { return b && OBJ(b)->map && OBJ(b)->map_size >= need ? OBJ(b)->map : NULL; }
static void draw(uint32_t n, uint32_t start) {
    gdraw d; memset(&d, 0, sizeof d);
    comobj *vb = cx.vb ? OBJ(cx.vb) : NULL;
    if (!cx.layout || !cx.vs || !cx.ps) return;
    comobj *l = OBJ(cx.layout), *vs = OBJ(cx.vs), *ps = OBJ(cx.ps);
    d.o_pos = l->o_pos; d.o_col = l->o_col; d.o_tex = l->o_tex; d.stride = cx.stride; d.count = n; d.textured = ps->textured;
    uint32_t at = cx.off + start * cx.stride;
    if (vb && vb->map && l->o_pos >= 0 && at + n * cx.stride <= vb->map_size) d.verts = vb->map + at;
    if (vs->game) {  /* $Globals de los shaders del juego: gm_Matrices en 432 (vista-mundo 3, completa 4) */
        const uint8_t *c = cbuf(cx.vcb[0], 752); static float wv[16], mvp[16];
        if (c) {  /* estos shaders las multiplican por filas (dp4): van traspuestas respecto a las del basico */
            const float *a = (const float *)(c + 624), *b = (const float *)(c + 688);
            for (int i = 0; i < 16; i++) { wv[i] = a[(i & 3) * 4 + (i >> 2)]; mvp[i] = b[(i & 3) * 4 + (i >> 2)]; }
            d.wv = wv; d.mvp = mvp;
        }
    } else {
        const uint8_t *c = cbuf(cx.vcb[0], 192), *f = cbuf(cx.vcb[1], 16), *p = ps->game ? NULL : cbuf(cx.pcb, 32);
        if (c) { d.wv = (const float *)(c + 64); d.mvp = (const float *)(c + 128); }
        if (f && p) {
            uint32_t a, b; memcpy(&a, f + 4, 4); memcpy(&b, p, 4); d.fog = a && b;
            memcpy(&d.fog_start, f + 8, 4); memcpy(&d.fog_rcp, f + 12, 4); memcpy(d.fog_col, p + 4, 12);
        }
        if (p) { uint32_t a; memcpy(&a, p + 16, 4); d.atest = a != 0; memcpy(&d.aref, p + 20, 4); }
    }
    if (ps->game && ps->sh) { d.sh = ps->sh; d.ucb = cbuf(cx.pcb, 16); d.ucb_size = d.ucb ? OBJ(cx.pcb)->map_size : 0; }
    vr_where = 1; vr_gfx_draw(&d); vr_where = 4;
}
static void set_desc(uint32_t obj, uint32_t src, uint32_t n) {
    comobj *o = OBJ(obj); if (n > sizeof o->desc) n = sizeof o->desc;
    memcpy(o->desc, P(src), n); o->desc_size = n;
}
static uint32_t bpp_of(uint32_t fmt) {
    switch (fmt) { case 2: return 16; case 10: case 16: return 8; case 61: case 62: case 63: case 64: case 65: return 1;
    case 49: case 50: case 51: case 52: case 53: case 54: case 55: case 56: case 57: case 58: case 59: return 2; default: return 4; }
}

static uint64_t com_call2(uint32_t slot, uint32_t esp);
static uint64_t com_call(uint32_t slot, uint32_t esp) { extern volatile uint32_t vr_slot; vr_slot = slot; int w = vr_where; vr_where = 4; uint64_t r = com_call2(slot, esp); vr_where = w; return r; }
static uint64_t com_call2(uint32_t slot, uint32_t esp) {
    const com_method *m = &com_methods[slot];
    int fi = slot_iface[slot];
    uint32_t self = ARG(0), r = 0;
    comobj *o = self ? OBJ(self) : NULL;
    if (!slot_logged[slot]) { slot_logged[slot] = 1; vr_log("  COM %s::%s\n", com_ifaces[fi].name, m->name); }
    switch (slot_special[slot]) {
    case SP_QI: {
        uint32_t riid = ARG(1), ppv = ARG(2);
        int t = iface_by_iid(riid);
        static const uint8_t unk[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0xC0, 0, 0, 0, 0, 0, 0, 0x46};
        if (!memcmp(P(riid), unk, 16) || t == o->iface) { o->refs++; ST32(ppv, self); r = 0; break; }
        if (t < 0) {
            vr_log("  QueryInterface(%s, IID %08x) = no\n", com_ifaces[o->iface].name, (unsigned)LD32(riid));
            ST32(ppv, 0); r = 0x80004002u; break;
        }
        uint32_t n = obj_new(t, o->parent ? o->parent : self);
        memcpy(OBJ(n)->desc, o->desc, sizeof o->desc); OBJ(n)->desc_size = o->desc_size;
        ST32(ppv, n); r = 0; break;
    }
    case SP_ADDREF: r = ++o->refs; break;
    case SP_RELEASE: r = o->refs ? o->refs - 1 : 0; obj_release(self); break;
    case SP_GETDEVICE: if (ARG(1)) ST32(ARG(1), g_device); break;
    case SP_GETCONTEXT: if (ARG(1)) ST32(ARG(1), g_context); break;
    case SP_GETRESOURCE: if (ARG(1)) { ST32(ARG(1), o->parent); if (o->parent) OBJ(o->parent)->refs++; } break;
    case SP_CHECKFMT: if (ARG(2)) ST32(ARG(2), 0x0FFFFFFFu); break;
    case SP_MSAA: if (ARG(3)) ST32(ARG(3), ARG(2) == 1 ? 1u : 0u); break;
    case SP_FEATLEVEL: r = 0xB000u; break;
    case SP_MAP: {  /* Map(recurso, sub, tipo, flags, D3D11_MAPPED_SUBRESOURCE *) */
        comobj *res = OBJ(ARG(1)); uint32_t out = ARG(5);
        const char *rn = com_ifaces[res->iface].name;
        uint32_t row, size;
        if (strstr(rn, "Buffer")) { row = LD32(W32(res->desc)); size = row; }
        else { uint32_t w = LD32(W32(res->desc)), h = LD32(W32(res->desc) + 4), f = LD32(W32(res->desc) + (strstr(rn, "2D") ? 16 : 12));
               row = (w ? w : 1) * bpp_of(f); size = row * (h ? h : 1); }
        if (!size) size = row = 4096;
        if (res->map_size < size) {  /* del heap ampliable del juego, no de newlib (lo comparte vitaGL) */
            if (res->map) vr_heap_free(W32(res->map));
            uint32_t a = vr_heap_alloc(size, 1);
            res->map = a ? P(a) : NULL; res->map_size = a ? size : 0;
            if (!a) { vr_log("Map(%s): sin memoria para %u bytes\n", rn, (unsigned)size); r = 0x8007000Eu; }  /* E_OUTOFMEMORY */
        }
        ST32(out, W32(res->map)); ST32(out + 4, row); ST32(out + 8, size);
        break;
    }
    case SP_UNMAP: {  /* la memoria se queda hasta destruir el objeto: pedirla y ponerla a 0 en cada Map costaba 16-20 ms en combate */
        break;
    }
    case SP_GETDATA: if (ARG(2) && ARG(3) >= 4) { memset(P(ARG(2)), 0, ARG(3)); ST32(ARG(2), 1); } break;
    case SP_ENUM:
        if (ARG(1) > 0) { ST32(ARG(2), 0); r = 0x887A0002u; break; }  /* DXGI_ERROR_NOT_FOUND */
        ST32(ARG(2), obj_new(m->out_if, self)); break;
    case SP_MODELIST: {  /* (formato, flags, UINT *n, DXGI_MODE_DESC *modos) */
        ST32(ARG(3), 1);
        if (ARG(4)) { uint32_t d = ARG(4); memset(P(d), 0, 28); ST32(d, 960); ST32(d + 4, 544); ST32(d + 8, 60); ST32(d + 12, 1); ST32(d + 16, ARG(1)); }
        break;
    }
    case SP_CLOSEST: {
        uint32_t in = ARG(1), out = ARG(2);
        memcpy(P(out), P(in), 28);
        if (!LD32(out)) ST32(out, 960);
        if (!LD32(out + 4)) ST32(out + 4, 544);
        ST32(out + 8, 60); ST32(out + 12, 1);
        break;
    }
    case SP_GETBUFFER: {  /* GetBuffer(indice, riid, void **): la textura del backbuffer */
        int t = iface_by_iid(ARG(2)); if (t < 0) t = iface_by_name("ID3D11Texture2D");
        uint32_t n = obj_new(t, self); uint32_t d = W32(OBJ(n)->desc), s = W32(o->desc);
        if (!LD32(s) || !LD32(s + 4)) { ST32(s, 960); ST32(s + 4, 540); }  /* 0x0: el tamano de la ventana (WIN_W, WIN_H) */
        ST32(d, LD32(s)); ST32(d + 4, LD32(s + 4)); ST32(d + 8, 1); ST32(d + 12, 1); ST32(d + 16, LD32(s + 16));
        ST32(d + 20, 1); ST32(d + 32, 0x20);  /* SampleDesc.Count = 1, BindFlags = RENDER_TARGET */
        OBJ(n)->desc_size = 44;
        OBJ(n)->tx = vr_gfx_tex_new(LD32(s), LD32(s + 4), LD32(s + 16), 0x20, 1);
        vr_log("  GetBuffer: %ux%u = %08x en %08x\n", (unsigned)LD32(s), (unsigned)LD32(s + 4), (unsigned)n, (unsigned)ARG(3));
        ST32(ARG(3), n);
        break;
    }
    case SP_CLEARRTV: { float c[4]; memcpy(c, P(ARG(2)), 16); vr_gfx_clear(tex_of(ARG(1)), c); break; }
    case SP_RESIZE: {  /* ResizeBuffers(n, ancho, alto, formato, flags) */
        uint32_t s = W32(o->desc);
        vr_log("  ResizeBuffers %ux%u\n", (unsigned)ARG(2), (unsigned)ARG(3));
        if (ARG(2)) ST32(s, ARG(2));
        if (ARG(3)) ST32(s + 4, ARG(3));
        break;
    }
    case SP_TEX2D: {  /* CreateTexture2D(desc, inicial, pp) */
        if (!ARG(3)) break;
        uint32_t n = obj_new(m->out_if, self), d = ARG(1); set_desc(n, d, 44);
        if (LD32(d + 32) & 0x28u) OBJ(n)->tx = vr_gfx_tex_new(LD32(d), LD32(d + 4), LD32(d + 16), LD32(d + 32), 0);  /* textura o destino */
        if (ARG(2) && OBJ(n)->tx) vr_gfx_tex_upload(OBJ(n)->tx, 0, 0, LD32(d), LD32(d + 4), P(LD32(ARG(2))), LD32(ARG(2) + 4));
        ST32(ARG(3), n);
        break;
    }
    case SP_VIEW: {  /* Create*View(recurso, desc, pp) */
        if (!ARG(3)) break;
        uint32_t n = obj_new(m->out_if, ARG(1)); if (ARG(1)) OBJ(ARG(1))->refs++;
        else vr_log("  %s sin recurso\n", m->name);
        ST32(ARG(3), n);
        break;
    }
    case SP_VS: case SP_PS: {  /* Create*Shader(codigo, bytes, enlace, pp) */
        if (!ARG(4)) break;
        uint32_t n = obj_new(m->out_if, self); comobj *q = OBJ(n);
        if (slot_special[slot] == SP_VS) q->game = !has(ARG(1), ARG(2), "ModelViewProjection");
        else { q->game = !has(ARG(1), ARG(2), "MaterialConstantBuffer"); q->textured = has(ARG(1), ARG(2), "simpleTexture") || has(ARG(1), ARG(2), "gm_BaseTexture"); if (q->game) q->sh = vr_gfx_shader(P(ARG(1)), ARG(2)); }
        ST32(ARG(4), n);
        break;
    }
    case SP_LAYOUT: {  /* CreateInputLayout(elementos, n, codigo, bytes, pp): elemento de 28 bytes */
        if (!ARG(5)) break;
        uint32_t n = obj_new(m->out_if, self); comobj *q = OBJ(n); q->o_pos = q->o_col = q->o_tex = -1;
        for (uint32_t i = 0; i < ARG(2); i++) {
            uint32_t e = ARG(1) + 28 * i; const char *s = P(LD32(e)); int of = (int)LD32(e + 16);
            if (!strcmp(s, "POSITION")) q->o_pos = of; else if (!strcmp(s, "COLOR")) q->o_col = of;
            else if (!strcmp(s, "TEXCOORD") && !LD32(e + 4)) q->o_tex = of;
        }
        ST32(ARG(5), n);
        break;
    }
    case SP_UPDATE: {  /* UpdateSubresource(recurso, sub, caja, datos, paso, _) */
        comobj *q = OBJ(ARG(1)); uint32_t b = ARG(3), d = W32(q->desc);
        if (q->tx) {
            if (b) vr_gfx_tex_upload(q->tx, LD32(b), LD32(b + 4), LD32(b + 12) - LD32(b), LD32(b + 16) - LD32(b + 4), P(ARG(4)), ARG(5));
            else vr_gfx_tex_upload(q->tx, 0, 0, LD32(d), LD32(d + 4), P(ARG(4)), ARG(5));
        } else if (strstr(com_ifaces[q->iface].name, "Buffer")) {
            uint32_t n = LD32(d);
            if (!q->map) { uint32_t a = vr_heap_alloc(n, 1); if (a) { q->map = P(a); q->map_size = n; } }
            if (q->map) memcpy(q->map, P(ARG(4)), n);
        }
        break;
    }
    case SP_SETVB: if (!ARG(1) && ARG(2)) { cx.vb = LD32(ARG(3)); cx.stride = LD32(ARG(4)); cx.off = LD32(ARG(5)); } break;
    case SP_SETLAYOUT: cx.layout = ARG(1); break;
    case SP_TOPO: vr_gfx_topology(ARG(1)); break;
    case SP_SETVS: cx.vs = ARG(1); break;
    case SP_SETPS: cx.ps = ARG(1); break;
    case SP_VSCB: for (uint32_t i = 0; i < ARG(2); i++) if (ARG(1) + i < 2) cx.vcb[ARG(1) + i] = LD32(ARG(3) + 4 * i); break;
    case SP_PSCB: if (!ARG(1) && ARG(2)) cx.pcb = LD32(ARG(3)); break;
    case SP_SRV: for (uint32_t i = 0; i < ARG(2) && ARG(1) + i < 3; i++) vr_gfx_texture((int)(ARG(1) + i), tex_of(LD32(ARG(3) + 4 * i))); break;
    case SP_SAMPLER: if (!ARG(1) && ARG(2) && LD32(ARG(3))) vr_gfx_sampler((const uint32_t *)(void *)OBJ(LD32(ARG(3)))->desc); break;
    case SP_TARGET: vr_gfx_target(ARG(1) && ARG(2) ? tex_of(LD32(ARG(2))) : NULL); break;
    case SP_BLEND: if (ARG(1)) vr_gfx_blend((const uint32_t *)(void *)OBJ(ARG(1))->desc); break;
    case SP_RASTER: if (ARG(1)) vr_gfx_raster((const uint32_t *)(void *)OBJ(ARG(1))->desc); break;
    case SP_VIEWPORT: if (ARG(1)) vr_gfx_viewport(P(ARG(2))); break;
    case SP_SCISSOR: if (ARG(1)) vr_gfx_scissor(P(ARG(2))); break;
    case SP_DRAW: draw(ARG(1), ARG(2)); break;
    case SP_PRESENT:
        { extern void vr_opt_drawn(void); vr_opt_drawn(); }
        vr_where = 2; vr_gfx_present(); vr_where = 4;
        frames++;
        { extern void vr_prof_dump(uint32_t); vr_prof_dump((uint32_t)frames); }
        if (frames == 1 || frames % 600 == 0) vr_log("Present: %u fotogramas\n", (unsigned)frames);
        break;
    case SP_FULLSCREEN: if (ARG(1)) ST32(ARG(1), 0); if (ARG(2)) ST32(ARG(2), 0); break;
    case SP_CTXGET:  /* getters del contexto: nada puesto */
        if (m->out_arg >= 0 && ARG(m->out_arg)) ST32(ARG(m->out_arg), 0);
        if (m->desc_out && m->desc_arg >= 0 && ARG(m->desc_arg)) memset(P(ARG(m->desc_arg)), 0, (size_t)m->desc_size);
        break;
    default:
        if (m->out_arg >= 0 && ARG(m->out_arg)) {
            int t = m->out_if >= 0 ? m->out_if : m->riid_arg >= 0 ? iface_by_iid(ARG(m->riid_arg)) : -1;
            if (t < 0) { ST32(ARG(m->out_arg), 0); r = 0x80004002u; break; }
            uint32_t n = obj_new(t, m->in_obj >= 0 ? ARG(m->in_obj) : self);
            if (m->desc_arg >= 0 && !m->desc_out && ARG(m->desc_arg)) set_desc(n, ARG(m->desc_arg), (uint32_t)m->desc_size);
            ST32(ARG(m->out_arg), n);
        }
        if (m->desc_out && m->desc_arg >= 0 && ARG(m->desc_arg)) {
            uint32_t n = (uint32_t)m->desc_size;
            memset(P(ARG(m->desc_arg)), 0, n);
            memcpy(P(ARG(m->desc_arg)), o->desc, o->desc_size < n ? o->desc_size : n);
        }
        if (m->ret == 1) r = o ? o->refs : 0;
    }
    g_esp = esp + 4u + m->nbytes;
    return r;
}

/* Llamadas a direcciones que no son del juego ni importaciones: las ranuras COM (dispatch.c) */
extern X86_TLS uint32_t g_dispatch_miss;
uint64_t dispatch_miss(uint32_t esp, uint32_t ecx, uint32_t edx) {
    (void)ecx; (void)edx;
    uint32_t a = g_dispatch_miss;
    if (a >= COM_BASE && a < COM_BASE + 16u * (uint32_t)com_nslot && !(a & 15u) && vtbls) return com_call((a - COM_BASE) >> 4, esp);
    extern int vr_ext_call(uint32_t a, uint32_t esp, uint64_t *r);  /* imports_ext.c: DLL cargadas */
    uint64_t r;
    if (vr_ext_call(a, esp, &r)) return r;
    TRAP(a);
    return 0;
}

/* D3D11CreateDevice(adaptador, tipo, software, flags, niveles, n, sdk, ppDevice, pNivel, ppContexto) */
IMP(d3d11, D3D11CreateDevice) {
    UNUSED_REGS; FIRST("d3d11!D3D11CreateDevice");
    com_init();
    if (!g_device) { g_device = obj_new(iface_by_name("ID3D11Device"), 0); g_context = obj_new(iface_by_name("ID3D11DeviceContext"), g_device); }
    if (ARG(7)) { OBJ(g_device)->refs++; ST32(ARG(7), g_device); }
    if (ARG(8)) ST32(ARG(8), 0xB000u);  /* D3D_FEATURE_LEVEL_11_0 */
    if (ARG(9)) { OBJ(g_context)->refs++; ST32(ARG(9), g_context); }
    RET(10, 0);
}
/* CreateDXGIFactory1(riid, void **) */
IMP(dxgi, CreateDXGIFactory1) {
    UNUSED_REGS; FIRST("dxgi!CreateDXGIFactory1");
    com_init();
    int t = iface_by_iid(ARG(0)); if (t < 0) t = iface_by_name("IDXGIFactory1");
    ST32(ARG(1), obj_new(t, 0));
    RET(2, 0);
}
const char *vr_slot_name(uint32_t s) { return s < (uint32_t)com_nslot ? com_methods[s].name : "?"; }
