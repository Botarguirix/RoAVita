"""Botones de la Vita en los avisos del juego, con sus propios dibujos (no se crea ni se toca ninguna imagen).
- data.win (el recortado por datacut.py): custom_controls_icons trae 15 cuadros por tipo de mando; los de Xbox (0-14) pasan a
  usar los de PlayStation (cruz, circulo, cuadrado, triangulo) y los L y R sencillos. En los botones LB/RB de las paletas,
  el cuadro "LB"/"RB" pasa a ser el de "L"/"R", y la "B" de volver, la flecha. Solo cambian desplazamientos de la lista de cuadros.
- LOC_*.txt: VISTA -> SELECT, "MENU LB/RB" -> L/R. Los textos fijos del .exe ("MENU" -> "START") los cambia main.c.
Se puede repetir: si ya esta hecho, no cambia nada.
Uso: python tools/vita_run/vitabot.py <carpeta del juego> work/vita_data"""
import os
import re
import struct
import sys

# cuadro -> cuadro del que toma el dibujo; LT y RT no existen en la Vita: L y R
SPR = {"custom_controls_icons": {0: 46, 1: 47, 2: 45, 3: 48, 4: 109, 5: 110, 10: 109, 11: 110, 12: 57},
       "cc_LB_spr": {3: 4}, "cc_RB_spr": {3: 4}, "page_but_text_spr": {1: 3, 2: 4}, "back_b_icon": {1: 0}}
TRI = {"ES": "TRIÁNGULO", "EN": "TRIANGLE", "JP": "TRIANGLE", "RU": "TRIANGLE"}


def icons(path):
    d = bytearray(open(path, "rb").read())
    U = lambda o: struct.unpack_from("<I", d, o)[0]
    p = 8
    while d[p:p + 4] != b"SPRT": p += 8 + U(p + 4)
    left = dict(SPR); n = 0
    for i in range(U(p + 8)):
        q = U(p + 12 + 4 * i)
        if not q: continue
        s = U(q); name = d[s:d.index(0, s)].decode("latin1")
        if name not in left: continue
        z = q + 56
        if U(z) == 0xFFFFFFFF:  # GMS2: version, tipo, velocidad (8), secuencia, nueve trozos
            v = U(z + 4); z += 20 + 4 * (v >= 2) + 4 * (v >= 3)
        m = left.pop(name)
        if U(z) <= max(max(m), max(m.values())): sys.exit(f"{name}: {U(z)} cuadros, no es el esperado")
        for a, b in m.items():
            if U(z + 4 + 4 * a) != U(z + 4 + 4 * b): struct.pack_into("<I", d, z + 4 + 4 * a, U(z + 4 + 4 * b)); n += 1
    if left: sys.exit(f"no estan: {list(left)}")
    if n: open(path + ".tmp", "wb").write(d); os.replace(path + ".tmp", path)
    print(f"{n} cuadros cambiados")


def loc(src, dst, tri):
    t = open(src, encoding="utf-8", newline="").read(); n = 0
    for k, f in ((2763, lambda s: "SELECT"), (2757, lambda s: s.replace("LB", "L")), (2758, lambda s: s.replace("RB", "R")),
                 (757, lambda s: s.replace("`1", tri))):
        t, c = re.subn(rf'(?m)^({k}[ \t]*=[ \t]*")([^"\r\n]*)"', lambda m: m[1] + f(m[2]) + '"', t); n += c
    open(dst, "w", encoding="utf-8", newline="").write(t); print(os.path.basename(dst), n, "textos")


if __name__ == "__main__":
    game, out = sys.argv[1:3]
    icons(os.path.join(out, "data.win"))
    for l, tri in TRI.items(): loc(os.path.join(game, f"LOC_{l}.txt"), os.path.join(out, f"LOC_{l}.txt"), tri)
