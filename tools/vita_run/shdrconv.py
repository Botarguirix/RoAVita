"""Saca de data.win los shaders del juego para la Vita (gfx.c los compila con vitaGL al usarse).
El juego entrega a Direct3D el bytecode (DXBC) de cada uno; gfx.c lo reconoce por su huella (FNV-1a) y lee
ux0:data/rivals/shdr/<huella>.txt, que lleva:
  u <nombre> <desplazamiento en $Globals> <f|i> <columnas> <elementos>     (de la tabla RDEF del bytecode)
  s <nombre> <unidad de textura>
  x                         si no compila, no dibujar (halos y fondos); sin x, se usa el shader basico
  --- y el GLSL ES del fragmento (el original del juego, sin el preambulo de GameMaker)
El de vertices se genera con las mismas variables que declara el de fragmentos.
Uso: python tools/vita_run/shdrconv.py <data.win> work/vita_shdr    (deriva del juego: se queda en work/)"""
import os
import re
import struct
import sys


def fnv(b):
    x = 2166136261
    for c in b: x = (x ^ c) * 16777619 & 0xFFFFFFFF
    return x


def rdef(b):
    """[(nombre, desplazamiento, tipo, columnas, elementos)], [(textura, unidad)]"""
    us, tx = [], []
    for i in range(struct.unpack_from("<I", b, 28)[0]):
        o = struct.unpack_from("<I", b, 32 + 4 * i)[0]
        if b[o:o + 4] != b"RDEF": continue
        c = b[o + 8:o + 8 + struct.unpack_from("<I", b, o + 4)[0]]
        z = lambda p: c[p:c.index(b"\0", p)].decode("latin-1")
        ncb, cbo, nrb, rbo, ver = struct.unpack_from("<5I", c, 0); step = 40 if ver & 0xFFFF >= 0x500 else 24
        for k in range(nrb):
            q = struct.unpack_from("<8I", c, rbo + 32 * k)
            if q[1] == 2: tx.append((z(q[0]).replace("texture__", ""), q[5]))
        for k in range(ncb):
            _, nv, vo = struct.unpack_from("<3I", c, cbo + 24 * k)
            for j in range(nv):
                a, so, _, f, tp = struct.unpack_from("<5I", c, vo + step * j)
                _, vt, _, co, el = struct.unpack_from("<5H", c, tp)
                if f & 2: us.append((z(a)[1:], so, "f" if vt == 3 else "i", co, el or 1))
    return us, tx


def main():
    d = open(sys.argv[1], "rb").read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    U = lambda o, k=1: struct.unpack_from(f"<{k}I", d, o)
    S = lambda p: d[p:d.index(b"\0", p)].decode("utf-8", "replace")
    p = 8
    while d[p:p + 4] != b"SHDR": p += 8 + U(p + 4)[0]
    end = p + 8 + U(p + 4)[0]; ent = U(p + 12, U(p + 8)[0]); blobs = []; q = p
    while (q := d.find(b"DXBC", q, end)) >= 0: n = U(q + 24)[0]; blobs.append(d[q:q + n]); q += n
    if len(blobs) != 2 * len(ent): sys.exit(f"{len(blobs)} bloques DXBC para {len(ent)} shaders")
    for i, e in enumerate(ent):
        name = S(U(e)[0]); src = S(U(e + 12)[0]); ps = blobs[2 * i + 1]; us, tx = rdef(ps)
        body = re.sub(r"/\*.*?\*/|//[^\n]*", "", src[src.index("_YY_GLSLES_ 1") + 13:], flags=re.S)
        body = re.sub(r"precision \w+ float;", "", body)
        body = re.sub(r"\n\s*\n+", "\n", body.replace("\r", "").replace("\t", " "))
        var = dict((n, t) for t, n in re.findall(r"varying\s+(\w+)\s+(\w+)\s*;", body))
        falta = [u[0] for u in us if u[0] not in body]
        with open(os.path.join(out, f"{fnv(ps):08x}.txt"), "w", newline="\n") as f:
            f.write(f"n {name}\n")
            for u in us: f.write("u %s %d %s %d %d\n" % u)
            for t, s in tx: f.write(f"s {t} {s}\n")
            if "Genesis" in name or "_bg_" in name: f.write("x\n")
            f.write("p %d\n" % (2 if var.get("v_vPosition") == "vec2" else 3))
            f.write("---\nprecision highp float;\nuniform sampler2D gm_BaseTexture;\n" + body.strip() + "\n")
        print(f"{fnv(ps):08x} {name}: {len(us)} uniformes, {len(tx)} texturas, {var}{' FALTA ' + str(falta) if falta else ''}")


if __name__ == "__main__":
    main()
