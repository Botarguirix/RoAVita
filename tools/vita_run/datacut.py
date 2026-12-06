"""Recorta data.win para la Vita: GameMaker lo carga entero en RAM y 44 de sus 94 MiB no hacen falta alli.
- TXTR: cada pagina PNG se cambia por otra del mismo tamano, lisa y de 1 bit, cuyo color lleva su numero
  (R = 0x5A, G = 0xC3, B = pagina). gfx.c la reconoce y usa ux0:data/rivals/tex/<huella>.rvt (texconv.py);
  la lista pagina -> huella va en paginas.bin.
- AUDO: cada WAV se queda en unas pocas muestras (todavia no hay sonido; cuando lo haya se leeran aparte).
Son los dos ultimos trozos del archivo: los demas no cambian de sitio.
Uso: python tools/vita_run/datacut.py <data.win> work/vita_data    (deriva del juego: se queda en work/)"""
import io
import os
import struct
import sys
import zlib
import numpy as np
from PIL import Image
from texconv import fingerprint


def png(w, h, i):
    c = lambda k, b: struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))
    rgb = bytes((0x5A, 0xC3, i))
    return (b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">2I5B", w, h, 1, 3, 0, 0, 0)) + c(b"PLTE", rgb + rgb) +
            c(b"IDAT", zlib.compress(bytes(((w + 7) // 8 + 1) * h), 9)) + c(b"IEND", b""))


def wav(b):
    """El mismo WAV con 16 bloques de muestras como mucho."""
    p = 12; out = b""
    while p + 8 <= len(b):
        k, n = b[p:p + 4], struct.unpack_from("<I", b, p + 4)[0]
        if k == b"fmt ": out += b[p:p + 8 + n]; al = struct.unpack_from("<H", b, p + 20)[0]
        if k == b"data": m = min(n, 16 * al); return b"RIFF" + struct.pack("<I", 4 + len(out) + 8 + m) + b"WAVE" + out + b"data" + struct.pack("<I", m) + b[p + 8:p + 8 + m]
        p += 8 + n + (n & 1)
    sys.exit("WAV sin datos")


def main():
    d = open(sys.argv[1], "rb").read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    U = lambda o, k=1: struct.unpack_from(f"<{k}I", d, o)
    at = {}; p = 8
    while p < len(d): at[d[p:p + 4]] = p; last = d[p:p + 4]; p += 8 + U(p + 4)[0]
    t, a = at[b"TXTR"], at[b"AUDO"]
    if last != b"AUDO" or t + 8 + U(t + 4)[0] != a: sys.exit("TXTR y AUDO no son los dos ultimos trozos")
    ent = U(t + 12, U(t + 8)[0]); o = bytearray(d[:U(ent[0], 3)[2]]); ids = []
    for i, e in enumerate(ent):
        q = U(e, 3)[2]
        im = np.array(Image.open(io.BytesIO(d[q:a])).convert("RGBA")); h, w = im.shape[:2]
        ids.append(fingerprint(im.reshape(-1, 4).copy().view("<u4").ravel(), w, h))
        o += bytes(-len(o) % 128); struct.pack_into("<I", o, e + 8, len(o)); o += png(w, h, i)
    o += bytes(-len(o) % 16); struct.pack_into("<I", o, t + 4, len(o) - t - 8)
    a2 = len(o); snd = U(a + 12, U(a + 8)[0])
    o += b"AUDO" + bytes(4) + struct.pack("<I", len(snd)) + bytes(4 * len(snd))
    for i, s in enumerate(snd):
        o += bytes(-len(o) % 4); struct.pack_into("<I", o, a2 + 12 + 4 * i, len(o)); b = wav(d[s + 4:s + 4 + U(s)[0]]); o += struct.pack("<I", len(b)) + b
    o += bytes(-len(o) % 4); struct.pack_into("<I", o, a2 + 4, len(o) - a2 - 8); struct.pack_into("<I", o, 4, len(o) - 8)
    open(os.path.join(out, "data.win"), "wb").write(o)
    open(os.path.join(out, "paginas.bin"), "wb").write(struct.pack(f"<{len(ids)}I", *ids))
    print(f"{len(ids)} paginas, {len(snd)} sonidos: {len(d) / 2**20:.1f} -> {len(o) / 2**20:.1f} MiB")


if __name__ == "__main__":
    main()
