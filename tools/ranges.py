"""Rangos [inicio, fin) de las funciones gml que contienen un texto (para objdump)."""
import json, sys
t = json.load(open(sys.argv[1])); a = sorted(set(t.values())); inv = {v: k for k, v in t.items()}
nxt = {a[i]: a[i + 1] for i in range(len(a) - 1)}
for k in sys.argv[2:]:
    for n, v in sorted(t.items()):
        if k in n and v in nxt: print('%x %x %s' % (v, nxt[v], n))
