"""Convierte las paginas de textura de data.win (PNG) a 8 bits con paleta para la Vita (gfx.c).
Una pagina de 2048x2048 pasa de 16 MB a 4. Con 256 colores o menos (69 de 98) no se pierde nada; en las
demas se guardan exactos los 224 colores mas usados, 32 elegidos entre los mas lejanos, y el resto va al
mas parecido.
El juego sube cada pagina ya descomprimida: gfx.c la reconoce por la huella de sus pixeles RGBA (la
misma cuenta que fingerprint()) y, cuando se usa, lee ux0:data/rivals/tex/<huella>.rvt.
Formato .rvt: "RVT1", ancho, alto (uint32), 256 colores RGBA, indices (ancho*alto bytes).
Uso: python tools/vita_run/texconv.py <data.win> work/vita_tex    (deriva del juego: se queda en work/)"""
import io
import os
import struct
import sys
import numpy as np
from PIL import Image

STEP = 61


def fingerprint(px, w, h):
    """FNV-1a por palabras sobre uno de cada STEP pixeles (igual que fingerprint() de gfx.c)."""
    x = (2166136261 ^ w) * 16777619 & 0xFFFFFFFF
    x = (x ^ h) * 16777619 & 0xFFFFFFFF
    for v in px[::STEP].tolist(): x = (x ^ v) * 16777619 & 0xFFFFFFFF
    return x


def to_p8(px):
    """px: pixeles RGBA como uint32. Devuelve paleta (256), indices y pixeles cambiados."""
    px = np.where(px >> 24 == 0, 0, px)  # transparente: el color no se ve
    col, inv, cnt = np.unique(px, return_inverse=True, return_counts=True)
    if len(col) <= 256:
        pal = np.zeros(256, "<u4"); pal[:len(col)] = col
        return pal, inv.astype(np.uint8), 0, 0.0
    c = col.astype("<u4").view(np.uint8).reshape(-1, 4).astype(np.int32)
    order = list(np.argsort(-cnt, kind="stable")[:224])
    d = ((c[:, None] - c[order][None]) ** 2).sum(2).min(1)
    for _ in range(32):  # el color que peor queda, contando cuanto se usa
        k = int(np.argmax(d * np.sqrt(cnt))); order.append(k)
        d = np.minimum(d, ((c - c[k]) ** 2).sum(1))
    pal = col[order].astype("<u4")
    near = ((c[:, None] - c[order][None]) ** 2).sum(2).argmin(1)
    return pal, near[inv].astype(np.uint8), int(cnt[d > 0].sum()), float(np.sqrt((d * cnt).sum() / len(px) / 4))


def main():
    d = open(sys.argv[1], "rb").read(); out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    p = 8
    while d[p:p + 4] != b"TXTR": p += 8 + struct.unpack_from("<I", d, p + 4)[0]
    n = struct.unpack_from("<I", d, p + 8)[0]; seen = {}; tot = 0
    for i in range(n):
        q = struct.unpack_from("<3I", d, struct.unpack_from("<I", d, p + 12 + 4 * i)[0])
        off = q[2] if d[q[2]:q[2] + 4] == b"\x89PNG" else q[1]
        a = np.array(Image.open(io.BytesIO(d[off:])).convert("RGBA")); h, w = a.shape[:2]
        px = a.reshape(-1, 4).copy().view("<u4").ravel()
        f = fingerprint(px, w, h)
        if f in seen: sys.exit(f"dos paginas con la misma huella: {seen[f]} y {i}")
        seen[f] = i
        pal, idx, bad, rms = to_p8(px)
        with open(os.path.join(out, f"{f:08x}.rvt"), "wb") as o:
            o.write(b"RVT1" + struct.pack("<2I", w, h) + pal.astype("<u4").tobytes() + idx.tobytes())
        tot += w * h
        if bad: print(f"pagina {i} {w}x{h}: cambian {100 * bad / len(px):.2f} % de los pixeles, error medio {rms:.2f}/255")
    print(f"{n} paginas, {tot / 2**20:.0f} MiB en {out}")


if __name__ == "__main__":
    main()
