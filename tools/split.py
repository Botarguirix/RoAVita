"""Parte la salida de x86c.py en un .c por funcion (para compilar en paralelo)."""
import os, sys
src = open(sys.argv[1]).read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
parts = src.split("/*FN*/\n"); hdr = parts[0]
for i, f in enumerate(parts[1:]):
    open(os.path.join(out, f"f{i:03d}.c"), "w").write(hdr + f)
print(len(parts) - 1, "archivos")
