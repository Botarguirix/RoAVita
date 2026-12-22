/* Arnes de PC (H2): ver lo que dibuja el juego traducido sin depender de capturas de pantalla.
   Al arrancar se crea una swap chain de prueba en una ventana oculta y se cambia la entrada de
   Present (indice 8) de su tabla virtual, que vive en dxgi.dll y comparten todas las swap chains del
   proceso: asi tambien pasa por aqui la del juego. En algunos fotogramas se copia el backbuffer a una
   textura de lectura y se guarda como BMP de 32 bits en <carpeta de arranque>/frames/. */
#define COBJMACROS
#define CINTERFACE
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <mmsystem.h>
#include "../x86rt.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

void h2_log(const char *fmt, ...);

typedef HRESULT (STDMETHODCALLTYPE *present_fn)(IDXGISwapChain *, UINT, UINT);
static present_fn real_present;
static char frames_dir[MAX_PATH];
static volatile LONG nframes;

static void save_bmp(const char *path, const uint8_t *px, UINT pitch, UINT w, UINT h, int bgr) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    uint32_t sz = 54 + w * h * 4;
    uint8_t hd[54] = {'B', 'M'};
    memcpy(hd + 2, &sz, 4); hd[10] = 54; hd[14] = 40;
    int32_t ww = (int32_t)w, hh = -(int32_t)h;  /* de arriba abajo */
    memcpy(hd + 18, &ww, 4); memcpy(hd + 22, &hh, 4); hd[26] = 1; hd[28] = 32;
    fwrite(hd, 1, 54, f);
    uint8_t *row = malloc(w * 4);
    for (UINT y = 0; y < h; y++) {
        const uint8_t *s = px + (size_t)y * pitch;
        for (UINT x = 0; x < w; x++) {  /* BMP quiere B,G,R,A */
            row[4 * x + 0] = bgr ? s[4 * x + 0] : s[4 * x + 2];
            row[4 * x + 1] = s[4 * x + 1];
            row[4 * x + 2] = bgr ? s[4 * x + 2] : s[4 * x + 0];
            row[4 * x + 3] = 255;
        }
        fwrite(row, 1, w * 4, f);
    }
    free(row); fclose(f);
}

static void dump(IDXGISwapChain *sc, LONG n) {
    ID3D11Texture2D *bb = NULL, *st = NULL; ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb))) { h2_log("present %ld: GetBuffer falla\n", n); return; }
    D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(bb, &d);
    ID3D11Texture2D_GetDevice(bb, &dev); ID3D11Device_GetImmediateContext(dev, &ctx);
    UINT samples = d.SampleDesc.Count;
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    d.SampleDesc.Count = 1; d.SampleDesc.Quality = 0; d.MipLevels = 1; d.ArraySize = 1;
    if (SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &d, NULL, &st))) {
        if (samples > 1) ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource *)st, 0, (ID3D11Resource *)bb, 0, d.Format);
        else ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)bb);
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
            char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\frame_%05ld.bmp", frames_dir, n);
            int bgr = d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            save_bmp(p, m.pData, m.RowPitch, d.Width, d.Height, bgr);
            ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0);
            h2_log("present %ld: %ux%u formato %u -> %s\n", n, d.Width, d.Height, (unsigned)d.Format, p);
        }
        ID3D11Texture2D_Release(st);
    }
    ID3D11DeviceContext_Release(ctx); ID3D11Device_Release(dev); ID3D11Texture2D_Release(bb);
}

/* Teclas programadas (sin nadie delante): H2_KEYS="900:0D,1200:28,..." = fotograma:codigo virtual en
   hexadecimal. En ese fotograma se manda WM_KEYDOWN a la ventana de la swap chain y 6 despues WM_KEYUP.
   H2_DUMP=n: guardar un fotograma cada n (por defecto la lista fija de abajo). */
/* Formato ampliado: fotograma:codigo[:duracion en fotogramas] (por defecto 6). */
static struct { LONG f; UINT vk; LONG hold; } keys[256];
static int nkeys, dump_every;
volatile uint8_t h2_keys_down[256];  /* lo ven GetKeyState/GetAsyncKeyState (h2.c) */
static void keys_init(void) {
    const char *e = getenv("H2_KEYS");
    while (e && *e && nkeys < 256) {
        long f, hold = 6; unsigned vk; int used;
        if (sscanf(e, "%ld:%x%n", &f, &vk, &used) != 2) break;
        e += used;
        if (*e == ':') { int u2; if (sscanf(e + 1, "%ld%n", &hold, &u2) == 1) e += 1 + u2; }
        keys[nkeys].f = f; keys[nkeys].vk = vk; keys[nkeys].hold = hold; nkeys++;
        if (*e == ',') e++;
    }
    if (getenv("H2_DUMP")) dump_every = atoi(getenv("H2_DUMP"));
    h2_log("present: %d teclas programadas, volcado cada %d\n", nkeys, dump_every);
}
static void keys_frame(IDXGISwapChain *sc, LONG n) {
    for (int i = 0; i < nkeys; i++) {
        int down = keys[i].f == n, up = keys[i].f + keys[i].hold == n;
        if (!down && !up) continue;
        h2_keys_down[keys[i].vk & 255] = down; { extern volatile uint32_t rt_input_edge; rt_input_edge = 1; }
        DXGI_SWAP_CHAIN_DESC d; IDXGISwapChain_GetDesc(sc, &d);
        UINT vsc = MapVirtualKeyA(keys[i].vk, MAPVK_VK_TO_VSC);
        LPARAM lp = 1 | (vsc << 16) | (up ? (3u << 30) : 0);
        PostMessageA(d.OutputWindow, up ? WM_KEYUP : WM_KEYDOWN, keys[i].vk, lp);
        h2_log("present %ld: tecla %02x %s\n", n, keys[i].vk, up ? "suelta" : "pulsada");
    }
}

/* H2_PROF="desde:hasta" (fotogramas): cada ms se para el hilo del juego y se guardan EIP y las direcciones de
   codigo que hay en su pila (las primeras son quien llama). Sale en prof.bin: 16 uint32 por muestra, relativos
   al exe. tools/h2/prof.py los junta por funcion con rivals_h2.map. */
#define PROF_MAX 600000  /* 38 MB: el banco entero */
static volatile LONG prof_on; static HANDLE prof_thr; static uint32_t (*prof_s)[16]; static volatile LONG prof_n;
static DWORD WINAPI prof_run(LPVOID x) {
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL); (void)x;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt); uint32_t lo = s->VirtualAddress, hi = lo + s->Misc.VirtualSize;
    timeBeginPeriod(1);
    while (prof_on) {
        Sleep(1);
        if (prof_n >= PROF_MAX) break;
        SuspendThread(prof_thr);
        CONTEXT c; c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(prof_thr, &c)) {
            uint32_t *o = prof_s[prof_n]; int k = 1; MEMORY_BASIC_INFORMATION m; memset(o, 0, 64);
            o[0] = c.Eip - (uint32_t)base;
            if (VirtualQuery((void *)c.Esp, &m, sizeof m) && m.State == MEM_COMMIT) {
                uint32_t *e = (uint32_t *)((uint8_t *)m.BaseAddress + m.RegionSize);
                for (uint32_t *q = (uint32_t *)c.Esp; q < e && q < (uint32_t *)c.Esp + 1500 && k < 13; q++) {
                    uint32_t r = *q - (uint32_t)base;
                    if (r > lo + 8 && r < hi && (base[r - 5] == 0xE8 || (base[r - 2] == 0xFF && (base[r - 1] & 0x38) == 0x10))) o[k++] = r;
                }
            }
            {   /* o[13]: linea; o[14], o[15]: nombres (sin reubicar) del script en marcha y del evento de objeto que lo empezo */
                uint32_t q = LD32(D(0x604a560u)), top = q, root = 0; int g = 0;
                for (; q && g < 200 && !IsBadReadPtr(P(q), 12); g++) { root = q; q = LD32(q); }
                o[14] = top && root ? LD32(top + 4) - g_delta : 0; o[13] = top && !IsBadReadPtr(P(top), 12) ? LD32(top + 8) : 0;  /* o[13]: su linea de GML */ o[15] = root ? LD32(root + 4) - g_delta : 0;
            }
            prof_n++;
        }
        ResumeThread(prof_thr);
    }
    return 0;
}
static void prof_frame(LONG n) {
    static int from = -1, to; const char *e = getenv("H2_PROF");
    if (from < 0) { from = 0; if (e) sscanf(e, "%d:%d", &from, &to); }
    if (!from) return;
    if (n == from) {
        prof_s = calloc(PROF_MAX, 64);
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &prof_thr, 0, FALSE, DUPLICATE_SAME_ACCESS);
        prof_on = 1; CloseHandle(CreateThread(NULL, 0, prof_run, NULL, 0, NULL));
    } else if (n == to || (n > from && n < to && (n - from) % 6000 == 0)) {  /* tambien cada 6000: el arnes suele acabar por tiempo */
        if (n == to) { prof_on = 0; Sleep(20); }
        char p[MAX_PATH + 16]; snprintf(p, sizeof p, "%s/../prof.bin", frames_dir); LONG k = prof_n;
        FILE *f = fopen(p, "wb"); if (f) { fwrite(prof_s, 64, k, f); fclose(f); }
        h2_log("prof: %ld muestras en %d fotogramas\n", k, n - from);
    }
}

/* tabla de funciones integradas de GameMaker (nombre y direccion sin reubicar) a builtins.txt */

static void h2_builtins(void) {
    char p[MAX_PATH + 24]; snprintf(p, sizeof p, "%s/../builtins.txt", frames_dir);
    uint32_t tab = LD32(D(0x6063B90u)); FILE *f = tab ? fopen(p, "w") : NULL;
    for (uint32_t i = 0; f && i < 4000; i++) {
        const char *c = P(tab + i * 0x4Cu); if (IsBadReadPtr(c, 0x4C) || c[0] < 32 || c[0] > 126) break;
        uint32_t w[3]; memcpy(w, c + 0x40, 12); fprintf(f, "%u %.63s %x %x %x\n", i, c, w[0] - g_delta, w[1], w[2]);
    }
    if (f) fclose(f);
}
static HRESULT STDMETHODCALLTYPE hook_present(IDXGISwapChain *sc, UINT sync, UINT flags) {
    LONG n = InterlockedIncrement(&nframes);
#ifdef CUENTA
    { extern void cnt_dump(long); cnt_dump(n); }  /* veces que pasa por cada linea de C (work/tmp/cnt.c) */
#endif
    if (n == 300) h2_builtins();
    { extern int rt_turnos; if (n == 1 && getenv("H2_TURNOS")) rt_turnos = atoi(getenv("H2_TURNOS")); }
    if (n % 600 == 0) { extern uint32_t g_turn_n[4]; h2_log("turnos: sala %d, %u hechos, %u ahorrados, %u cambios, %u fotogramas con todos\n", LD32(D(0x6066780u)), g_turn_n[0], g_turn_n[1], g_turn_n[2], g_turn_n[3]); }
    { static int a, c; extern void h2_leak(int); const char *e = getenv("H2_LEAK"); if (e && !a) sscanf(e, "%d:%d", &a, &c); if (a && n == a) h2_leak(0); if (a && n == c) h2_leak(1); }
    if (n % 300 == 0) h2_log("memoria de GameMaker en %ld: %u KiB en %u bloques\n", n, LD32(D(0x605b230u)) >> 10, LD32(D(0x605b23cu)));
    if (n % 600 == 0) { extern unsigned char g_cov[]; const char *e = getenv("H2_COV"); FILE *o = e ? fopen(e, "wb") : NULL; if (o) { fwrite(g_cov, 1, 32u << 20, o); fclose(o); } }
    if (n == 1 || n % 600 == 0) h2_log("present: %ld fotogramas; muestras de prof %ld\n", n, prof_n);
#ifdef CMP_QUAD
    if (n % 600 == 0) { extern uint32_t g_quad_n[2]; h2_log("QUADCMP: %u iguales, %u distintos\n", g_quad_n[0] - g_quad_n[1], g_quad_n[1]); }
#endif
    if (n % 600 == 0) { extern uint32_t g_ev_n[4], g_adv_n[3], g_outl_n[3], g_strm_n[3]; h2_log("medidas de texto: %u repetidas, %u hechas, %u distintas\n", g_strm_n[0], g_strm_n[1], g_strm_n[2]); extern uint32_t g_capas_n[2]; h2_log("capas: %u recorridas, %u ahorradas\n", g_capas_n[0], g_capas_n[1]); h2_log("bordes: %u repetidos, %u hechos, %u no\n", g_outl_n[0], g_outl_n[1], g_outl_n[2]); h2_log("eventos: %u directos, %u por el motor, %u sin evento; %u imagenes; event_user: %u si, %u ahorrados, %u vueltas mal contadas\n", g_ev_n[0], g_ev_n[1], g_ev_n[2], g_ev_n[3], g_adv_n[0], g_adv_n[1], g_adv_n[2]); }
    if (n % 600 == 0) { extern uint32_t g_str_n[3]; h2_log("textos constantes: %u compartidos, %u creados, %u cambiados\n", g_str_n[0], g_str_n[1], g_str_n[2]); extern uint32_t g_ap_hit, g_ap_new; h2_log("arrays de 4: %u reusados, %u pedidos\n", g_ap_hit, g_ap_new); extern uint32_t g_igr_n[2]; h2_log("is_gameplay_room: %u guardados, %u llamadas\n", g_igr_n[0], g_igr_n[1]); extern uint32_t g_gt_n[3]; h2_log("gtxt: %u guardados, %u llamadas, %u distintos\n", g_gt_n[0], g_gt_n[1], g_gt_n[2]); extern uint32_t g_vg_n[2]; h2_log("var_get: %u nativas, %u originales\n", g_vg_n[0], g_vg_n[1]); }
    { /* H2_LENTO=ms: cada imagen tarda al azar hasta ms de mas (prueba de que el banco no depende del tiempo); H2_FIJO=1: 1 paso de partida por imagen */
      static int lento = -1, fijo; extern int rt_adv_cap, rt_adv_n; if (lento < 0) { const char *e = getenv("H2_LENTO"); lento = e ? atoi(e) : 0; fijo = getenv("H2_FIJO") != NULL; srand(GetTickCount()); }
      if (lento) Sleep(rand() % (lento + 1));
      if (fijo) { rt_adv_cap = 1; rt_adv_n = 0; } }
    keys_frame(sc, n); prof_frame(n);
    { extern volatile int h2_shot; extern char h2_start_dir[]; if (h2_shot) { char a[MAX_PATH + 32], b[MAX_PATH + 32]; dump(sc, 0);
        snprintf(a, sizeof a, "%s\\frame_00000.bmp", frames_dir); snprintf(b, sizeof b, "%s\\captura.bmp", h2_start_dir); { extern int h2_fighters(void); h2_log("captura: sala %u, %d luchadores\n", LD32(D(0x6066780u)), h2_fighters()); } MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING); h2_shot = 0; } }
    if (dump_every ? n % dump_every == 0 :
        (n == 30 || n == 120 || n == 300 || n == 600 || (n % 900 == 0 && n <= 9000))) dump(sc, n);
    { extern void h2_d3d_frame(int); static int tb = -1; if (tb < 0) tb = getenv("H2_TURBO") != NULL; HRESULT r = real_present(sc, tb ? 0 : sync, flags); h2_d3d_frame((int)n); return r; }
}

void h2_present_init(void) {
    keys_init();
    GetCurrentDirectoryA(MAX_PATH, frames_dir);
    strcat(frames_dir, "\\frames");
    CreateDirectoryA(frames_dir, NULL);
    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "h2_dummy";
    RegisterClassA(&wc);
    HWND w = CreateWindowA("h2_dummy", "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, wc.hInstance, NULL);
    DXGI_SWAP_CHAIN_DESC sd = {0};
    sd.BufferCount = 1; sd.BufferDesc.Width = 64; sd.BufferDesc.Height = 64;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = w; sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
    IDXGISwapChain *sc = NULL; ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION,
                                               &sd, &sc, &dev, NULL, &ctx);
    if (FAILED(hr)) { h2_log("present: no se pudo crear la swap chain de prueba (%08lx)\n", hr); return; }
    void **vt = *(void ***)sc;
    DWORD old;
    VirtualProtect(&vt[8], sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    real_present = (present_fn)vt[8];
    vt[8] = (void *)hook_present;
    VirtualProtect(&vt[8], sizeof(void *), old, &old);
    h2_log("present: interceptado (tabla %p), fotogramas en %s\n", (void *)vt, frames_dir);
    IDXGISwapChain_Release(sc); ID3D11DeviceContext_Release(ctx); ID3D11Device_Release(dev);
    DestroyWindow(w);
}
unsigned char g_cov[32u << 20];  /* cobertura por bloque (cold.py); se guarda en el archivo H2_COV */
