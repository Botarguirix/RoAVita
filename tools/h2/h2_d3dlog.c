/* Arnes de PC (H2): registro de lo que el juego manda a Direct3D 11, para escribir la capa de vitaGL
   (tools/vita_run/gfx.c) sobre datos. Activo con H2_D3D="600,2900" (fotogramas de los que se anota cada
   llamada de dibujo). Se cambia la tabla virtual del dispositivo y del contexto del juego por una copia
   con ganchos. Sale en <carpeta de arranque>/d3d/: log.txt y los shaders compilados (derivan del juego:
   se quedan en work/). */
#define COBJMACROS
#define CINTERFACE
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

static FILE *lg;
static char dir[MAX_PATH];
static int want[16], nwant, frame = 1;
/* copias con margen: d3d11.dll usa entradas internas antes y despues de las publicas */
static void *dvb[1024], *cvb[1024];
#define dv (*(ID3D11DeviceVtbl *)(dvb + 64))
#define cv (*(ID3D11DeviceContextVtbl *)(cvb + 64))
static ID3D11DeviceVtbl *dv0;
static ID3D11DeviceContextVtbl *cv0;
static void copy_vt(void **dst, void *src) { SIZE_T k; for (int i = 0; i < 1024; i++) ReadProcessMemory(GetCurrentProcess(), (void **)src + i - 64, dst + i, 4, &k); }

static int on(void) { for (int i = 0; i < nwant; i++) if (want[i] == frame) return 1; return 0; }
void h2_d3d_frame(int n) { frame = n + 1; if (lg && on()) fprintf(lg, "=== fotograma %d\n", frame); if (lg) fflush(lg); }

static uint32_t hash(const void *p, size_t n) { uint32_t h = 2166136261u; for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u; return h; }
static uint32_t dump(const char *k, const void *p, size_t n) {
    uint32_t h = hash(p, n); char f[MAX_PATH]; snprintf(f, sizeof f, "%s\\%s_%08x.dxbc", dir, k, (unsigned)h);
    FILE *o = fopen(f, "wb"); if (o) { fwrite(p, 1, n, o); fclose(o); }
    return h;
}
static HRESULT STDMETHODCALLTYPE d_vs(ID3D11Device *t, const void *b, SIZE_T n, ID3D11ClassLinkage *l, ID3D11VertexShader **o) {
    HRESULT r = dv0->CreateVertexShader(t, b, n, l, o); fprintf(lg, "VS %p hash %08x (%u bytes)\n", o ? *o : 0, (unsigned)dump("vs", b, n), (unsigned)n); return r; }
static HRESULT STDMETHODCALLTYPE d_ps(ID3D11Device *t, const void *b, SIZE_T n, ID3D11ClassLinkage *l, ID3D11PixelShader **o) {
    HRESULT r = dv0->CreatePixelShader(t, b, n, l, o); fprintf(lg, "PS %p hash %08x (%u bytes)\n", o ? *o : 0, (unsigned)dump("ps", b, n), (unsigned)n); return r; }
static HRESULT STDMETHODCALLTYPE d_il(ID3D11Device *t, const D3D11_INPUT_ELEMENT_DESC *d, UINT n, const void *b, SIZE_T bn, ID3D11InputLayout **o) {
    HRESULT r = dv0->CreateInputLayout(t, d, n, b, bn, o);
    fprintf(lg, "LAYOUT %p (vs %08x):", o ? *o : 0, (unsigned)hash(b, bn));
    for (UINT i = 0; i < n; i++) fprintf(lg, " %s%u fmt%u slot%u off%d", d[i].SemanticName, d[i].SemanticIndex, d[i].Format, d[i].InputSlot, (int)d[i].AlignedByteOffset);
    fputc('\n', lg); return r; }
static HRESULT STDMETHODCALLTYPE d_buf(ID3D11Device *t, const D3D11_BUFFER_DESC *d, const D3D11_SUBRESOURCE_DATA *i, ID3D11Buffer **o) {
    HRESULT r = dv0->CreateBuffer(t, d, i, o);
    fprintf(lg, "BUFFER %p %u bytes uso%u bind%x cpu%x inicial%d\n", o ? *o : 0, d->ByteWidth, d->Usage, d->BindFlags, d->CPUAccessFlags, i != NULL); return r; }
static HRESULT STDMETHODCALLTYPE d_tex(ID3D11Device *t, const D3D11_TEXTURE2D_DESC *d, const D3D11_SUBRESOURCE_DATA *i, ID3D11Texture2D **o) {
    HRESULT r = dv0->CreateTexture2D(t, d, i, o);
    fprintf(lg, "TEX %p %ux%u mips%u fmt%u uso%u bind%x cpu%x inicial%d (f%d)\n", o ? *o : 0, d->Width, d->Height, d->MipLevels, d->Format, d->Usage, d->BindFlags, d->CPUAccessFlags, i != NULL, frame); return r; }
static HRESULT STDMETHODCALLTYPE d_srv(ID3D11Device *t, ID3D11Resource *s, const D3D11_SHADER_RESOURCE_VIEW_DESC *d, ID3D11ShaderResourceView **o) {
    HRESULT r = dv0->CreateShaderResourceView(t, s, d, o); fprintf(lg, "SRV %p de %p\n", o ? *o : 0, s); return r; }
static HRESULT STDMETHODCALLTYPE d_rtv(ID3D11Device *t, ID3D11Resource *s, const D3D11_RENDER_TARGET_VIEW_DESC *d, ID3D11RenderTargetView **o) {
    HRESULT r = dv0->CreateRenderTargetView(t, s, d, o); fprintf(lg, "RTV %p de %p desc%d\n", o ? *o : 0, s, d != NULL); return r; }
static HRESULT STDMETHODCALLTYPE d_bs(ID3D11Device *t, const D3D11_BLEND_DESC *d, ID3D11BlendState **o) {
    HRESULT r = dv0->CreateBlendState(t, d, o); const D3D11_RENDER_TARGET_BLEND_DESC *b = &d->RenderTarget[0];
    fprintf(lg, "BLEND %p on%d color %u,%u,%u alfa %u,%u,%u mascara %x\n", o ? *o : 0, b->BlendEnable, b->SrcBlend, b->DestBlend, b->BlendOp, b->SrcBlendAlpha, b->DestBlendAlpha, b->BlendOpAlpha, b->RenderTargetWriteMask); return r; }
static HRESULT STDMETHODCALLTYPE d_rs(ID3D11Device *t, const D3D11_RASTERIZER_DESC *d, ID3D11RasterizerState **o) {
    HRESULT r = dv0->CreateRasterizerState(t, d, o); fprintf(lg, "RASTER %p relleno%u cull%u ccw%d tijera%d\n", o ? *o : 0, d->FillMode, d->CullMode, d->FrontCounterClockwise, d->ScissorEnable); return r; }
static HRESULT STDMETHODCALLTYPE d_ds(ID3D11Device *t, const D3D11_DEPTH_STENCIL_DESC *d, ID3D11DepthStencilState **o) {
    HRESULT r = dv0->CreateDepthStencilState(t, d, o); fprintf(lg, "PROF %p z%d escribe%d func%u stencil%d\n", o ? *o : 0, d->DepthEnable, d->DepthWriteMask, d->DepthFunc, d->StencilEnable); return r; }
static HRESULT STDMETHODCALLTYPE d_sa(ID3D11Device *t, const D3D11_SAMPLER_DESC *d, ID3D11SamplerState **o) {
    HRESULT r = dv0->CreateSamplerState(t, d, o); fprintf(lg, "SAMPLER %p filtro%x u%u v%u\n", o ? *o : 0, d->Filter, d->AddressU, d->AddressV); return r; }

static void STDMETHODCALLTYPE c_vss(ID3D11DeviceContext *t, ID3D11VertexShader *s, ID3D11ClassInstance *const *c, UINT n) { if (on()) fprintf(lg, " vs %p\n", s); cv0->VSSetShader(t, s, c, n); }
static void STDMETHODCALLTYPE c_pss(ID3D11DeviceContext *t, ID3D11PixelShader *s, ID3D11ClassInstance *const *c, UINT n) { if (on()) fprintf(lg, " ps %p\n", s); cv0->PSSetShader(t, s, c, n); }
static void STDMETHODCALLTYPE c_il(ID3D11DeviceContext *t, ID3D11InputLayout *l) { if (on()) fprintf(lg, " layout %p\n", l); cv0->IASetInputLayout(t, l); }
static ID3D11Buffer *cur_vb; static UINT cur_st, cur_of;
static void STDMETHODCALLTYPE c_vb(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11Buffer *const *b, const UINT *st, const UINT *of) {
    if (on()) for (UINT i = 0; i < n; i++) fprintf(lg, " vb%u %p paso%u desde%u\n", s + i, b[i], st[i], of[i]);
    if (!s && n) { cur_vb = b[0]; cur_st = st[0]; cur_of = of[0]; }
    cv0->IASetVertexBuffers(t, s, n, b, st, of); }
static void STDMETHODCALLTYPE c_top(ID3D11DeviceContext *t, D3D11_PRIMITIVE_TOPOLOGY p) { if (on()) fprintf(lg, " topologia %u\n", p); cv0->IASetPrimitiveTopology(t, p); }
static void STDMETHODCALLTYPE c_srv(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11ShaderResourceView *const *v) {
    if (on()) for (UINT i = 0; i < n; i++) fprintf(lg, " srv%u %p\n", s + i, v[i]);
    cv0->PSSetShaderResources(t, s, n, v); }
static void STDMETHODCALLTYPE c_sa(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11SamplerState *const *v) {
    if (on()) for (UINT i = 0; i < n; i++) fprintf(lg, " sampler%u %p\n", s + i, v[i]);
    cv0->PSSetSamplers(t, s, n, v); }
static void STDMETHODCALLTYPE c_vcb(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11Buffer *const *b) {
    if (on()) for (UINT i = 0; i < n; i++) fprintf(lg, " vcb%u %p\n", s + i, b[i]);
    cv0->VSSetConstantBuffers(t, s, n, b); }
static void STDMETHODCALLTYPE c_pcb(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11Buffer *const *b) {
    if (on()) for (UINT i = 0; i < n; i++) fprintf(lg, " pcb%u %p\n", s + i, b[i]);
    cv0->PSSetConstantBuffers(t, s, n, b); }
static void STDMETHODCALLTYPE c_upd(ID3D11DeviceContext *t, ID3D11Resource *r, UINT sub, const D3D11_BOX *bx, const void *p, UINT row, UINT dep) {
    D3D11_RESOURCE_DIMENSION k; ID3D11Resource_GetType(r, &k);
    if (k == D3D11_RESOURCE_DIMENSION_BUFFER) {
        if (on()) { D3D11_BUFFER_DESC d; ID3D11Buffer_GetDesc((ID3D11Buffer *)r, &d); fprintf(lg, " constantes %p caja%d:", r, bx != NULL);
            for (UINT i = 0; i < d.ByteWidth / 4 && i < 96; i++) fprintf(lg, "%s%g", i % 4 ? " " : " | ", ((const float *)p)[i]);
            fputc('\n', lg); }
    } else { if (bx) fprintf(lg, "SUBIR %p nivel%u caja %u,%u-%u,%u paso%u (f%d)\n", r, sub, bx->left, bx->top, bx->right, bx->bottom, row, frame);
             else fprintf(lg, "SUBIR %p nivel%u paso%u (f%d)\n", r, sub, row, frame); }
    cv0->UpdateSubresource(t, r, sub, bx, p, row, dep); }
static HRESULT STDMETHODCALLTYPE c_map(ID3D11DeviceContext *t, ID3D11Resource *r, UINT s, D3D11_MAP m, UINT f, D3D11_MAPPED_SUBRESOURCE *o) {
    D3D11_RESOURCE_DIMENSION k; ID3D11Resource_GetType(r, &k);
    if (on() || k != D3D11_RESOURCE_DIMENSION_BUFFER) fprintf(lg, " map %p tipo%u %s\n", r, m, k == D3D11_RESOURCE_DIMENSION_BUFFER ? "bufer" : "TEXTURA");
    return cv0->Map(t, r, s, m, f, o); }
/* superficie que pinta un dibujo de triangulos (en unidades del juego, sin recortar): lo que cuesta a la GPU */
static void area(ID3D11DeviceContext *t, UINT n, UINT s) {
    D3D11_BUFFER_DESC d; D3D11_MAPPED_SUBRESOURCE m; ID3D11Device *dev; ID3D11Buffer *c = NULL; double a = 0; float b[4] = {1e9f, 1e9f, -1e9f, -1e9f};
    if (!cur_vb || !cur_st) return;
    ID3D11Buffer_GetDesc(cur_vb, &d); d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    cv0->GetDevice(t, &dev); if (FAILED(dv0->CreateBuffer(dev, &d, NULL, &c))) return;
    cv0->CopyResource(t, (ID3D11Resource *)c, (ID3D11Resource *)cur_vb);
    if (SUCCEEDED(cv0->Map(t, (ID3D11Resource *)c, 0, D3D11_MAP_READ, 0, &m))) {
        const uint8_t *v = (const uint8_t *)m.pData + cur_of + s * cur_st + (cur_st == 24 ? 12 : 0);  /* con textura, la posicion va en 12 */
        for (UINT i = 0; i + 2 < n; i += 3) {
            float p[3][2]; for (int k = 0; k < 3; k++) { memcpy(p[k], v + (i + k) * cur_st, 8);
                for (int e = 0; e < 2; e++) { if (p[k][e] < b[e]) b[e] = p[k][e]; if (p[k][e] > b[e + 2]) b[e + 2] = p[k][e]; } }
            double x = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]); a += (x < 0 ? -x : x) / 2;
        }
        fprintf(lg, "  AREA %.0f caja %.0f,%.0f-%.0f,%.0f\n", a, b[0], b[1], b[2], b[3]); cv0->Unmap(t, (ID3D11Resource *)c, 0);
    }
    ID3D11Buffer_Release(c);
}
static void STDMETHODCALLTYPE c_draw(ID3D11DeviceContext *t, UINT n, UINT s) { if (on()) { fprintf(lg, "DRAW %u desde %u\n", n, s); area(t, n, s); } cv0->Draw(t, n, s); }
static void STDMETHODCALLTYPE c_di(ID3D11DeviceContext *t, UINT n, UINT s, INT b) { fprintf(lg, "DRAWINDEXED %u\n", n); cv0->DrawIndexed(t, n, s, b); }
static void STDMETHODCALLTYPE c_om(ID3D11DeviceContext *t, UINT n, ID3D11RenderTargetView *const *v, ID3D11DepthStencilView *d) {
    if (on()) fprintf(lg, " destino %p prof %p (%u)\n", n && v ? v[0] : 0, d, n); cv0->OMSetRenderTargets(t, n, v, d); }
static void STDMETHODCALLTYPE c_bs(ID3D11DeviceContext *t, ID3D11BlendState *b, const FLOAT f[4], UINT m) { if (on()) fprintf(lg, " blend %p\n", b); cv0->OMSetBlendState(t, b, f, m); }
static void STDMETHODCALLTYPE c_rs(ID3D11DeviceContext *t, ID3D11RasterizerState *b) { if (on()) fprintf(lg, " raster %p\n", b); cv0->RSSetState(t, b); }
static void STDMETHODCALLTYPE c_dss(ID3D11DeviceContext *t, ID3D11DepthStencilState *b, UINT r) { if (on()) fprintf(lg, " prof %p ref%u\n", b, r); cv0->OMSetDepthStencilState(t, b, r); }
static void STDMETHODCALLTYPE c_vp(ID3D11DeviceContext *t, UINT n, const D3D11_VIEWPORT *v) { if (on() && n) fprintf(lg, " viewport %g,%g %gx%g\n", v->TopLeftX, v->TopLeftY, v->Width, v->Height); cv0->RSSetViewports(t, n, v); }
static void STDMETHODCALLTYPE c_sc(ID3D11DeviceContext *t, UINT n, const D3D11_RECT *v) { if (on() && n) fprintf(lg, " tijera %ld,%ld-%ld,%ld\n", v->left, v->top, v->right, v->bottom); cv0->RSSetScissorRects(t, n, v); }
static void STDMETHODCALLTYPE c_clr(ID3D11DeviceContext *t, ID3D11RenderTargetView *v, const FLOAT c[4]) { if (on()) fprintf(lg, "CLEAR %p %g %g %g %g\n", v, c[0], c[1], c[2], c[3]); cv0->ClearRenderTargetView(t, v, c); }
static void STDMETHODCALLTYPE c_cpy(ID3D11DeviceContext *t, ID3D11Resource *d, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource *s, UINT ss, const D3D11_BOX *b) {
    fprintf(lg, "COPIA %p <- %p (f%d)\n", d, s, frame); cv0->CopySubresourceRegion(t, d, ds, x, y, z, s, ss, b); }

void h2_d3d_hook(ID3D11Device *d, ID3D11DeviceContext *c) {
    const char *e = getenv("H2_D3D");
    if (!e || !d || !c || lg) return;
    while (*e && nwant < 16) { want[nwant++] = (int)strtol(e, (char **)&e, 10); if (*e == ',') e++; else break; }
    extern char h2_start_dir[MAX_PATH];
    snprintf(dir, sizeof dir, "%.200s\\d3d", h2_start_dir); CreateDirectoryA(dir, NULL);
    char f[MAX_PATH + 16]; snprintf(f, sizeof f, "%s\\log.txt", dir); lg = fopen(f, "w");
    if (!lg) return;
    dv0 = d->lpVtbl; copy_vt(dvb, dv0); cv0 = c->lpVtbl; copy_vt(cvb, cv0);
    dv.CreateVertexShader = d_vs; dv.CreatePixelShader = d_ps; dv.CreateInputLayout = d_il; dv.CreateBuffer = d_buf;
    dv.CreateTexture2D = d_tex; dv.CreateShaderResourceView = d_srv; dv.CreateRenderTargetView = d_rtv; dv.CreateBlendState = d_bs;
    dv.CreateRasterizerState = d_rs; dv.CreateDepthStencilState = d_ds; dv.CreateSamplerState = d_sa;
    cv.VSSetShader = c_vss; cv.PSSetShader = c_pss; cv.IASetInputLayout = c_il; cv.IASetVertexBuffers = c_vb;
    cv.IASetPrimitiveTopology = c_top; cv.PSSetShaderResources = c_srv; cv.PSSetSamplers = c_sa; cv.VSSetConstantBuffers = c_vcb;
    cv.PSSetConstantBuffers = c_pcb; cv.UpdateSubresource = c_upd; cv.Map = c_map; cv.Draw = c_draw; cv.DrawIndexed = c_di;
    cv.OMSetRenderTargets = c_om; cv.OMSetBlendState = c_bs; cv.RSSetState = c_rs; cv.OMSetDepthStencilState = c_dss;
    cv.RSSetViewports = c_vp; cv.RSSetScissorRects = c_sc; cv.ClearRenderTargetView = c_clr; cv.CopySubresourceRegion = c_cpy;
    d->lpVtbl = &dv; c->lpVtbl = &cv;
}
