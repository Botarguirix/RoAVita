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

typedef struct {
    uint32_t vtbl, refs;
    int iface;
    uint32_t parent;
    uint32_t desc_size;
    uint8_t desc[300];
    uint8_t *map; uint32_t map_size;
    int backbuf;          /* textura del backbuffer (GetBuffer de la cadena de intercambio) */
} comobj;

static uint32_t **vtbls;
static int *slot_iface;
static uint8_t *slot_logged;
static uint32_t g_device, g_context;
static uint32_t frames;
enum { SP_NONE, SP_QI, SP_ADDREF, SP_RELEASE, SP_GETDEVICE, SP_GETCONTEXT, SP_GETRESOURCE, SP_CHECKFMT, SP_MSAA,
       SP_FEATLEVEL, SP_MAP, SP_UNMAP, SP_GETDATA, SP_ENUM, SP_MODELIST, SP_CLOSEST, SP_GETBUFFER, SP_PRESENT,
       SP_FULLSCREEN, SP_CTXGET, SP_CLEARRTV };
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
    if (!strcmp(m, "ClearRenderTargetView")) return SP_CLEARRTV;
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
static void set_desc(uint32_t obj, uint32_t src, uint32_t n) {
    comobj *o = OBJ(obj); if (n > sizeof o->desc) n = sizeof o->desc;
    memcpy(o->desc, P(src), n); o->desc_size = n;
}
static uint32_t bpp_of(uint32_t fmt) {
    switch (fmt) { case 2: return 16; case 10: case 16: return 8; case 61: case 62: case 63: case 64: case 65: return 1;
    case 49: case 50: case 51: case 52: case 53: case 54: case 55: case 56: case 57: case 58: case 59: return 2; default: return 4; }
}

static uint64_t com_call(uint32_t slot, uint32_t esp) {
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
        memcpy(OBJ(n)->desc, o->desc, sizeof o->desc); OBJ(n)->desc_size = o->desc_size; OBJ(n)->backbuf = o->backbuf;
        ST32(ppv, n); r = 0; break;
    }
    case SP_ADDREF: r = ++o->refs; break;
    case SP_RELEASE: r = o->refs ? --o->refs : 0; break;
    case SP_GETDEVICE: if (ARG(1)) ST32(ARG(1), g_device); break;
    case SP_GETCONTEXT: if (ARG(1)) ST32(ARG(1), g_context); break;
    case SP_GETRESOURCE: if (ARG(1)) ST32(ARG(1), o->parent); break;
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
    case SP_UNMAP: {  /* el D3D nulo no guarda el contenido: el bufer de Map se suelta aqui (antes se
                         quedaba uno por textura y 92 paginas de hasta 16 MB agotaban la memoria) */
        comobj *res = OBJ(ARG(1));
        if (res->map) vr_heap_free(W32(res->map));
        res->map = NULL; res->map_size = 0;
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
        ST32(d, LD32(s)); ST32(d + 4, LD32(s + 4)); ST32(d + 8, 1); ST32(d + 12, 1); ST32(d + 16, LD32(s + 16));
        ST32(d + 20, 1); ST32(d + 32, 0x20);  /* SampleDesc.Count = 1, BindFlags = RENDER_TARGET */
        OBJ(n)->desc_size = 44;
        OBJ(n)->backbuf = 1;
        ST32(ARG(3), n);
        break;
    }
    case SP_CLEARRTV: {  /* (vista, const FLOAT color[4]): si es la del backbuffer, glClear */
        extern void vr_gfx_clear(const float *rgba);
        uint32_t v = ARG(1);
        { static int k; uint32_t pa = v ? OBJ(v)->parent : 0;
          if (k++ < 6) vr_log("  ClearRTV: vista %08x de %s %08x (%ux%u, backbuffer %d)\n", (unsigned)v, pa ? com_ifaces[OBJ(pa)->iface].name : "-",
                              (unsigned)pa, pa ? (unsigned)LD32(W32(OBJ(pa)->desc)) : 0, pa ? (unsigned)LD32(W32(OBJ(pa)->desc) + 4) : 0, pa ? OBJ(pa)->backbuf : 0); }
        if (v && OBJ(v)->parent && OBJ(OBJ(v)->parent)->backbuf) { float c[4]; memcpy(c, P(ARG(2)), 16); vr_gfx_clear(c); }
        break;
    }
    case SP_PRESENT:
        { extern void vr_gfx_present(void); vr_gfx_present(); }
        frames++;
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
