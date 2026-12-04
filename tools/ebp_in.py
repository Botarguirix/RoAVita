"""Funciones que reciben registros DE QUIEN LAS LLAMA (los leen antes de escribirlos), fuera del
convenio normal (pila + ecx/edx):
  - bloques __finally de MSVC llamados con `call` desde su funcion madre: usan su ebp;
  - _alloca / __chkstk: reciben el tamano en eax;
  - otras auxiliares de la CRT con convenio propio.
Uso: python3 ebp_in.py zdis_all.txt funciones.tsv salida.txt
Recorre cada funcion (gml, rt) siguiendo el flujo desde la entrada y anota si alguna instruccion
alcanzable lee eax, ebx, esi, edi o ebp (o una parte: al, bx, si...) antes de que se escriba
en ese camino. `push` de ebx/esi/edi/ebp no cuenta (solo los guarda); `call` escribe eax.
x86c.py lee la lista (X86C_EBP_IN): quien llama deja todos sus registros en g_r y la funcion
arranca con ellos (el nombre del archivo viene de cuando solo se pasaba ebp).
"""
import bisect
import re
import sys

PARTS = {"eax": "eax", "ax": "eax", "al": "eax", "ah": "eax", "ebx": "ebx", "bx": "ebx", "bl": "ebx", "bh": "ebx",
         "esi": "esi", "si": "esi", "edi": "edi", "di": "edi", "ebp": "ebp", "bp": "ebp"}
TOK = re.compile(r"\b(eax|ax|al|ah|ebx|bx|bl|bh|esi|si|edi|di|ebp|bp)\b")
FULL = {"eax", "ebx", "esi", "edi", "ebp"}
SAVE = {"ebx", "esi", "edi", "ebp"}


def regs_read(op, x, saved=SAVE):
    """Registros del conjunto que lee la instruccion. saved: los que la funcion guarda y restaura
    (push al entrar y pop del mismo registro despues): ese push no es un uso."""
    if op == "push" and x in saved: return set()          # guardarlo no es usarlo
    if op in ("xor", "sub") and "," in x:
        a, b = (t.strip() for t in x.split(",", 1))
        if a == b: return set()                          # xor reg,reg: solo escribe
    if "," in x and op in ("mov", "lea", "movzx", "movsx", "pop", "setne", "sete"):
        dst, src = x.split(",", 1)
        r = {PARTS[t] for t in TOK.findall(src)}
        d = dst.strip()
        if "[" in d: r |= {PARTS[t] for t in TOK.findall(d)}   # direccion de destino
        elif d not in FULL and d in PARTS: r.add(PARTS[d])     # escritura parcial: conserva el resto
        return r
    if op in ("pop",) and x in PARTS: return set()
    return {PARTS[t] for t in TOK.findall(x)}


def regs_written(op, x):
    if op == "call": return {"eax"}
    if op == "leave": return {"ebp"}
    if op == "pop" and x in FULL: return {x}
    if op in ("cmp", "test", "push") or "," not in x: return set()
    d = x.split(",")[0].strip()
    return {d} if d in FULL else set()


def eax_thru(ins, lo):
    """Algun camino llega a `ret` sin escribir eax: la funcion devuelve el eax de quien la llamo
    (__security_check_cookie, __SEH_epilog4...: MSVC deja el resultado en eax y las llama antes de
    volver). En el C traducido cada funcion devuelve su propio eax: hay que pasarle el de fuera."""
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    seen = set(); stack = [(0, False)] if ins and ins[0][0] == lo else []
    while stack:
        i, w = stack.pop()
        while i < len(ins) and (i, w) not in seen:
            seen.add((i, w))
            a, op, x = ins[i]
            w = w or "eax" in regs_written(op, x) or (op in ("xor", "sub") and x.replace(" ", "") in ("eax,eax",))
            if op == "ret":
                if not w: return True
                break
            if op in ("int3", "hlt", "ud2"): break
            if op.startswith("j"):
                m = re.match(r"^0x([0-9a-f]+)$", x)
                if m and int(m.group(1), 16) in idx: stack.append((idx[int(m.group(1), 16)], w))
                if op == "jmp": break
            i += 1
    return False


def check(ins, lo):
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    # un push de ebx/esi/edi/ebp solo es "guardar" si la funcion lo restaura (pop del mismo
    # registro, o leave para ebp); si no, es un argumento (push esi; call _unlock_file; pop ecx)
    saved = {x for _, op, x in ins if op == "pop" and x in SAVE} | ({"ebp"} if any(op == "leave" for _, op, _ in ins) else set())
    seen = set(); stack = [(0, frozenset())] if ins and ins[0][0] == lo else []
    while stack:
        i, written = stack.pop()
        while i < len(ins) and (i, written) not in seen:
            seen.add((i, written))
            a, op, x = ins[i]
            if regs_read(op, x, saved) - written: return True
            written = written | regs_written(op, x)
            if written >= FULL or op in ("ret", "int3", "hlt", "ud2"): break
            if op.startswith("j"):
                m = re.match(r"^0x([0-9a-f]+)$", x)
                if m and int(m.group(1), 16) in idx: stack.append((idx[int(m.group(1), 16)], written))
                if op == "jmp": break
            i += 1
    return False


XMM_FULLW = {"movsd", "movss", "movaps", "movapd", "movdqa", "movdqu", "movups", "movupd", "movq", "movd",
             "cvtsi2sd", "cvtsi2ss", "cvtdq2pd", "cvtps2pd", "cvtpd2ps", "cvtss2sd", "cvtsd2ss"}


def xmm_access(op, x, r):
    """'w' si la instruccion escribe xmm r entero sin leerlo, 'r' si lo lee, None si no lo toca."""
    if not re.search(rf"\b{r}\b", x): return None
    ops = [t.strip() for t in re.split(r",(?![^\[]*\])", x)]
    if ops and ops[0] == r:
        if op in XMM_FULLW and not any(r == o for o in ops[1:]): return "w"
        if op in ("xorps", "xorpd", "pxor", "subps", "subpd") and len(ops) == 2 and ops[1] == r: return "w"
    return "r"


def xmm_in(ins, lo, regs=("xmm0", "xmm1")):
    """La funcion lee xmm0/xmm1 al entrar antes de escribirlos (__dtol3 recibe el double en xmm0)."""
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    for r in regs:
        seen = set(); stack = [0] if ins and ins[0][0] == lo else []
        while stack:
            i = stack.pop()
            while i < len(ins) and i not in seen:
                seen.add(i)
                a, op, x = ins[i]
                acc = xmm_access(op, x, r)
                if acc == "r": return True
                if acc == "w" or op in ("ret", "int3", "hlt", "ud2"): break
                if op.startswith("j"):
                    m = re.match(r"^0x([0-9a-f]+)$", x)
                    if m and int(m.group(1), 16) in idx: stack.append(idx[int(m.group(1), 16)])
                    if op == "jmp": break
                i += 1
    return False


def xmm_out_targets(ins):
    """Destinos de call cuyo xmm0 lee quien llama justo despues (__ltod3 devuelve el double en xmm0)."""
    res = set()
    for i, (a, op, x) in enumerate(ins):
        m = re.match(r"^0x([0-9a-f]+)$", x) if op == "call" else None
        if not m: continue
        for _, op2, x2 in ins[i + 1:i + 14]:
            acc = xmm_access(op2, x2, "xmm0")
            if acc == "r": res.add(int(m.group(1), 16)); break
            if acc == "w" or op2 in ("call", "ret", "jmp") or op2.startswith("j"): break
    return res


ECX = re.compile(r"\b(ecx|cx|cl|ch)\b")


def regs_out_targets(ins):
    """Destinos de call cuyo ecx lee quien llama justo despues: auxiliares que devuelven valores en
    registros ademas de edx:eax (__aulldvrm/__alldvrm: el resto en ebx:ecx). En codigo normal ecx
    no sobrevive a una llamada y nunca se lee despues."""
    res = set()
    for i, (a, op, x) in enumerate(ins):
        m = re.match(r"^0x([0-9a-f]+)$", x) if op == "call" else None
        if not m: continue
        for _, op2, x2 in ins[i + 1:i + 12]:
            if not ECX.search(x2):
                if op2 in ("call", "ret", "jmp") or op2.startswith("j"): break
                continue
            ops = [t.strip() for t in re.split(r",(?![^\[]*\])", x2)]
            if ops and ops[0] == "ecx" and op2 in ("mov", "lea", "pop", "movzx", "movsx") and not ECX.search(",".join(ops[1:])):
                break  # se escribe antes de leerse
            if ops and ops[0] == "ecx" and op2 in ("xor", "sub") and len(ops) == 2 and ops[1] == "ecx": break
            res.add(int(m.group(1), 16)); break
    return res


def main():
    dis, tsv, out = sys.argv[1:4]
    xin = []; xout = set(); rout = set()
    fns = sorted((int(r[0], 16), int(r[1], 16)) for r in (l.rstrip("\n").split("\t") for l in open(tsv))
                 if r[0] != "inicio" and r[3] in ("gml", "rt"))
    los = [lo for lo, _ in fns]
    res = []; thru = []; cur = None; ins = []
    for line in open(dis):
        m = re.match(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*)$", line)
        if not m: continue
        a = int(m.group(1), 16)
        k = bisect.bisect_right(los, a) - 1
        if k < 0 or a >= fns[k][1]: continue
        if fns[k][0] != cur:
            if cur is not None:
                if check(ins, cur): res.append(cur)
                elif eax_thru(ins, cur): thru.append(cur)
                if xmm_in(ins, cur): xin.append(cur)
                xout |= xmm_out_targets(ins)
                rout |= regs_out_targets(ins)
            cur, ins = fns[k][0], []
        ins.append((a, m.group(2), m.group(3).strip()))
    if cur is not None:
        if check(ins, cur): res.append(cur)
        elif eax_thru(ins, cur): thru.append(cur)
        if xmm_in(ins, cur): xin.append(cur)
        xout |= xmm_out_targets(ins)
        rout |= regs_out_targets(ins)
    open(out + ".rout", "w").write("".join(f"{a:x}\n" for a in sorted(rout)))
    open(out, "w").write("".join(f"{a:x}\n" for a in res))
    open(out + ".eax", "w").write("".join(f"{a:x}\n" for a in thru))
    open(out + ".xin", "w").write("".join(f"{a:x}\n" for a in xin))
    open(out + ".xout", "w").write("".join(f"{a:x}\n" for a in sorted(xout)))
    print(f"funciones que reciben registros de quien las llama: {len(res)}; que devuelven su eax: {len(thru)}; "
          f"que reciben xmm0/xmm1: {len(xin)}; que devuelven xmm0: {len(xout)}; que devuelven ecx/ebx: {len(rout)}")


if __name__ == "__main__":
    main()
