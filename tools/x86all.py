"""Traducir TODO el .text con x86c.py, por lotes y en paralelo (roadmap 1.3).

Uso: python3 x86all.py roa.exe zdis_all.txt funciones.tsv SALIDA_DIR [tipos] [procesos]
  funciones.tsv: de funcs.py. tipos: lista separada por comas (gml,rt,eh); por defecto gml,rt
  (los funclets de excepcion solo corren si se lanza una excepcion: ver docs/TRADUCTOR.md).
Escribe SALIDA_DIR/tNNNN.c (trozos de ~16 MB de C, con la cabecera de prototipos aparte en
SALIDA_DIR/protos.h) e imprime: funciones, instrucciones, lo que no se traduce (por forma de
operandos) y errores. Solo traduce las instrucciones alcanzables desde la entrada; los datos que
objdump decodifica dentro de la funcion salen como `;`.
Todo lo que genera deriva del juego: solo en work/ o fuera del repositorio."""
import collections, os, re, sys
from multiprocessing import Pool

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import x86c
import funcs

G = None


def shape(op, a):
    """forma de los operandos para agrupar lo no traducido: mov r16,m16 ..."""
    out = []
    for o in [s.strip() for s in re.split(r",(?![^\[]*\])", a)] if a else []:
        m = re.match(r"^(BYTE|WORD|DWORD|QWORD|XMMWORD|TBYTE|FWORD) PTR", o)
        if m: out.append("m" + {"BYTE": "8", "WORD": "16", "DWORD": "32", "QWORD": "64", "XMMWORD": "128",
                                "TBYTE": "80", "FWORD": "48"}[m.group(1)])
        elif o in x86c.R32: out.append("r32")
        elif o in x86c.R16: out.append("r16")
        elif o in x86c.R8L or o in x86c.R8H: out.append("r8")
        elif o.startswith("xmm"): out.append("xmm")
        elif o.startswith("st"): out.append("st")
        elif re.match(r"^(0x[0-9a-f]+|\d+)$", o): out.append("imm")
        elif "[" in o: out.append("m")
        else: out.append(o)
    return f"{op} {','.join(out)}"


def init(exe, ents):
    global G
    g = x86c.Gen.__new__(x86c.Gen)
    g.pe = x86c.PE(exe)
    g.entries = ents
    g.externs = set()
    g.nnative = 0
    G = g


def work(job):
    lo, hi, ins = job
    seen = funcs.reach(ins, lo, G.pe)
    f = x86c.Fn(G, lo, ins)
    tr = f.tr
    reach = {ins[i][0] for i in range(len(ins)) if seen[i]}
    f.tr = lambda addr, op, a, nxt: tr(addr, op, a, nxt) if addr in reach else ";"
    G.externs = set()
    try:
        src = f.emit()
        err = None
    except Exception as e:  # noqa: BLE001 - se informa y se sigue
        src, err = f"/* f_{lo:x}: error del traductor: {type(e).__name__} */\n", f"{type(e).__name__}: {e}"[:200]
    un = collections.Counter()
    for m in re.finditer(r"UNIMPL\(0x[0-9a-f]+\); /\* (\S+) ?([^*]*)\*/", src):
        un[shape(m.group(1), m.group(2).strip())] += 1
    return lo, len(reach), un, src, err, sorted(G.externs)


def main():
    exe, dis, tsv, out = sys.argv[1:5]
    kinds = set((sys.argv[5] if len(sys.argv) > 5 else "gml,rt").split(","))
    nproc = int(sys.argv[6]) if len(sys.argv) > 6 else 8
    os.makedirs(out, exist_ok=True)
    rows = [l.rstrip("\n").split("\t") for l in open(tsv)][1:]
    fns = [(int(r[0], 16), int(r[1], 16), r[3]) for r in rows]
    ents = {lo for lo, _, _ in fns}
    want = {lo for lo, _, k in fns if k in kinds}

    def jobs():
        k, buf = 0, []
        for a, op, x in funcs.lines(dis):
            while k < len(fns) and a >= fns[k][1]:
                if buf and fns[k][0] in want: yield (fns[k][0], fns[k][1], buf)
                buf = []; k += 1
            if k < len(fns) and a >= fns[k][0]: buf.append((a, op, x))
        if k < len(fns) and buf and fns[k][0] in want: yield (fns[k][0], fns[k][1], buf)

    un, errs, externs = collections.Counter(), [], set()
    nf = ni = 0; shard = 0; size = 0
    fo = open(os.path.join(out, f"t{shard:04d}.c"), "w")
    fo.write('#include "protos.h"\n')
    with Pool(nproc, initializer=init, initargs=(exe, ents)) as p:
        for lo, n, u, src, err, ext in p.imap(work, jobs(), chunksize=64):
            nf += 1; ni += n; un.update(u); externs.update(ext)
            if err: errs.append((lo, err))
            fo.write("\n/*FN*/\n" + src + "\n"); size += len(src)
            if size > 16 << 20:
                fo.close(); shard += 1; size = 0
                fo = open(os.path.join(out, f"t{shard:04d}.c"), "w"); fo.write('#include "protos.h"\n')
            if nf % 20000 == 0: sys.stderr.write(f"  {nf} funciones, {ni} instrucciones\n")
    fo.close()
    with open(os.path.join(out, "protos.h"), "w") as fh:
        fh.write('#include "x86rt.h"\n#include "rt_native.h"\n')
        for lo in sorted(want): fh.write(f"uint64_t f_{lo:x}(uint32_t, uint32_t, uint32_t);\n")
        for x in sorted(externs): fh.write(f"extern uint64_t {x}(uint32_t, uint32_t, uint32_t);\n")
    tot = sum(un.values())
    print(f"funciones {nf}, instrucciones alcanzables {ni}, sin traducir {tot} "
          f"({100 * tot / max(1, ni):.4f} %), errores {len(errs)}, externas {len(externs)}, trozos {shard + 1}")
    for k, c in un.most_common(40): print(f"  sin traducir: {k} x{c}")
    for lo, e in errs[:15]: print(f"  error en {lo:x}: {e}")
    with open(os.path.join(out, "externas.txt"), "w") as fe: fe.write("\n".join(sorted(externs)) + "\n")


if __name__ == "__main__":
    main()
