"""Convenio de llamada real de cada funcion (x86c.py lo lee en X86C_ABI), para que el C no arrastre lo que no hace falta.
Uso: python3 abi.py roa.exe zdis_all.txt funciones.tsv salida.txt
Una linea por funcion (gml, rt): direccion, bytes que quita de la pila al volver (ret N; '-' si no se sabe), registros que
lee al entrar (1 ecx, 2 edx; `ret` sin haber escrito edx cuenta: lo devuelve) 'n' si su convenio es el normal seguro y 'g' si es GML.
- Normal seguro: la llama el codigo GML (compilado aparte, con clang) y no es de la CRT. ebp_in.py marcaba miles de
  funciones corrientes como "lee registros de quien llama" y cada llamada guardaba y recargaba diez valores.
- ecx/edx: se sigue el flujo desde la entrada hasta que se leen, se escriben o hay una llamada; si es directa, depende de
  esa funcion (punto fijo); si es indirecta, se supone que los lee."""
import os
import re
import sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import funcs
import x86c

CRT = 0x5780000
HEX = re.compile(r"^0x([0-9a-f]+)$")
TOKS = {1: re.compile(r"\b(ecx|cx|cl|ch)\b"), 2: re.compile(r"\b(edx|dx|dl|dh)\b")}
NAME = {1: "ecx", 2: "edx"}
BAD = re.compile(r"^(xchg|enter|int|cpuid|\(bad\))")


def first_use(ins, idx, bit):
    """True si lee el registro antes de escribirlo; si no, conjunto de funciones llamadas de las que depende."""
    tok, full = TOKS[bit], NAME[bit]
    dep, seen, stack = set(), set(), [0]
    while stack:
        i = stack.pop()
        while i < len(ins) and i not in seen:
            seen.add(i)
            _, op, x = ins[i]
            if op == "call":
                m = HEX.match(x)
                if not m: return True
                dep.add(int(m.group(1), 16)); break
            if op == "ret":
                if bit == 2: return True
                break
            if op in ("int3", "hlt", "ud2"): break
            if op.startswith("j"):
                m = HEX.match(x)
                if not m: return True  # tabla o salto indirecto
                t = int(m.group(1), 16)
                if op in ("jecxz", "jcxz"): return True
                if t in idx: stack.append(idx[t])
                else: dep.add(t)
                if op == "jmp": break
                i += 1; continue
            if op.startswith(("rep", "loop", "lock")) or BAD.match(op): return True
            if bit == 2 and op in ("cdq", "cwd", "rdtsc"): break
            if bit == 2 and op in ("mul", "imul") and "," not in x:
                if tok.search(x): return True
                break
            if bit == 2 and op in ("div", "idiv"): return True
            if tok.search(x):
                a = [s.strip() for s in re.split(r",(?![^\[]*\])", x)]
                if op == "pop" and a[0] == full: break
                if a[0] == full and op in ("mov", "lea", "movzx", "movsx") and not tok.search(",".join(a[1:])): break
                if a[0] == full and op in ("xor", "sub") and len(a) == 2 and a[1] == full: break
                return True
            i += 1
        else:
            if i >= len(ins): return True  # cae en la funcion siguiente
    return dep


def pops(ins, seen):
    """Bytes del ret, o '-'; depende = destinos de los saltos de cola."""
    n, dep = set(), set(); idx = {a for a, _, _ in ins}; last = None
    for k, (a, op, x) in enumerate(ins):
        if not seen[k]: continue
        last = k
        if op == "ret":
            n.add(int(x, 0) if x else 0)
            if k and ins[k - 1][1] == "push": return None, ()  # push destino; ret
        elif op == "jmp":
            m = HEX.match(x)
            if m:
                t = int(m.group(1), 16)
                if t not in idx: dep.add(t)
            elif not re.match(r"^DWORD PTR \[e[a-z]{2}\*4\+0x[0-9a-f]+\]$", x): return None, ()
        elif op.startswith("j") and HEX.match(x) and int(x, 16) not in idx: return None, ()
        elif op in ("mov", "lea") and x.startswith("esp,"):
            s = x[4:].strip()
            if not (s == "ebp" or s.startswith("[ebp")): return None, ()
        elif re.match(r"^esp\b", x) and not re.match(r"^esp,(0x[0-9a-f]+|\d+)$", x): return None, ()
        elif op == "xchg" and "esp" in x: return None, ()
    if last is None or ins[last][1] not in ("ret", "jmp", "int3", "hlt", "ud2", "call"): return None, ()
    return (n.pop() if len(n) == 1 else (None if n else "dep")), tuple(dep)


def work(job):
    lo, kind, ins = job
    seen = funcs.reach(ins, lo, PE)
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    u = [first_use(ins, idx, b) for b in (1, 2)]
    p, pd = pops(ins, seen)
    calls = {int(x, 16) for k, (_, op, x) in enumerate(ins) if seen[k] and op == "call" and HEX.match(x)} if kind == "gml" else ()
    return lo, u, p, pd, calls


def init(exe):
    global PE
    PE = x86c.PE(exe)


def main():
    exe, dis, tsv, out = sys.argv[1:5]
    rows = [l.rstrip("\n").split("\t") for l in open(tsv)][1:]
    fns = [(int(r[0], 16), int(r[1], 16), r[3]) for r in rows]

    def jobs():
        k, buf = 0, []
        for a, op, x in funcs.lines(dis):
            while k < len(fns) and a >= fns[k][1]:
                if buf and fns[k][2] in ("gml", "rt"): yield fns[k][0], fns[k][2], buf
                buf = []; k += 1
            if k < len(fns) and a >= fns[k][0]: buf.append((a, op, x))
        if k < len(fns) and buf and fns[k][2] in ("gml", "rt"): yield fns[k][0], fns[k][2], buf
    KIND = {lo: k for lo, _, k in fns}
    U, P, std = {}, {}, set()
    with Pool(8, initializer=init, initargs=(exe,)) as pool:
        for lo, u, p, pd, calls in pool.imap(work, jobs(), chunksize=64):
            U[lo] = u; P[lo] = (p, pd); std |= set(calls)
    use = {lo: sum(b for b, v in zip((1, 2), u) if v is True) for lo, u in U.items()}
    std = {a for a in std if a < CRT and not 0x552d000 <= a < 0x552e000 and a in U}  # 0x552d030: __chkstk, tamano en eax
    # las que devuelven ecx (ebp_in.py, .rout: el motor cuenta con que lo conserven) y las continuaciones
    d = os.path.dirname(os.path.abspath(out))
    for f in ("ebp_in.txt.rout", "funciones.tsv.cont"):
        for l in open(os.path.join(d, f)):
            if l.strip() and int(l, 16) in use and int(l, 16) not in std: use[int(l, 16)] = 3
    for lo in use:  # GML (clang): edx nunca entra ni se conserva, y ecx solo si lo lee el mismo
        if KIND[lo] == "gml": use[lo] = 1 if U[lo][0] is True else 0; U[lo] = [True, True]
    while True:
        ch = 0
        for lo, u in U.items():
            for b, v in zip((1, 2), u):
                if not use[lo] & b and v is not True and any(use.get(t, 3) & b for t in v): use[lo] |= b; ch += 1
        if not ch: break
    pop = {lo: p for lo, (p, pd) in P.items() if isinstance(p, int) and not pd}
    for _ in range(20):  # con saltos de cola: todos los destinos han de quitar lo mismo
        for lo, (p, pd) in P.items():
            if lo in pop or p is None or not pd or any(t not in pop for t in pd): continue
            s = {pop[t] for t in pd} | ({p} if isinstance(p, int) else set())
            if len(s) == 1: pop[lo] = s.pop()
    with open(out, "w") as f:
        for lo in sorted(U): f.write(f"{lo:x} {pop.get(lo, '-')} {use[lo]} {'n' if lo in std else '.'} {'g' if KIND[lo] == 'gml' else 'r'}\n")
    n = len(U)
    print(f"abi: {n} funciones; pila conocida {len(pop)}; leen ecx {sum(1 for v in use.values() if v & 1)}, edx {sum(1 for v in use.values() if v & 2)}; convenio normal seguro {len(std)}")


if __name__ == "__main__":
    main()
