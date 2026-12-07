/* Carga de la imagen de RivalsofAether.exe para el codigo traducido (comun al arnes de PC y a la Vita).
   El exe se enlazo para 0x400000, pero ni Windows (los heaps del proceso ya ocupan esas direcciones)
   ni la Vita (usuario desde 0x81000000) dejan cargarlo ahi. Asi que se copia donde haya sitio y se
   reubica con su propia tabla .reloc: g_delta = base - 0x400000. El codigo traducido pasa por D()
   cada direccion de la imagen que tenia reubicacion (datos y punteros a codigo) y dispatch() resta
   g_delta a los punteros a codigo. La IAT se rellena despues con imp_init() (dispatch.c). */

#include <stdint.h>
#include <string.h>
#include "imgload.h"

uint32_t g_delta;

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

/* Lectura por trozos: la Vita no tiene RAM para el exe entero (100 MB) mas su imagen a la vez.
   rd(ctx, desplazamiento, destino, n) devuelve 0 si lee los n bytes. */
int img_load_rd(img_read_fn rd, void *ctx, uint32_t size, img_alloc_fn alloc, img_info *out) {
    uint8_t h[0x1000];
    if (size < 0x400 || rd(ctx, 0, h, size < sizeof h ? size : sizeof h) || rd16(h) != 0x5A4D) return -1;
    uint32_t pe = rd32(h + 0x3C);
    if (pe + 0xF8 > sizeof h || rd32(h + pe) != 0x4550) return -2;
    uint32_t nsec = rd16(h + pe + 6), optsz = rd16(h + pe + 20), opt = pe + 24;
    if (opt + optsz + 40 * nsec > sizeof h) return -2;
    uint32_t base0 = rd32(h + opt + 28), soi = rd32(h + opt + 56), soh = rd32(h + opt + 60);
    uint8_t *img = alloc(soi);
    if (!img) return -3;
    if (!out->skip_text) memset(img, 0, soi);
    memcpy(img, h, soh < sizeof h ? soh : sizeof h);
    for (uint32_t i = 0; i < nsec; i++) {
        const uint8_t *s = h + opt + optsz + 40 * i;
        uint32_t vsz = rd32(s + 8), va = rd32(s + 12), rsz = rd32(s + 16), roff = rd32(s + 20);
        uint32_t n = rsz < vsz || vsz == 0 ? rsz : vsz;
        if (va + n > soi || roff + n > size) return -4;
        if (out->skip_text && memcmp(s, ".text", 6)) memset(img + va, 0, vsz > n ? vsz : n);  /* .bss de cada seccion */
        /* skip_text: los bytes de .text no se leen (el codigo ya esta traducido y nunca los lee como
           datos: comprobado en H2 con .text solo ejecutable). Su hueco queda libre para otro uso. */
        if (out->skip_text && !memcmp(s, ".text", 6)) continue;
        if (n && rd(ctx, roff, img + va, n)) return -4;
    }
    uint32_t delta = (uint32_t)(uintptr_t)img - base0;
    uint32_t tlo = 0, thi = 0;  /* RVA de .text */
    for (uint32_t i = 0; i < nsec; i++) {
        const uint8_t *s = h + opt + optsz + 40 * i;
        if (!memcmp(s, ".text", 6)) { tlo = rd32(s + 12); thi = tlo + rd32(s + 8); }
    }
    uint32_t rrva = rd32(h + opt + 96 + 5 * 8), rsz = rd32(h + opt + 96 + 5 * 8 + 4), nrel = 0;
    for (uint32_t p = rrva; p + 8 <= rrva + rsz;) {
        uint32_t page = rd32(img + p), bs = rd32(img + p + 4);
        if (bs < 8) break;
        for (uint32_t k = 0; k < (bs - 8) / 2; k++) {
            uint16_t e = rd16(img + p + 8 + 2 * k);
            if (e >> 12 == 3) {  /* IMAGE_REL_BASED_HIGHLOW */
                if (out->skip_text && page >= tlo && page < thi) continue;  /* .text no cargado */
                uint8_t *q = img + page + (e & 0xFFF);
                uint32_t v = rd32(q) + delta;
                memcpy(q, &v, 4);
                nrel++;
            } else if (e >> 12 != 0) return -5;  /* solo HIGHLOW y relleno en un exe de 32 bits */
        }
        p += bs;
    }
    g_delta = delta;
    out->base = img;
    out->size = soi;
    out->base0 = base0;
    out->entry = base0 + rd32(h + opt + 16);
    out->nrelocs = nrel;
    out->text_lo = out->text_hi = 0;
    for (uint32_t i = 0; i < nsec; i++) {
        const uint8_t *s = h + opt + optsz + 40 * i;
        if (!memcmp(s, ".text", 6)) { out->text_lo = base0 + rd32(s + 12); out->text_hi = out->text_lo + rd32(s + 8); }
    }
    return 0;
}

typedef struct { const uint8_t *p; uint32_t n; } membuf;
static int mem_rd(void *ctx, uint32_t off, void *dst, uint32_t n) {
    const membuf *m = ctx;
    if (off > m->n || n > m->n - off) return -1;
    memcpy(dst, m->p + off, n);
    return 0;
}
int img_load(const uint8_t *file, uint32_t size, img_alloc_fn alloc, img_info *out) {
    membuf m = {file, size};
    return img_load_rd(mem_rd, &m, size, alloc, out);
}
