/* Asignador del heap del juego en la Vita (HeapAlloc, y con el la CRT y GameMaker). Tambien lo usa
   el arnes de PC con H2_HIGHMEM=1 para tener el heap por encima de 0x80000000, como en la Vita.
   Zonas: el hueco de .text de la imagen (84 MiB que el juego nunca lee: roadmap 3.0/3.10) y, si se
   agota, bloques del sistema que se anaden con vr_pool_add. Cada zona termina en un bloque centinela
   de 16 bytes marcado como usado, asi la union de libres nunca cruza de una zona a otra.
   Bloques con cabecera de 16 bytes (payload alineado a 16) y pie (etiquetas de frontera), partidos
   al reservar y unidos con sus vecinos libres al liberar; 40 listas libres por tamano.
   En la lista del propio tamano solo se miran 8 huecos (con miles, recorrerla entera paraba el juego);
   en las siguientes vale cualquiera. Si no hay, se vuelve a la primera y se mira entera.
   Un solo hilo en la Vita (el arnes de PC lo protege con una seccion critica). */
#include <stdint.h>
#include <string.h>

void vr_log(const char *fmt, ...);

#define USED 1u
#define PREV_USED 2u
#define NBIN 40
#define NREG 32
typedef struct fb { uint32_t head; struct fb *next, *prev; } fb;  /* bloque libre (payload: next/prev) */
static fb *bins[NBIN];
static uint8_t *lo[NREG], *hi[NREG];
static int nreg;
static uint32_t used_bytes, peak;

static uint32_t SZ(uint32_t h) { return h & ~15u; }
static int bin_of(uint32_t s) {
    int b = 31 - __builtin_clz(s);           /* s >= 32 */
    int half = (s >> (b - 1)) & 1;
    int k = (b - 5) * 2 + half;
    return k < 0 ? 0 : k >= NBIN ? NBIN - 1 : k;
}
static void put_foot(uint8_t *b, uint32_t s) { memcpy(b + s - 4, &s, 4); }
static void unlink_(fb *f) {
    if (f->prev) f->prev->next = f->next; else bins[bin_of(SZ(f->head))] = f->next;
    if (f->next) f->next->prev = f->prev;
}
static void link_(fb *f) {
    int k = bin_of(SZ(f->head));
    f->prev = NULL; f->next = bins[k]; if (bins[k]) bins[k]->prev = f; bins[k] = f;
}
static void set_prev_used(uint8_t *b, int u) {  /* en el bloque que sigue (como mucho, el centinela) */
    uint32_t h; memcpy(&h, b, 4); h = u ? (h | PREV_USED) : (h & ~PREV_USED); memcpy(b, &h, 4);
}

int vr_pool_add(uint8_t *a, uint8_t *b) {
    if (nreg >= NREG) return 0;
    uint8_t *l = (uint8_t *)(((uintptr_t)a + 15) & ~(uintptr_t)15);
    uint8_t *h = (uint8_t *)((uintptr_t)b & ~(uintptr_t)15);
    if (h - l < 64) return 0;
    lo[nreg] = l; hi[nreg] = h; nreg++;
    uint32_t s = (uint32_t)(h - l) - 16, sent = 16u | USED;  /* centinela usado; su anterior esta libre */
    memcpy(h - 16, &sent, 4);
    fb *f = (fb *)l; f->head = s | PREV_USED; put_foot(l, s); link_(f);
    return 1;
}
void vr_pool_init(uint8_t *a, uint8_t *b) {
    vr_pool_add(a, b);
    vr_log("heap del juego en el hueco de .text: %u KiB\n", (unsigned)((b - a) >> 10));
}

void *vr_pool_alloc(uint32_t n) {
    if (!nreg) return NULL;
    uint32_t s = (n + 16 + 15) & ~15u; if (s < 32) s = 32;
    int k0 = bin_of(s);
    for (int pass = 0; pass < 2; pass++)
    for (int k = k0; k < (pass ? k0 + 1 : NBIN); k++) {
        int left = !pass && k == k0 && k < NBIN - 1 ? 8 : 0x7FFFFFFF;
        for (fb *f = bins[k]; f && left--; f = f->next) {
            uint32_t fs = SZ(f->head);
            if (fs < s) continue;
            unlink_(f);
            uint8_t *b = (uint8_t *)f;
            uint32_t pu = f->head & PREV_USED;
            if (fs - s >= 32) {  /* partir: el resto sigue libre */
                fb *r = (fb *)(b + s); r->head = (fs - s) | PREV_USED; put_foot((uint8_t *)r, fs - s); link_(r);
                f->head = s | USED | pu;
            } else { s = fs; f->head = s | USED | pu; set_prev_used(b + s, 1); }
            used_bytes += s; if (used_bytes > peak) peak = used_bytes;
            return b + 16;
        }
    }
    return NULL;
}
int vr_pool_owns(const void *p) {
    for (int i = 0; i < nreg; i++) if ((const uint8_t *)p >= lo[i] && (const uint8_t *)p < hi[i]) return 1;
    return 0;
}
uint32_t vr_pool_usable(const void *p) { uint32_t h; memcpy(&h, (const uint8_t *)p - 16, 4); return SZ(h) - 16; }
void vr_pool_free(void *p) {
    uint8_t *b = (uint8_t *)p - 16;
    uint32_t h; memcpy(&h, b, 4);
    uint32_t s = SZ(h);
    used_bytes -= s;
    {  /* unir con el siguiente si esta libre (el centinela siempre esta usado) */
        uint8_t *nx = b + s; uint32_t nh; memcpy(&nh, nx, 4);
        if (!(nh & USED)) { unlink_((fb *)nx); s += SZ(nh); }
    }
    if (!(h & PREV_USED)) {  /* unir con el anterior si esta libre (su pie da su tamano) */
        uint32_t ps; memcpy(&ps, b - 4, 4);
        b -= ps; uint32_t ph; memcpy(&ph, b, 4); unlink_((fb *)b); s += ps; h = ph;
    }
    fb *f = (fb *)b; f->head = s | (h & PREV_USED); put_foot(b, s); link_(f);
    set_prev_used(b + s, 0);
}
uint32_t vr_pool_peak(void) { return peak; }
uint32_t vr_pool_used(void) { return used_bytes; }
