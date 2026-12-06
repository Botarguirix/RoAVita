"""Recorta la fuente japonesa del juego (17 MB, que GameMaker carga entera en RAM) a los caracteres que usa.
Se quedan los latinos, los signos y kana completos y todo caracter que salga en data.win o en los textos
del juego; los demas glifos se vacian (conservan su numero y su ancho). Solo vale para OTF con CFF tipo CID.
Uso: python tools/vita_run/fontcut.py <carpeta del juego> work/vita_font/NotoSansMonoCJKjp-Bold.otf
(deriva del juego: se queda en work/)"""
import os
import struct
import sys

NAME = "NotoSansMonoCJKjp-Bold.otf"
KEEP = (b"CFF ", b"OS/2", b"cmap", b"head", b"hhea", b"hmtx", b"maxp", b"name", b"post")
U16 = lambda b, o: struct.unpack_from(">H", b, o)[0]
U32 = lambda b, o: struct.unpack_from(">I", b, o)[0]


def used_chars(game):
    cs = set(range(0x20, 0x250)) | set(range(0x2000, 0x2070)) | set(range(0x3000, 0x3100)) | set(range(0xFF00, 0xFFF0))
    d = open(os.path.join(game, "data.win"), "rb").read(); p = 8
    while d[p:p + 4] != b"STRG": p += 8 + U32(d[p + 4:p + 8][::-1], 0)
    n = struct.unpack_from("<I", d, p + 8)[0]
    for q in struct.unpack_from(f"<{n}I", d, p + 12):
        l = struct.unpack_from("<I", d, q)[0]; cs.update(map(ord, d[q + 4:q + 4 + l].decode("utf-8", "ignore")))
    for r, _, fs in os.walk(game):
        for f in fs:
            if f.lower().endswith((".txt", ".csv", ".json", ".ini", ".loc", ".lang")):
                cs.update(map(ord, open(os.path.join(r, f), "rb").read().decode("utf-8", "ignore")))
    return cs


def cmap(t):
    m = {}
    for i in range(U16(t, 2)):
        o = U32(t, 4 + 8 * i + 4)
        if U16(t, o) == 12:
            for k in range(U32(t, o + 12)):
                a, b, g = struct.unpack_from(">3I", t, o + 16 + 12 * k)
                for c in range(a, b + 1): m[c] = g + c - a
    return m


def index(c, o):
    """INDEX de CFF: (elementos, final)."""
    n = U16(c, o)
    if not n: return [], o + 2
    z = c[o + 2]; off = [int.from_bytes(c[o + 3 + z * i:o + 3 + z * i + z], "big") for i in range(n + 1)]
    base = o + 2 + z * (n + 1)
    return [(base + off[i], base + off[i + 1]) for i in range(n)], base + off[n]


def operands(c, a, b):
    """DICT: {operador: [(valor, posicion, largo)]}."""
    r = {}; st = []
    while a < b:
        v = c[a]; s = a
        if v <= 21:
            a += 1
            if v == 12: v = 1200 + c[a]; a += 1
            r[v] = st; st = []
        elif v == 30:
            a += 1
            while c[a] & 15 != 15 and c[a] >> 4 != 15: a += 1
            a += 1; st.append((None, s, a - s))
        else:
            if v == 28: x = struct.unpack_from(">h", c, a + 1)[0]; a += 3
            elif v == 29: x = struct.unpack_from(">i", c, a + 1)[0]; a += 5
            elif v <= 246: x = v - 139; a += 1
            elif v <= 250: x = (v - 247) * 256 + c[a + 1] + 108; a += 2
            else: x = -(v - 251) * 256 - c[a + 1] - 108; a += 2
            st.append((x, s, a - s))
    return r


def cut_cff(c, gids):
    _, o = index(c, c[2]); (top,), _ = index(c, o); td = operands(c, *top)
    cso = td[17][0][0]; gl, end = index(c, cso)
    data = [c[a:b] if g in gids else b"\x0e" for g, (a, b) in enumerate(gl)]  # 0x0e: endchar
    off = [1]
    for x in data: off.append(off[-1] + len(x))
    new = struct.pack(">HB", len(gl), 4) + struct.pack(f">{len(off)}I", *off) + b"".join(data)
    delta = len(new) - (end - cso); out = bytearray(c)

    def fix(v):
        x, pos, l = v
        if x < end: return
        if l != 5: sys.exit("desplazamiento de CFF sin sitio para cambiarlo")
        struct.pack_into(">i", out, pos + 1, x + delta)
    for op in (15, 1236, 1237): fix(td[op][0])
    for a, b in index(c, td[1236][0][0])[0]: fix(operands(c, a, b)[18][1])
    return bytes(out[:cso]) + new + bytes(out[end:])


def main():
    game, dst = sys.argv[1:3]
    f = open(os.path.join(game, NAME), "rb").read()
    t = {f[12 + 16 * i:16 + 16 * i]: f[U32(f, 20 + 16 * i):U32(f, 20 + 16 * i) + U32(f, 24 + 16 * i)] for i in range(U16(f, 4))}
    cs = used_chars(game); m = cmap(t[b"cmap"])
    gids = {0} | {m[c] for c in cs if c in m}
    t[b"CFF "] = cut_cff(t[b"CFF "], gids)
    tags = sorted(k for k in t if k in KEEP); n = len(tags); e = n.bit_length() - 1
    head = f[:4] + struct.pack(">4H", n, 16 << e, e, 16 * n - (16 << e)); body = b""; base = 12 + 16 * n
    for k in tags:
        b = t[k] + b"\0" * (-len(t[k]) % 4)
        head += k + struct.pack(">3I", sum(struct.unpack(f">{len(b) // 4}I", b)) & 0xFFFFFFFF, base + len(body), len(t[k])); body += b
    os.makedirs(os.path.dirname(dst), exist_ok=True); open(dst, "wb").write(head + body)
    print(f"{len(gids)} glifos de {U16(t[b'maxp'], 4)}; {len(f) / 2**20:.1f} -> {len(head + body) / 2**20:.2f} MiB")


if __name__ == "__main__":
    main()
