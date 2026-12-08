"""Sonidos del juego en un archivo para la Vita: work/sonido.pak (deriva del juego: nunca al repositorio).
Uso (Windows, Python 3.12 o anterior, por audioop): python tools/sndpack.py <carpeta del juego> work/sonido.pak
Cabecera: "RVS2", n; por sonido, 32 bytes: tipo (0 nada, 1 IMA ADPCM, 2 OGG), sitio, bytes, Hz, muestras, canales, volumen, grupo; despues los nombres, 40 bytes cada uno.
ADPCM: 4 bits, primero el nibble alto; en estereo, todo el canal izquierdo y despues todo el derecho."""
import os, struct, sys, warnings
warnings.simplefilter("ignore"); import audioop
G, out = sys.argv[1], sys.argv[2]
def chunks(d):
    p, r = 8, {}
    while p + 8 <= len(d):
        n, l = struct.unpack_from("<4sI", d, p); r[n] = p + 8; p += 8 + l
    return r
def audo(d):
    o = chunks(d)[b"AUDO"]; R = []
    for k in range(struct.unpack_from("<I", d, o)[0]):
        q = struct.unpack_from("<I", d, o + 4 + 4 * k)[0]; l = struct.unpack_from("<I", d, q)[0]; R.append(d[q + 4:q + 4 + l])
    return R
D = open(os.path.join(G, "data.win"), "rb").read()
A = {0: audo(D)}
for i in range(1, 5): A[i] = audo(open(os.path.join(G, "audiogroup%d.dat" % i), "rb").read())
def text(p): return D[p:D.index(0, p)].decode() if p else ""
def ogg(b):
    i = b.find(b"\x01vorbis"); ch, sr = struct.unpack_from("<BI", b, i + 11)
    return 2, b, sr, struct.unpack_from("<q", b, b.rfind(b"OggS") + 6)[0], ch
def wav(b):
    p, f, pcm = 12, None, b""
    while p + 8 <= len(b):
        n, l = struct.unpack_from("<4sI", b, p)
        if n == b"fmt ": f = struct.unpack_from("<HHIIHH", b, p + 8)
        if n == b"data": pcm = b[p + 8:p + 8 + l]; break
        p += 8 + l + (l & 1)
    _, ch, sr, _, _, bits = f
    if bits == 8: pcm = audioop.lin2lin(audioop.bias(pcm, 1, 128), 1, 2)
    pcm = pcm[:len(pcm) // (4 * ch) * (4 * ch)]   # muestras pares
    parts = [pcm] if ch == 1 else [audioop.tomono(pcm, 2, 1, 0), audioop.tomono(pcm, 2, 0, 1)]
    return 1, b"".join(audioop.lin2adpcm(x, 2, None)[0] for x in parts), sr, len(pcm) // (2 * ch), ch
o = chunks(D)[b"SOND"]; n = struct.unpack_from("<I", D, o)[0]; pos = 8 + 72 * n; tab, nom, body, cnt, tam = [], [], [], [0, 0, 0], [0, 0, 0]
for k in range(n):
    q = struct.unpack_from("<I", D, o + 4 + 4 * k)[0]; nm, _, _, fi, _, vol, _, grp, aid = struct.unpack_from("<IIIIIffii", D, q)
    b = b""; nom.append(text(nm).encode()[:39].ljust(40, b"\0"))
    if aid >= 0 and aid < len(A.get(grp, [])): b = A[grp][aid]
    elif os.path.exists(os.path.join(G, text(fi))) and text(fi): b = open(os.path.join(G, text(fi)), "rb").read()
    t = ogg(b) if b[:4] == b"OggS" else wav(b) if b[:4] == b"RIFF" else (0, b"", 44100, 0, 1)
    dat = t[1] + bytes(-len(t[1]) % 16); tab.append(struct.pack("<IIIIIIfI", t[0], pos, len(t[1]), t[2], t[3], t[4], vol, grp)); body.append(dat); pos += len(dat)
    cnt[t[0]] += 1; tam[t[0]] += len(t[1])
with open(out, "wb") as f:
    f.write(b"RVS2" + struct.pack("<I", n))
    f.write(b"".join(tab)); f.write(b"".join(nom)); f.write(b"".join(body))
print("%d sonidos: %d sin datos, %d ADPCM (%.1f MB), %d OGG (%.1f MB); total %.1f MB" % (n, cnt[0], cnt[1], tam[1] / 1e6, cnt[2], tam[2] / 1e6, pos / 1e6))
