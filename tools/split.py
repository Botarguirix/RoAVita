"""Parte la salida de x86c.py en un .c por funcion (para compilar en paralelo).
Las funciones gigantes (troceadas por x86c.py) van en un .c por trozo: cada archivo lleva la
estructura de estado y los prototipos de los trozos, que dejan de ser static."""
import os, re, sys
src = open(sys.argv[1]).read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
parts = src.split("/*FN*/\n"); hdr = parts[0]
n = 0
for f in parts[1:]:
    if "static uint32_t c_" not in f:
        open(os.path.join(out, f"f{n:04d}.c"), "w").write(hdr + f); n += 1
        continue
    ps = re.split(r"\n(?=static uint32_t c_|uint64_t f_)", f.replace("static uint32_t c_", "\nstatic uint32_t c_"))
    td, fns = ps[0], [p.replace("static ", "", 1) for p in ps[1:]]
    pre = hdr + td + "\n" + "\n".join(p.split("{")[0] + ";" for p in fns) + "\n"
    for p in fns:
        open(os.path.join(out, f"f{n:04d}.c"), "w").write(pre + p + "\n"); n += 1
print(len(parts) - 1, "funciones,", n, "archivos")
