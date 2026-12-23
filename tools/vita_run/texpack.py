"""Junta las paginas de texconv.py (274 MiB) en un solo archivo comprimido con LZ4 (16 MiB); gfx.c lee solo
el trozo de cada pagina (una de 4 MiB suelta tardaba 360 ms en leerse).
Formato: "RVZ1", numero de paginas; por pagina huella, ancho, alto, posicion y bytes (uint32); en cada posicion,
la paleta (1024 bytes) y los indices en LZ4. Usa el paquete lz4 de Python o, si no esta, la biblioteca del sistema (LIBLZ4=ruta).
Uso: python3 tools/vita_run/texpack.py work/vita_tex work/paginas.rvz   (deriva del juego: se queda en work/)"""
import ctypes
import glob
import os
import struct
import sys

try: import lz4.block as B  # paquete de Python (pip install lz4)
except ImportError: B = None; L = ctypes.CDLL(os.environ.get("LIBLZ4", "liblz4.so.1"))


def pack(px):
    if B:
        z = B.compress(px, mode="high_compression", compression=12, store_size=False)
        assert B.decompress(z, uncompressed_size=len(px)) == px; return z
    b = ctypes.create_string_buffer(len(px) + len(px) // 200 + 64)
    n = L.LZ4_compress_HC(px, b, len(px), len(b), 12); assert n > 0
    back = ctypes.create_string_buffer(len(px)); assert L.LZ4_decompress_safe(b, back, n, len(px)) == len(px) and back.raw == px
    return b.raw[:n]


def main():
    files = sorted(glob.glob(os.path.join(sys.argv[1], "*.rvt")))
    off = 8 + 20 * len(files); head = []; body = []
    for f in files:
        d = open(f, "rb").read(); w, h = struct.unpack_from("<2I", d, 4); px = d[12 + 1024:]
        assert d[:4] == b"RVT1" and len(px) == w * h and w & (w - 1) == 0 and h & (h - 1) == 0, f
        z = pack(px)
        e = d[12:12 + 1024] + z; e += b"\0" * (-len(e) % 64)
        head.append(struct.pack("<5I", int(os.path.basename(f)[:8], 16), w, h, off, len(z))); body.append(e); off += len(e)
    with open(sys.argv[2], "wb") as o: o.write(b"RVZ1" + struct.pack("<I", len(files)) + b"".join(head) + b"".join(body))
    print(f"{len(files)} paginas, {off / 2**20:.1f} MiB en {sys.argv[2]}")


main()
