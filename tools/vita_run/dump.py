"""Lee un psp2core de la Vita: hilo que fallo, registros y direcciones de codigo en su pila, con nombres.
Uso (WSL): python3 tools/vita_run/dump.py <psp2dmp> <rivals.elf>"""
import gzip
import struct
import subprocess
import sys

d = open(sys.argv[1], "rb").read()
if d[:2] == b"\x1f\x8b": d = gzip.decompress(d)
W = lambda b, o: struct.unpack_from("<I", b, o)[0]
S = lambda b, o, n=32: b[o:o + n].split(b"\0")[0].decode("latin1")
ph = [struct.unpack_from("<8I", d, W(d, 28) + 32 * i) for i in range(struct.unpack_from("<H", d, 44)[0])]
mem = [(p[2], d[p[1]:p[1] + p[4]]) for p in ph if p[0] == 1]
notes = {}
for p in ph:
    if p[0] != 4: continue
    o = p[1]
    while o + 12 <= p[1] + p[4]:
        nl, dl, _ = struct.unpack_from("<3I", d, o); o += 12
        name = S(d, o, nl); o += nl + 3 & ~3; notes[name] = d[o:o + dl]; o += dl + 3 & ~3


def rd(a):
    for b, m in mem:
        if b <= a and a + 4 <= b + len(m): return W(m, a - b)


mods = []
b = notes["MODULE_INFO"]; o = 8
for _ in range(W(b, 4)):
    nm = S(b, o + 36); n = W(b, o + 76); o += 80
    for k in range(n):
        mods.append((nm, k + 1, W(b, o + 8), W(b, o + 12), W(b, o + 4))); o += 20
    o += 16
e = open(sys.argv[2], "rb").read()
ebase = [struct.unpack_from("<8I", e, W(e, 28) + 32 * i) for i in range(struct.unpack_from("<H", e, 44)[0])]
ebase = [p[2] for p in ebase if p[0] == 1]
main = max(mods, key=lambda m: m[3])[0]  # el modulo mas grande es el juego


def where(a):
    for nm, k, base, size, _ in mods:
        if base <= a < base + size: return nm, k, a - base


def sym(l):
    if not l: return []
    r = subprocess.run(["arm-vita-eabi-addr2line", "-f", "-s", "-e", sys.argv[2]] + [hex(x) for x in l], capture_output=True, text=True).stdout.split("\n")
    return [r[2 * i] + " " + r[2 * i + 1] for i in range(len(l))]


b = notes["THREAD_REG_INFO"]; regs = {}; o = 8
for _ in range(W(b, 4)):
    sz = W(b, o); regs[W(b, o + 4)] = struct.unpack_from("<16I", b, o + 8); o += sz
b = notes["THREAD_INFO"]; o = 8
print("modulos:", [(m[0], m[1], hex(m[2]), hex(m[3])) for m in mods[:4]])
for _ in range(W(b, 4)):
    sz = W(b, o); uid = W(b, o + 4); nm = S(b, o + 8); stop = W(b, o + 0x74); pc = W(b, o + 0x9C); o += sz
    r = regs.get(uid)
    print(f"hilo {nm!r} {uid:x} parada {stop:x} pc {pc:08x} {where(pc)}")
    if not stop or not r: continue
    print("  " + " ".join(f"r{i}={x:08x}" for i, x in enumerate(r)))
    l = [("pc", r[15]), ("lr", r[14])] + [(f"sp+{i:x}", rd(r[13] + i) or 0) for i in range(0, 0x1000, 4)]
    l = [(k, a, where(a)) for k, a in l]; l = [x for x in l if x[2] and x[2][1] == 1]
    mine = [x for x in l if x[2][0] == main][:60]
    s = dict(zip([x[0] for x in mine], sym([ebase[0] + (x[2][2] & ~1) for x in mine])))
    for k, a, w in l[:60]: print(f"  {k:8} {a:08x} {w[0]}+{w[2]:x} {s.get(k, '')}")
