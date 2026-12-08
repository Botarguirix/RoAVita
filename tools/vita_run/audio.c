/* Sonido propio: sustituye las funciones audio_* de GameMaker (FN en rt_engine.c). Los datos salen de
   ux0:data/rivals/sonido.pak (tools/sndpack.py); sin el, el juego va mudo como antes.
   Tres hilos y ningun cerrojo; cada voz (V[i].st) tiene un dueno segun su estado:
     0 libre (juego) -> 1 pedida (cargador) -> 2 suena (mezclador) -> 3 acabada (cargador) -> 0
   El juego solo escribe ordenes (stop, ganancia, tono, posicion). Mezclador y cargador, en el nucleo 2.
   Efectos: ADPCM en una cache de paginas de 4 KiB. Musica: OGG descomprimido a un anillo por el cargador. */
#pragma GCC optimize("O2")
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <psp2/audioout.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <vorbis/vorbisfile.h>
#include "vr.h"
void vr_path(const char *win, char *out, int max);

#define NV 48          /* voces */
#define NM 4           /* musicas a la vez */
#define NX 8           /* archivos de audio_create_stream */
#define BL 512         /* muestras por bloque: 11,6 ms a 44100 Hz */
#define RING 32768u    /* muestras del anillo de una musica (0,74 s) */
#define PG 4096
#define IDV 400000     /* las voces; los streams, IDX + k */
#define IDX 300000
#define MB() __sync_synchronize()

typedef struct { uint32_t type, off, len, hz, n, ch; float vol; uint32_t grp; } snd_t;
typedef struct { volatile float g, tgt, rate; } fade_t;  /* rate: por bloque */
typedef struct { int used; float p[3], ref, max, fac; } emit_t;
typedef struct { int pos, idx; uint16_t page; uint32_t at; int half; } adp_t;  /* at: nibble */
typedef struct {
    volatile int st, stop; int id, snd, loop, prio, em; uint32_t seq;
    fade_t g; volatile float pitch; emit_t own; uint64_t t0;
    volatile int seek; volatile uint32_t played;     /* muestras de origen */
    adp_t a[2]; int16_t s0[2]; uint32_t frac; float l, r; int fresh; struct mus *m;
} voice_t;
typedef struct mus { int used, open, snd, loop; OggVorbis_File vf; SceUID fd; uint32_t base, len, pos; int ch;
    int16_t *ring; volatile uint32_t w, rd; volatile int eof; } mus_t;

static snd_t *S; static char (*NAME)[40]; static int ns; static SceUID pak = -1, sem = -1;
static voice_t V[NV]; static mus_t M[NM]; static fade_t *AG; static emit_t E[64];
static char xf[NX][256]; static snd_t XS[NX];
static float lis[3]; static int model; static uint32_t seq;
static uint8_t *pages; static int npg; static uint16_t *pnext, pfree; static int nfree;
static uint16_t *first; static uint32_t *lru, clk;       /* por sonido: pagina+1, ultimo uso */
/* cuentas para el registro */
static uint32_t c_play, c_drop, c_load, c_evict, c_cut, c_clip, c_mix_us, c_mix_max, c_blk, c_lat, c_calls, c_call_us, c_vmax, c_fail, c_late;

static snd_t *sget(int i) { return i >= 0 && i < ns ? &S[i] : i >= IDX && i < IDX + NX && xf[i - IDX][0] ? &XS[i - IDX] : NULL; }
static fade_t *again(int i) { return i >= 0 && i < ns ? &AG[i] : i >= IDX && i < IDX + NX ? &AG[ns + i - IDX] : NULL; }
static voice_t *vget(int id) { if (id < IDV) return NULL; voice_t *v = &V[(id - IDV) % NV]; return v->st && !v->stop && v->st != 3 && v->id == id ? v : NULL; }

/* ---- cargador ---- */
static size_t o_read(void *p, size_t s, size_t n, void *u) {
    mus_t *m = u; uint32_t k = s * n; if (k > m->len - m->pos) k = m->len - m->pos; if (!k || !s) return 0;
    int r = sceIoPread(m->fd, p, k, m->base + m->pos); if (r <= 0) return 0; m->pos += r; return r / s;
}
static int o_seek(void *u, ogg_int64_t o, int w) { mus_t *m = u; o += w == SEEK_CUR ? m->pos : w == SEEK_END ? m->len : 0; if (o < 0 || o > m->len) return -1; m->pos = (uint32_t)o; return 0; }
static long o_tell(void *u) { return ((mus_t *)u)->pos; }
static void m_close(mus_t *m) { if (m->open) ov_clear(&m->vf); if (m->fd >= 0 && m->fd != pak) sceIoClose(m->fd); m->open = m->used = 0; m->fd = -1; }
static mus_t *m_open(int id, int loop) {
    mus_t *m = NULL; for (int i = 0; i < NM && !m; i++) if (!M[i].used) m = &M[i];
    if (!m) return NULL;
    snd_t *s = sget(id); if (!s) return NULL;
    if (!m->ring && !(m->ring = malloc(RING * 4))) return NULL;
    m->used = 1; m->open = 0; m->snd = id; m->loop = loop; m->pos = 0; m->w = m->rd = 0; m->eof = 0;
    if (id < IDX) { m->fd = pak; m->base = s->off; m->len = s->len; }
    else { m->fd = sceIoOpen(xf[id - IDX], SCE_O_RDONLY, 0); m->base = 0; m->len = m->fd >= 0 ? (uint32_t)sceIoLseek(m->fd, 0, SCE_SEEK_END) : 0; }
    ov_callbacks cb = {o_read, o_seek, NULL, o_tell};
    if (m->fd < 0 || ov_open_callbacks(m, &m->vf, NULL, 0, cb) < 0) { m_close(m); return NULL; }
    m->open = 1; m->ch = ov_info(&m->vf, -1)->channels; if (m->ch > 2) { m_close(m); return NULL; }
    return m;
}
/* un trozo mas de musica; 1 si hizo algo */
static int m_fill(mus_t *m) {
    if (m->eof || RING - (m->w - m->rd) < 2048) return 0;
    int16_t t[2048]; int sec, r = ov_read(&m->vf, (char *)t, sizeof t, 0, 2, 1, &sec);
    if (r == OV_HOLE) return 1;
    if (r <= 0) { if (r == 0 && m->loop && ov_pcm_tell(&m->vf) > 0) { if (ov_pcm_seek(&m->vf, 0) == 0) return 1; } MB(); m->eof = 1; return 0; }
    int n = r / 2 / m->ch; uint32_t w = m->w;
    for (int i = 0; i < n; i++, w++) { int16_t *d = m->ring + (w & (RING - 1)) * 2; d[0] = t[i * m->ch]; d[1] = t[i * m->ch + m->ch - 1]; }
    MB(); m->w = w; return 1;
}
static int playing(int snd) { for (int i = 0; i < NV; i++) if (V[i].st >= 2 && V[i].snd == snd) return 1; return 0; }
static int s_load(int id) {
    if (first[id]) { lru[id] = ++clk; return 1; }
    snd_t *s = &S[id]; int need = (s->len + PG - 1) / PG; if (need > npg || !need) return 0;
    while (nfree < need) {
        int b = -1; for (int i = 0; i < ns; i++) if (first[i] && (b < 0 || lru[i] < lru[b]) && !playing(i)) b = i;
        if (b < 0) return 0;
        for (uint16_t p = first[b]; p;) { uint16_t q = pnext[p]; pnext[p] = pfree; pfree = p; nfree++; p = q; }
        first[b] = 0; c_evict++;
    }
    uint16_t *link = &first[id];
    for (int k = 0; k < need; k++) {
        uint16_t p = pfree; pfree = pnext[p]; nfree--; *link = p; pnext[p] = 0; link = &pnext[p];
    }
    uint16_t p = first[id];  /* las paginas seguidas, de una lectura */
    for (int k = 0; k < need;) {
        int q = 1; uint16_t a = p; while ((p = pnext[p]) && p == a + q && q < 32) q++;
        uint32_t l = s->len - k * PG; if (l > (uint32_t)q * PG) l = q * PG;
        if (sceIoPread(pak, pages + (a - 1) * PG, l, s->off + k * PG) != (int)l) memset(pages + (a - 1) * PG, 0, q * PG);
        k += q;
    }
    lru[id] = ++clk; c_load++; return 1;
}
static void a_reset(voice_t *v) {
    snd_t *s = &S[v->snd]; memset(v->a, 0, sizeof v->a);
    v->a[0].page = first[v->snd];
    if (s->ch == 2) { uint32_t h = s->len / 2; uint16_t p = first[v->snd]; for (uint32_t k = h / PG; k; k--) p = pnext[p]; v->a[1].page = p; v->a[1].at = (h % PG) * 2; }
}
static int loader(SceSize n, void *u) {
    (void)n; (void)u;
    for (;;) {
        int busy = 0; uint8_t rdy[NV] = {0};  /* las musicas pedidas a la vez (entrada y bucle) arrancan juntas */
        for (int i = 0; i < NV; i++) {
            voice_t *v = &V[i];
            if (v->st == 3) { if (v->m) { m_close(v->m); v->m = NULL; } MB(); v->st = 0; }
            else if (v->st == 2 && v->m && v->seek >= 0) {  /* el mezclador, en el mismo nucleo y con mas prioridad, no puede estar a medias */
                mus_t *m = v->m; int p = v->seek; if (ov_pcm_seek(&m->vf, p) == 0) { m->w = m->rd = 0; m->eof = 0; v->played = p; m_fill(m); }
                MB(); if (v->seek == p) v->seek = -1; busy = 1;
            }
            else if (v->st == 1 && !rdy[i]) {
                MB(); if (v->stop) { v->st = 0; continue; }
                snd_t *s = sget(v->snd); int ok = 0;
                if (s && s->type == 1) { if ((ok = s_load(v->snd))) a_reset(v); }
                else if (s && s->type == 2 && (v->m = m_open(v->snd, v->loop))) { ok = 1; if (v->seek >= 0) { ov_pcm_seek(&v->m->vf, v->seek); v->played = v->seek; v->seek = -1; } for (int k = 0; k < 4; k++) m_fill(v->m); }
                if (!ok) c_fail++; else { uint32_t l = (uint32_t)(sceKernelGetProcessTimeWide() - v->t0); if (l > c_lat) c_lat = l; }
                busy = 1; if (ok && v->m) { rdy[i] = 1; i = -1; continue; }
                MB(); v->st = ok ? 2 : 0;
            }
        }
        MB(); for (int i = 0; i < NV; i++) if (rdy[i]) V[i].st = 2;
        for (int i = 0; i < NM; i++) if (M[i].open && m_fill(&M[i])) { busy = 1; }
        if (!busy) { SceUInt t = 8000; sceKernelWaitSema(sem, 1, &t); }
    }
    return 0;
}

/* ---- mezclador ---- */
static const int16_t STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int8_t IDX4[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static void adpcm(adp_t *a, int16_t *d, int n) {
    int x = a->pos, ix = a->idx; uint32_t at = a->at; uint16_t pg = a->page;
    while (n--) {
        if (at == PG * 2) { at = 0; pg = pnext[pg]; }
        if (!pg) { *d++ = 0; continue; }
        int b = pages[(pg - 1) * PG + (at >> 1)], q = at & 1 ? b & 15 : b >> 4, s = STEP[ix], dif = s >> 3; at++;
        if (q & 4) dif += s; if (q & 2) dif += s >> 1; if (q & 1) dif += s >> 2;
        x += q & 8 ? -dif : dif; x = x > 32767 ? 32767 : x < -32768 ? -32768 : x;
        ix += IDX4[q & 7]; ix = ix < 0 ? 0 : ix > 88 ? 88 : ix; *d++ = (int16_t)x;
    }
    a->pos = x; a->idx = ix; a->at = at; a->page = pg;
}
static void fade(fade_t *f) { if (f->rate == 0) return; float g = f->g + f->rate, t = f->tgt; if (f->rate > 0 ? g >= t : g <= t) { g = t; f->rate = 0; } f->g = g; }
static void space(const emit_t *e, float *l, float *r) {
    float dx = e->p[0] - lis[0], dy = e->p[1] - lis[1], dz = e->p[2] - lis[2], d = sqrtf(dx * dx + dy * dy + dz * dz), k = 1, D_ = d;
    if (model == 2 || model == 4 || model == 6) { if (D_ < e->ref) D_ = e->ref; if (D_ > e->max) D_ = e->max; }
    if (model == 1 || model == 2) { float q = e->ref + e->fac * (D_ - e->ref); k = q > 0 ? e->ref / q : 1; }
    else if (model == 3 || model == 4) k = e->max > e->ref ? 1 - e->fac * (D_ - e->ref) / (e->max - e->ref) : 1;
    else if (model >= 5 && e->ref > 0 && D_ > 0) k = powf(D_ / e->ref, -e->fac);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    float p = 0.7f * dx / sqrtf(d * d + 250.0f * 250.0f);  /* todo esta en z = 0: con el angulo puro saltaria de un lado al otro */
    *l = k * sqrtf((1 - p) * 0.5f) * 1.2f; *r = k * sqrtf((1 + p) * 0.5f) * 1.2f;
}
static int16_t src[2][BL * 4 + 4]; static int32_t acc[BL * 2];
static void mix_voice(voice_t *v) {
    if (v->m && v->seek >= 0 && !v->stop) return;  /* el cargador esta saltando */
    if (v->stop && v->fresh) { v->st = 3; return; }  /* parada antes de sonar */
    snd_t *s = sget(v->snd); if (!s) { v->st = 3; return; }
    fade_t *ag = again(v->snd); fade(&v->g);
    float g = v->g.g * (ag ? ag->g : 1), l = 1, r = 1; if (g < 0) g = 0;
    if (v->em >= 0) space(&E[v->em], &l, &r); else if (v->em == -2) space(&v->own, &l, &r);
    l *= g; r *= g; if (v->stop) l = r = 0;
    if (l > 4) l = 4; if (r > 4) r = 4;
    float pt = v->pitch; uint32_t st = (uint32_t)(pt * s->hz / 44100.0f * 65536.0f); if (st > 4u << 16) st = 4u << 16; if (st < 256) st = 256;
    uint32_t tot = v->frac + st * BL; int need = tot >> 16, end = 0, two = 0;
    src[0][0] = v->s0[0]; src[1][0] = v->s0[1];
    if (v->m) {
        mus_t *m = v->m; two = 1; uint32_t eof = m->eof; MB(); uint32_t av = m->w - m->rd, n = av < (uint32_t)need ? av : (uint32_t)need, rd = m->rd;
        for (uint32_t i = 0; i < n; i++, rd++) { int16_t *q = m->ring + (rd & (RING - 1)) * 2; src[0][i + 1] = q[0]; src[1][i + 1] = q[1]; }
        for (int i = n; i < need; i++) src[0][i + 1] = src[1][i + 1] = 0;
        MB(); m->rd = rd; v->played += n; if ((int)n < need) { if (eof) end = 1; else c_cut++; }
    } else {
        two = s->ch == 2; int k = 0;
        if (v->seek >= 0) { uint32_t t = v->seek; v->seek = -1; a_reset(v); v->played = 0; if (t > s->n) t = s->n; while (t) { int q = t > BL * 4 ? BL * 4 : (int)t; for (int c = 0; c <= two; c++) adpcm(&v->a[c], src[c] + 1, q); v->played += q; t -= q; } }
        while (k < need) {
            int q = s->n - v->played; if (q > need - k) q = need - k;
            for (int c = 0; c <= two; c++) adpcm(&v->a[c], src[c] + 1 + k, q);
            k += q; v->played += q;
            if (v->played >= s->n) { if (!v->loop || !s->n) { end = 1; break; } a_reset(v); v->played = 0; }
        }
        for (; k < need; k++) src[0][k + 1] = src[1][k + 1] = 0;
    }
    if (v->fresh) { v->l = l; v->r = r; v->fresh = 0; }
    int32_t L = (int32_t)(v->l * 4096), R = (int32_t)(v->r * 4096), dL = ((int32_t)(l * 4096) - L) * 16 / BL, dR = ((int32_t)(r * 4096) - R) * 16 / BL; L *= 16; R *= 16;
    uint32_t f = v->frac; const int16_t *a = src[0], *b = two ? src[1] : src[0];
    if ((L | R | dL | dR) != 0) for (int i = 0; i < BL; i++, f += st, L += dL, R += dR) {
        uint32_t p = f >> 16; int w = (f & 65535) >> 2, x = a[p] + (((a[p + 1 <= (uint32_t)need ? p + 1 : p] - a[p]) * w) >> 14), y = x;
        if (two) y = b[p] + (((b[p + 1 <= (uint32_t)need ? p + 1 : p] - b[p]) * w) >> 14);
        acc[2 * i] += (x * (L >> 4)) >> 12; acc[2 * i + 1] += (y * (R >> 4)) >> 12;
    }
    v->l = l; v->r = r; v->frac = tot & 65535; v->s0[0] = src[0][need]; v->s0[1] = src[1][need];
    if (end || v->stop) { MB(); v->st = 3; }
}
static int mixer(SceSize n, void *u) {
    (void)n; (void)u; static int16_t out[2][BL * 2] __attribute__((aligned(64))); int k = 0;
    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, BL, 44100, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0) { c_late = (uint32_t)port; return 0; }
    for (;; k ^= 1) {
        uint64_t t = sceKernelGetProcessTimeWide(); uint32_t nv = 0;
        memset(acc, 0, sizeof acc); for (int i = 0; i < ns + NX; i++) fade(&AG[i]);
        for (int i = 0; i < NV; i++) if (V[i].st == 2) { MB(); mix_voice(&V[i]); nv++; }
        /* limitador: baja el volumen del bloque que se pasaria y lo recupera en medio segundo */
        static float lim = 1; int32_t pk = 1; for (int i = 0; i < BL * 2; i++) { int32_t x = acc[i] < 0 ? -acc[i] : acc[i]; if (x > pk) pk = x; }
        float to = lim + 0.02f > 1 ? 1 : lim + 0.02f; if (to * pk > 32000) { to = 32000.0f / pk; c_clip++; }
        float q = lim > to && lim * pk > 32767 ? to : lim, dq = (to - q) / BL; lim = to;
        for (int i = 0; i < BL; i++, q += dq) { out[k][2 * i] = (int16_t)(acc[2 * i] * q); out[k][2 * i + 1] = (int16_t)(acc[2 * i + 1] * q); }
        uint32_t d = (uint32_t)(sceKernelGetProcessTimeWide() - t); c_mix_us += d; if (d > c_mix_max) c_mix_max = d; c_blk++; if (nv > c_vmax) c_vmax = nv;
        sceAudioOutOutput(port, out[k]);
    }
    return 0;
}

/* ---- lo que llama el juego ---- */
void vr_snd_init(void) {
    pak = sceIoOpen("ux0:data/rivals/sonido.pak", SCE_O_RDONLY, 0);
    uint32_t h[2]; if (pak < 0 || sceIoRead(pak, h, 8) != 8 || h[0] != 0x32535652u || h[1] > 4000) { vr_log("sonido: falta sonido.pak o no es RVS2; sin sonido\n"); if (pak >= 0) sceIoClose(pak); pak = -1; return; }
    int n = h[1]; S = malloc(n * sizeof *S); NAME = malloc(n * 40); AG = calloc(n + NX, sizeof *AG); first = calloc(n, 2); lru = calloc(n, 4);
    SceUID m = -1; for (npg = 1024; npg >= 256 && m < 0; npg /= 2) m = sceKernelAllocMemBlock("rivals_sonido", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, npg * PG, NULL);
    npg *= 2; void *b = NULL;
    if (m < 0 || sceKernelGetMemBlockBase(m, &b) < 0 || !S || !NAME || !AG || !first || !lru || !(pnext = calloc(npg + 1, 2)) || sceIoRead(pak, S, n * 32) != n * 32 || sceIoRead(pak, NAME, n * 40) != n * 40) { vr_log("sonido: sin memoria o pak roto\n"); return; }
    pages = b; for (int i = npg; i; i--) { pnext[i] = pfree; pfree = i; } nfree = npg;
    for (int i = 0; i < n + NX; i++) AG[i].g = i < n ? S[i].vol : 1;
    for (int i = 0; i < NM; i++) M[i].fd = -1;
    sem = sceKernelCreateSema("sonido", 0, 0, 64, NULL); ns = n;
    SceUID a = sceKernelCreateThread("sonido_carga", loader, 0x10000100 - 4, 128 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL),
           c = sceKernelCreateThread("sonido", mixer, 0x10000100 - 32, 32 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, NULL);
    if (a < 0 || c < 0) { vr_log("sonido: sin hilos (%08x %08x)\n", (unsigned)a, (unsigned)c); ns = 0; return; }
    sceKernelStartThread(a, 0, NULL); sceKernelStartThread(c, 0, NULL);
    vr_log("sonido: %d sonidos, cache de %d KiB, hilos %08x %08x\n", n, npg * PG / 1024, (unsigned)a, (unsigned)c);
}
static int play(int snd, int loop, int prio, int em, const emit_t *own) {
    snd_t *s = sget(snd); if (!s || !s->type) return -1;
    static int lg; if (lg < 150) { lg++; vr_log("sonido: %s%s%s\n", snd < IDX ? NAME[snd] : xf[snd - IDX], loop ? " (bucle)" : "", em == -1 ? "" : em == -2 ? " (con posicion)" : " (con emisor)"); }
    c_play++;
    for (int i = 0; i < NV; i++) if (V[i].st == 0) {
        voice_t *v = &V[i]; MB(); v->stop = 0; v->snd = snd; v->loop = loop; v->prio = prio; v->em = em; if (own) v->own = *own;
        v->g.g = 1; v->g.rate = 0; v->pitch = 1; v->seek = -1; v->played = 0; v->frac = 0; v->s0[0] = v->s0[1] = 0; v->fresh = 1; v->m = NULL;
        v->t0 = sceKernelGetProcessTimeWide(); v->id = IDV + (int)(++seq % 1000000u) * NV + i; MB(); v->st = 1; sceKernelSignalSema(sem, 1); return v->id;
    }
    c_drop++; return -1;
}
int vr_snd_play(int snd, int loop, int prio) { return play(snd, loop, prio, -1, NULL); }
int vr_snd_play_at(int snd, const double *p, double ref, double max, double fac, int loop, int prio) { emit_t e = {1, {p[0], p[1], p[2]}, ref, max, fac}; return play(snd, loop, prio, -2, &e); }
int vr_snd_play_on(int em, int snd, int loop, int prio) { return play(snd, loop, prio, em >= 0 && em < 64 && E[em].used ? em : -1, NULL); }
#define EACH(id) for (int i_ = 0; i_ < NV; i_++) if (V[i_].st && V[i_].st != 3 && !V[i_].stop && ((id) >= IDV ? V[i_].id == (id) : V[i_].snd == (id)))
void vr_snd_stop(int id) { EACH(id) V[i_].stop = 1; }
void vr_snd_stop_all(void) { for (int i = 0; i < NV; i++) if (V[i].st) V[i].stop = 1; }
int vr_snd_playing(int id) { EACH(id) return 1; return 0; }
int vr_snd_exists(int id) { return id >= IDV ? vget(id) != NULL : sget(id) != NULL; }
void vr_snd_gain(int id, float g, int ms) {
    voice_t *v = vget(id); fade_t *f = v ? &v->g : again(id); if (!f) return;
    static int lg; if (id >= IDV && lg++ < 40) vr_log("sonido: volumen de %d a %d/100 en %d ms\n", id, (int)(g * 100), ms);
    f->rate = 0; MB(); if (ms <= 0) { f->g = g; return; }
    f->tgt = g; float d = (g - f->g) * (BL * 1000.0f / 44100.0f) / ms; MB(); f->rate = d;
}
void vr_snd_pitch(int id, float p) { if (p < 0.01f) p = 0.01f; EACH(id) V[i_].pitch = p; }
double vr_snd_get_pitch(int id) { voice_t *v = vget(id); return v ? v->pitch : 1; }
double vr_snd_length(int id) { voice_t *v = vget(id); snd_t *s = sget(v ? v->snd : id); return s && s->hz ? (double)s->n / s->hz : 0; }
double vr_snd_pos(int id) { voice_t *v = vget(id); snd_t *s = v ? sget(v->snd) : NULL; if (!s || !s->hz) return 0; uint32_t p = v->played; if (s->n) p = v->loop ? p % s->n : p > s->n ? s->n : p; return (double)p / s->hz; }
/* en un efecto salta el mezclador; en una musica, el cargador */
static volatile uint32_t c_seek;
void vr_snd_set_pos(int id, double t) { voice_t *v = vget(id); snd_t *s = v ? sget(v->snd) : NULL; if (!s) return; if (t < 0) t = 0; int p = (int)(t * s->hz); if (s->n && (uint32_t)p >= s->n) p = p % s->n; c_seek++; static int lg; if (lg++ < 30) vr_log("sonido: %s salta a %d ms\n", v->snd < IDX ? NAME[v->snd] : "archivo", (int)(t * 1000)); v->seek = p; }
int vr_snd_emitter(void) { for (int i = 0; i < 64; i++) if (!E[i].used) { E[i] = (emit_t){1, {0, 0, 0}, 100, 100000, 1}; return i; } return -1; }
void vr_snd_emitter_free(int e) { if (e < 0 || e >= 64) return; for (int i = 0; i < NV; i++) if (V[i].st && V[i].em == e) V[i].stop = 1; E[e].used = 0; }
void vr_snd_emitter_pos(int e, const double *p) { static int lg; if (lg++ < 6) vr_log("sonido: emisor %d en %d,%d,%d\n", e, (int)p[0], (int)p[1], (int)p[2]); if (e >= 0 && e < 64) for (int k = 0; k < 3; k++) E[e].p[k] = p[k]; }
void vr_snd_emitter_falloff(int e, double a, double b, double c) { static int lg; if (!lg++) vr_log("sonido: caida del emisor %d: %d %d x%d/100\n", e, (int)a, (int)b, (int)(c * 100)); if (e >= 0 && e < 64) { E[e].ref = a; E[e].max = b; E[e].fac = c; } }
void vr_snd_listener(const double *p) { static int lg; if (lg++ < 6) vr_log("sonido: oyente en %d,%d,%d\n", (int)p[0], (int)p[1], (int)p[2]); for (int k = 0; k < 3; k++) lis[k] = p[k]; }
void vr_snd_model(int m) { vr_log("sonido: modelo de distancia %d\n", m); model = m; }
const char *vr_snd_name(int id) { voice_t *v = vget(id); if (v) id = v->snd; return id >= 0 && id < ns ? NAME[id] : "<undefined>"; }
int vr_snd_stream(const char *f) {
    char p[256]; vr_path(f, p, sizeof p); vr_log("sonido: archivo %s\n", p);
    SceUID fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0 || !ns) { if (fd >= 0) sceIoClose(fd); return -1; }
    int k = 0; while (k < NX && xf[k][0]) k++; if (k == NX) { sceIoClose(fd); return -1; }
    /* frecuencia y duracion: cabecera y ultima pagina del OGG */
    uint8_t b[4096]; int n = sceIoRead(fd, b, sizeof b); XS[k] = (snd_t){2, 0, 0, 44100, 0, 2, 1, 0};
    for (int i = 0; i + 16 < n; i++) if (!memcmp(b + i, "\x01vorbis", 7)) { XS[k].ch = b[i + 11]; memcpy(&XS[k].hz, b + i + 12, 4); break; }
    int64_t z = sceIoLseek(fd, 0, SCE_SEEK_END); sceIoLseek(fd, z > 4096 ? z - 4096 : 0, SCE_SEEK_SET); n = sceIoRead(fd, b, sizeof b);
    for (int i = n - 14; i >= 0; i--) if (!memcmp(b + i, "OggS", 4)) { memcpy(&XS[k].n, b + i + 6, 4); break; }
    sceIoClose(fd); AG[ns + k].g = 1; AG[ns + k].rate = 0; strcpy(xf[k], p); return IDX + k;
}
int vr_snd_unstream(int id) { if (id < IDX || id >= IDX + NX) return -1; vr_snd_stop(id); xf[id - IDX][0] = 0; return 1; }
void vr_snd_call(uint32_t us) { c_calls++; c_call_us += us; }
void vr_snd_dump(uint32_t frames) {
    if (!ns) return;
    vr_log("  sonido: juego %.3f ms (%u llamadas) por fotograma; mezcla %u us de media, %u max por bloque de 11610 us; %u voces max; pedidos %u, sin voz %u, fallidos %u, cargas %u, expulsados %u, espera max %u ms, cortes de musica %u, bloques limitados %u, saltos %u\n",
        c_call_us / 1000.0 / frames, (unsigned)(c_calls / frames), (unsigned)(c_blk ? c_mix_us / c_blk : 0), (unsigned)c_mix_max, (unsigned)c_vmax, (unsigned)c_play, (unsigned)c_drop, (unsigned)c_fail, (unsigned)c_load, (unsigned)c_evict, (unsigned)c_lat / 1000, (unsigned)c_cut, (unsigned)c_clip, (unsigned)c_seek);
    if (c_late) vr_log("  sonido: no abre la salida (%08x)\n", (unsigned)c_late);
    c_calls = c_call_us = c_mix_us = c_mix_max = c_blk = c_vmax = c_play = c_drop = c_fail = c_load = c_evict = c_lat = c_cut = c_clip = c_seek = 0;
}
