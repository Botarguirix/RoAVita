"""fun.bin para convierte.c: que funciones hay y como tiene que quedar el resultado. Sin nombres ni codigo del juego.
Uso: python tools/directo/prepara.py roa.exe funciones.tsv todo.bin salida [plantilla final.self]"""
import hashlib, struct, sys
exe, tsv, todo, out = sys.argv[1:5]
F = []
for l in open(tsv, encoding="utf-8", errors="replace"):
    p = l.split("\t")
    if len(p) > 3 and (p[3].startswith("gml") or p[3].startswith("rt")) and p[0] != "inicio":
        F.append((int(p[0], 16), int(p[1], 16) | (p[3].startswith("gml") and 1 << 31)))
code = open(todo, "rb").read(); d = open(exe, "rb").read(); off, fin = 0, bytes(32)
if len(sys.argv) > 5:
    a, b = open(sys.argv[5], "rb").read(), open(sys.argv[6], "rb").read()
    off = b.find(code[:4096]); assert off > 0 and b.find(code[:4096], off + 1) < 0 and len(a) == len(b), "no encuentro el codigo"
    n = len(code); assert not any(a[off:off + 4096])
    # fuera del hueco solo cambian el resumen de la cabecera del SELF (32 bytes) y el identificador del modulo (4), que salen del contenido
    ant = [i for i in range(off) if a[i] != b[i]]; des = [i for i in range(off + n, len(a), 4) if a[i:i + 4] != b[i:i + 4]]
    assert (not ant or ant[-1] - ant[0] < 32) and len(des) <= 2, "la plantilla y el final difieren fuera del hueco"
    dif = [i for i in range(0, n, 4) if b[off + i:off + i + 4] != code[i:i + 4]]; print("hueco en", off, "palabras del enlazador:", len(dif))
    fin = hashlib.sha256(a[:off] + b[off:off + n] + a[off + n:]).digest()
open(out, "wb").write(struct.pack("<8s32s32s4I", b"RIVFUN1", hashlib.sha256(d).digest(), fin, len(d), len(F), off, len(code)) + b"".join(struct.pack("<2I", *f) for f in F))
print(len(F), "funciones")
