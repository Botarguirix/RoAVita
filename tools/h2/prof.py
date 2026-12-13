"""Junta las muestras de H2_PROF (work/h2/prof.bin) por funcion: propia y con lo que llama (aproximado).
Uso: python tools/h2/prof.py <fotogramas> [n=40]"""
import bisect, collections, json, re, struct, sys
gml = {"f_%x" % v: k for k, v in json.load(open("work/gmltable.json")).items()}
import os
if os.path.exists("work/h2/builtins.txt"):
    for l in open("work/h2/builtins.txt"):
        a = l.split(); gml.setdefault("f_" + a[2], "[" + a[1] + "]")
sy = []
for l in open("work/h2/rivals_h2.map", errors="replace"):
    m = re.match(r"\s+0x([0-9a-f]{8})\s+_?([A-Za-z_]\w*)$", l)
    if m: sy.append((int(m[1], 16) - 0x400000, m[2]))
sy.sort(); ad = [a for a, _ in sy]
fn = lambda r: sy[bisect.bisect_right(ad, r) - 1][1] if ad[0] <= r < 0x20000000 else "(Windows)"
d = open("work/h2/prof.bin", "rb").read(); S = [struct.unpack_from("<16I", d, 64 * i) for i in range(len(d) // 64)]
fr = int(sys.argv[1]); n = int(sys.argv[2]) if len(sys.argv) > 2 else 40
exe = open("work/roa.exe", "rb").read(); pe = struct.unpack_from("<I", exe, 60)[0]
SEC = [struct.unpack_from("<4I", exe, pe + 24 + struct.unpack_from("<H", exe, pe + 20)[0] + 40 * i + 8) for i in range(struct.unpack_from("<H", exe, pe + 6)[0])]


def evento(a):
    """texto del exe en esa direccion (nombre de script o evento)"""
    for vs, va, rs, ro in SEC:
        o = a - 0x400000 - va
        if 0 <= o < rs: return exe[ro + o:exe.index(b"\0", ro + o)].decode("latin-1")
    return ""


EV = [(evento(s[14]), evento(s[15])) for s in S]; LN = [s[13] for s in S]; S = [s[:13] for s in S]
own, inc, idle, par = collections.Counter(), collections.Counter(), 0, collections.defaultdict(collections.Counter)
for s in S:
    f = [fn(x) for x in s if x]
    if f[0] == "(Windows)": idle += 1
    own[f[0]] += 1
    if len(f) > 1: par[f[0]][f[1]] += 1
    for x in set(f): inc[x] += 1
act = len(S) - idle; print(f"{len(S)} muestras, {idle} en Windows (espera o DLL), {act} en el juego: {act / fr:.2f} por fotograma")
for x, c in own.most_common(n):
    print(f"{100 * c / act:5.1f} % propio  {100 * inc[x] / act:5.1f} % total  {x} {gml.get(x, '')}  <- " + ", ".join(f"{gml.get(p, p)} {k}" for p, k in par[x].most_common(3)))

print("--- funciones integradas, con lo que llaman")
for x, c in [(x, c) for x, c in inc.most_common(4000) if gml.get(x, "").startswith("[")][:40]: print(f"{100 * c / act:5.1f} %  {x} {gml[x]}")

def bajo(nombre, n=14):
    """de las muestras que tienen esa funcion en la pila, en que se va el tiempo por debajo"""
    q, c = collections.Counter(), 0
    for s in S:
        f = [fn(x) for x in s if x]; k = [i for i, x in enumerate(f) if gml.get(x, x) == nombre]
        if k: c += 1; q.update(set(gml.get(x, x) for x in f[:k[0]]))
    print(f"--- bajo {nombre}: {100 * c / act:.1f} %: " + ", ".join(f"{a} {100 * b / max(c, 1):.0f}" for a, b in q.most_common(n)))


for x in sys.argv[3:]:
    if not x.startswith("L:"): bajo(x)

tipo = lambda e: "dibujo" if "_Draw_" in e else "(motor, sin evento)" if not e else "logica"
act2 = [(fn(s[0]), e) for s, e in zip(S, EV) if fn(s[0]) != "(Windows)" and not fn(s[0]).startswith(("h2_", "imp_"))]
print("--- por tipo de evento:", {k: f"{100 * v / len(act2):.0f} %" for k, v in collections.Counter(tipo(e[1]) for _, e in act2).most_common()})
cl = lambda f: "GML traducido" if f in gml and not gml[f].startswith("[") or f.startswith(("c_", "gml_")) else "nativas (rt_)" if f.startswith("rtn_") or f in NAT else "motor traducido"
NAT = set(re.findall(r"FN\((\w+)\)", open("tools/rt_engine.c").read())); NAT = {"f_" + x for x in NAT}
print("--- por clase de codigo:", {k: f"{100 * v / len(act2):.0f} %" for k, v in collections.Counter(cl(f) for f, _ in act2).most_common()})
print("--- eventos de objeto mas caros (con todo lo que llaman):")
for e, v in collections.Counter(e[1] for _, e in act2).most_common(32): print(f"{100 * v / len(act2):5.1f} %  {e or '(motor)'}")
print("--- scripts mas caros (propio + integradas):")
for e, v in collections.Counter(e[0] for _, e in act2).most_common(32): print(f"{100 * v / len(act2):5.1f} %  {e or '(motor)'}")

L = [x[2:] for x in sys.argv[3:] if x.startswith("L:")]
for pre in L:  # L:<prefijo de script>: muestras por linea de GML de los scripts que empiezan asi (la linea es la del script en marcha)
    q = collections.Counter((e[0], l) for e, l in zip(EV, LN) if e[0].startswith(pre)); t = sum(q.values())
    print(f"--- lineas de {pre}*: {100 * t / max(act, 1):.1f} % del juego, {t / fr:.2f} muestras por fotograma")
    for (e, l), v in q.most_common(30): print(f"{100 * v / max(t, 1):5.1f} %  {e}:{l}")
