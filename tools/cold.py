"""Separa el codigo que se usa del que no (para la cache de instrucciones de la Vita).
1) cold.py traza <carpeta C> <salida> archivo...   copia los .c con una marca por bloque (X86_BB): el arnes de PC los ejecuta
   y deja cobertura.bin (un byte por linea, en el orden de bases.txt).
2) cold.py aplica <carpeta C> <salida> <bases.txt> <cobertura.bin> archivo...   copia los .c con los bloques nunca ejecutados
   marcados como frios: gcc (-O2 -freorder-blocks-and-partition) los aparta en .text.unlikely.
La cobertura deriva del juego: se queda en work/."""
import os
import re
import sys

LAB = re.compile(r"^L[0-9a-f]+:;$")
IFG = re.compile(r"^  if \((.*)\) goto (L[0-9a-f]+);$")


def blocks(lines):
    """lineas donde empieza un bloque: etiquetas y lo que sigue a un salto condicional"""
    for i, l in enumerate(lines):
        if LAB.match(l): yield i, "L"
        elif IFG.match(l): yield i, "I"


def main():
    op, src, out = sys.argv[1:4]; os.makedirs(out, exist_ok=True)
    if op == "traza":
        base = 0; b = open(os.path.join(out, "bases.txt"), "w")
        for f in sys.argv[4:]:
            L = open(os.path.join(src, f)).read().split("\n"); b.write(f"{f} {base} {len(L)}\n")
            for i, _ in blocks(L): L[i] += f" X86_BB({base + i});"
            open(os.path.join(out, f), "w").write("\n".join(L)); base += len(L)
        print("lineas:", base); return
    B = {l.split()[0]: int(l.split()[1]) for l in open(sys.argv[4])}; cov = open(sys.argv[5], "rb").read(); tot = cold = 0
    for f in sys.argv[6:]:
        L = open(os.path.join(src, f)).read().split("\n"); b = B[f]; hot = {}
        for i, k in blocks(L): hot[i] = cov[b + i]; tot += 1; cold += not cov[b + i]
        lab = {L[i].split(":")[0]: hot[i] for i, k in blocks(L) if k == "L"}; N = list(L)
        for i, k in blocks(L):
            if k == "L":
                if not hot[i]: N[i] = L[i].split(":")[0] + ": __attribute__((cold));"
            else:
                c, t = IFG.match(L[i]).groups(); j = lab.get(t, 1)
                if not hot[i] and j: N[i] = f"  if (__builtin_expect(!!({c}), 1)) goto {t};"
                elif hot[i] and not j: N[i] = f"  if (__builtin_expect(!!({c}), 0)) goto {t};"
        open(os.path.join(out, f), "w").write("\n".join(N))
    print(f"bloques {tot}, sin usar {cold} ({100 * cold / max(1, tot):.0f} %)")


main()
