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
