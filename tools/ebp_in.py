"""Funciones que usan el ebp DE QUIEN LAS LLAMA (lo leen antes de escribirlo): bloques __finally y
similares de MSVC que se llaman con `call` desde su funcion madre y comparten su marco.
Uso: python3 ebp_in.py zdis_all.txt funciones.tsv salida.txt
Recorre cada funcion (gml, rt) siguiendo el flujo desde la entrada y anota si alguna instruccion
alcanzable lee ebp antes de que se escriba en ese camino. `push ebp` no cuenta (solo lo guarda).
x86c.py lee la lista (X86C_EBP_IN): quien llama pasa su ebp en g_ebp y la funcion arranca con el.
"""
import bisect
import re
import sys

REG_EBP = re.compile(r"\bebp\b")


def reads_ebp(op, x):
    if op == "push" and x == "ebp": return False          # guardarlo no es usarlo
    if op in ("mov", "lea", "pop") and x.split(",")[0].strip() == "ebp":
        return bool(REG_EBP.search(x.split(",", 1)[1])) if "," in x else False
    return bool(REG_EBP.search(x))


def writes_ebp(op, x):
    dst = x.split(",")[0].strip()
    return (dst == "ebp" and op not in ("cmp", "test", "push")) or (op == "pop" and x == "ebp") or op == "leave"


def check(ins, lo):
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    seen = set(); stack = [0] if ins and ins[0][0] == lo else []
    while stack:
        i = stack.pop()
        while i < len(ins) and i not in seen:
            seen.add(i)
            a, op, x = ins[i]
            if reads_ebp(op, x): return True
            if writes_ebp(op, x): break           # desde aqui ebp es suyo en este camino
            if op in ("ret", "int3", "hlt", "ud2"): break
            if op.startswith("j"):
                m = re.match(r"^0x([0-9a-f]+)$", x)
                if m and int(m.group(1), 16) in idx: stack.append(idx[int(m.group(1), 16)])
                if op == "jmp": break
            i += 1
    return False


def main():
    dis, tsv, out = sys.argv[1:4]
    fns = sorted((int(r[0], 16), int(r[1], 16)) for r in (l.rstrip("\n").split("\t") for l in open(tsv))
                 if r[0] != "inicio" and r[3] in ("gml", "rt"))
    los = [lo for lo, _ in fns]
    res = []; cur = None; ins = []
    for line in open(dis):
        m = re.match(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*)$", line)
        if not m: continue
        a = int(m.group(1), 16)
        k = bisect.bisect_right(los, a) - 1
        if k < 0 or a >= fns[k][1]: continue
        if fns[k][0] != cur:
            if cur is not None and check(ins, cur): res.append(cur)
            cur, ins = fns[k][0], []
        ins.append((a, m.group(2), m.group(3).strip()))
    if cur is not None and check(ins, cur): res.append(cur)
    open(out, "w").write("".join(f"{a:x}\n" for a in res))
    print(f"funciones que usan el ebp de quien las llama: {len(res)}")


if __name__ == "__main__":
    main()
