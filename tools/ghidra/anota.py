# Anota el pseudocodigo de Ghidra (DecompSome.java) con los nombres de las variables de GML.
# Uso: python tools/ghidra/anota.py <roa.exe> <archivo.c> [...]   -> escribe <archivo>.anotado.c
# - Variables de instancia: "param_1[1] + 0xNNN0" (tabla de la instancia, 16 bytes por variable) y
#   "(*param_1)[1])(0xNNN)" o "= (int **)0xNNN; ... (*param_1)[1]" (lectura por id cuando no hay tabla).
# - Globales: "_DAT_0604a8d8[1] + 0xNNN0" y la llamada con el id.
# - Reales de 64 bits escritos como dos mitades (0x409f6400 en la alta): se anota el double.
import re, struct, sys

exe = open(sys.argv[1], "rb").read()
pe = struct.unpack_from("<I", exe, 60)[0]; n = struct.unpack_from("<H", exe, pe + 6)[0]
so = pe + 24 + struct.unpack_from("<H", exe, pe + 20)[0]
S = [struct.unpack_from("<4I", exe, so + 40 * i + 8) for i in range(n)]
def off(a): return next((a - 0x400000 - v + r for vs, v, rs, r in S if v <= a - 0x400000 < v + rs), None)
names = {}
o = 0x5b9b1d8  # desplazamiento en el archivo (como varids.py)
for i in range(7697):
    p, k = struct.unpack_from("<II", exe, o + 8 * i)
    q = off(p)
    if q is not None: names[k] = exe[q:exe.index(b"\0", q)].decode("latin1")
nm = lambda i: names.get(i, "?")

def hi2d(h):  # mitad alta de un double con la baja a 0
    return struct.unpack("<d", struct.pack("<Q", h << 32))[0]

for f in sys.argv[2:]:
    s = open(f, encoding="utf-8", errors="replace").read()
    s = re.sub(r"(param_1\[1\] \+ 0x([0-9a-f]+))", lambda m: f"{m[1]} /*self.{nm(int(m[2], 16) >> 2)}*/" if int(m[2], 16) % 4 == 0 else m[1], s)  # int *: x4 bytes, 16 por variable
    s = re.sub(r"(_DAT_0604a8d8\[1\] \+ 0x([0-9a-f]+))", lambda m: f"{m[1]} /*global.{nm(int(m[2], 16) >> 4)}*/" if int(m[2], 16) % 16 == 0 else m[1], s)
    s = re.sub(r"(iVar\d+ \+ 0x([0-9a-f]+)\))", lambda m: f"{m[1]} /*global?.{nm(int(m[2], 16) >> 4)}*/" if int(m[2], 16) % 16 == 0 and int(m[2], 16) >= 0x100 else m[1], s)
    # lectura por id: "x = (int **)0xNNN;" o "(undefined8 *)0xNNN;" justo antes de una llamada indirecta
    s = re.sub(r"(= \([a-z0-9_ ]+\*+\)0x([0-9a-f]{2,4});)(\s*\n\s*[^\n]*\(\*\(code \*\))", lambda m: f"{m[1]} /*id {nm(int(m[2], 16))}*/{m[3]}", s)
    s = re.sub(r"(= \(int \*\)0x(4[0-9a-f]{7});)", lambda m: f"{m[1]} /*{hi2d(int(m[2], 16)):g}*/", s)
    s = re.sub(r"(\._4_4_ = 0x(4[0-9a-f]{7});)", lambda m: f"{m[1]} /*{hi2d(int(m[2], 16)):g}*/", s)
    s = re.sub(r"(= 0x(4[0-9a-f]{7});)", lambda m: f"{m[1]} /*{hi2d(int(m[2], 16)):g}?*/", s)
    open(f[:-2] + ".anotado.c", "w", encoding="utf-8").write(s)
    print(f, "->", f[:-2] + ".anotado.c")
