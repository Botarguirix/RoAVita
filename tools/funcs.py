"""Delimitar las funciones de TODO el .text (roadmap 1.4), en streaming.

Uso: python3 funcs.py roa.exe zdis_all.txt gmltable.json funciones.tsv
  zdis_all.txt: objdump -d -M intel --no-show-raw-insn de todo el .text, solo las lineas de
  instruccion ("  addr:\\tinsn"), en orden.

Entradas de funcion:
  - tabla gml_ (gmltable.json)
  - destinos de `call 0x...` directos
  - punteros a codigo de la tabla .reloc: ranuras fuera de .text (vtables, tablas de funciones) y
    operandos inmediatos dentro de una instruccion (push/mov de una direccion: callbacks, SEH)
Cada funcion va de su entrada a la siguiente. Dentro se sigue el flujo desde la entrada
(saltos, jcc, tablas de switch acotadas por el `cmp reg, N` previo) para separar el codigo
alcanzable de los datos que objdump decodifica como instrucciones (tablas, relleno).

Salida (TSV): inicio fin nombre tipo(gml|rt) instrucciones alcanzables bytes_inalcanzables
              saltos_fuera tablas"""
import json, os, re, struct, sys
from array import array

TEXT_LO, TEXT_HI = 0x401000, 0x57BC7EB


class PE:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        nsec, optsz = struct.unpack_from("<H", d, pe + 6)[0], struct.unpack_from("<H", d, pe + 20)[0]
        o = pe + 24
        self.base = struct.unpack_from("<I", d, o + 28)[0]
        self.entry = self.base + struct.unpack_from("<I", d, o + 16)[0]  # AddressOfEntryPoint (CRT)
        relrva, relsz = struct.unpack_from("<II", d, o + 96 + 5 * 8)
        self.secs, s = [], o + optsz
        for _ in range(nsec):
            vs, va, rs, ro = struct.unpack_from("<IIII", d, s + 8)
            self.secs.append((self.base + va, max(vs, rs), ro, rs))
            s += 40
        self.relocs = array("I")
        p = self.off(self.base + relrva); end = p + relsz
        while p < end:
            page, size = struct.unpack_from("<II", d, p)
            if size < 8: break
            for i in range((size - 8) // 2):
                e = struct.unpack_from("<H", d, p + 8 + 2 * i)[0]
                if e >> 12 == 3: self.relocs.append(self.base + page + (e & 0xFFF))
            p += size

    def off(self, va):
        for sva, vs, ro, rs in self.secs:
            if sva <= va < sva + rs: return ro + va - sva
        return None

    def u32(self, va):
        o = self.off(va)
        return None if o is None else struct.unpack_from("<I", self.d, o)[0]


def lines(path):
    for l in open(path, encoding="utf-8", errors="replace"):
        p = l.rstrip("\n").split("\t")
        a = p[0].strip()
        if not a.endswith(":"): continue
        ins = p[-1].split("<")[0].split("#")[0].strip() if len(p) > 1 else "(bad)"
        op, _, x = ins.partition(" ")
        yield int(a[:-1], 16), op, x.strip()


def reach(ins, lo, pe, st=None):
    """Instrucciones alcanzables desde la entrada `lo` siguiendo el flujo dentro de `ins`
    (lista ordenada de (addr, op, args)). Devuelve un bytearray paralelo a `ins`.
    st (opcional) recibe: out = saltos directos que salen de la funcion, tables = jmp por tabla."""
    idx = {a: i for i, (a, _, _) in enumerate(ins)}
    seen = bytearray(len(ins)); stack = [0] if ins and ins[0][0] == lo else []
    outj = tables = 0
    outt = []
    while stack:
        i = stack.pop()
        while i < len(ins) and not seen[i]:
            seen[i] = 1
            a, op, x = ins[i]
            if op in ("ret", "int3", "hlt", "ud2") or op == "(bad)": break
            if op.startswith("j"):
                m = re.match(r"^0x([0-9a-f]+)$", x)
                if m:
                    t = int(m.group(1), 16)
                    if t in idx: stack.append(idx[t])
                    else: outj += 1; outt.append(t)
                    if op == "jmp": break
                    i += 1; continue
                m = re.match(r"^DWORD PTR \[(e[a-z]{2})\*4\+0x([0-9a-f]+)\]$", x)
                if op == "jmp" and m:
                    tables += 1
                    reg, tb = m.group(1), int(m.group(2), 16)
                    cnt = None
                    for j in range(i - 1, max(i - 5, -1), -1):
                        mm = re.match(rf"^{reg},(0x[0-9a-f]+|\d+)$", ins[j][2].replace(" ", ""))
                        if ins[j][1] in ("cmp", "and") and mm: cnt = int(mm.group(1), 0) + 1; break
                    c = 0
                    while cnt is None or c < cnt:
                        v = pe.u32(tb + 4 * c)
                        if v is None or v not in idx or c > 4096: break
                        stack.append(idx[v]); c += 1
                    break
                if op == "jmp": break   # jmp indirecto (dispatch): fin del camino
            i += 1
    if st is not None: st["out"], st["tables"], st["outt"] = outj, tables, outt
    return seen


def main():
    exe, dis, table, out = sys.argv[1:5]
    pe = PE(exe)
    gml = json.load(open(table))
    names = {}
    for n, a in gml.items(): names.setdefault(a, n)
    n = TEXT_HI - TEXT_LO
    start = bytearray(n)          # 1 = comienzo de instruccion (barrido lineal de objdump)
    after_term = bytearray(n)     # 1 = la instruccion anterior es ret/jmp/int3 (no se llega cayendo)
    prev_op = "ret"
    ninsn = 0
    calls = set()
    tables = {}                   # base de tabla de switch -> casos (None si no hay cmp previo)
    hist = []
    sys.stderr.write("pasada 1: barrido\n")
    for a, op, x in lines(dis):
        start[a - TEXT_LO] = 1; ninsn += 1
        if prev_op in ("ret", "jmp", "int3"): after_term[a - TEXT_LO] = 1
        prev_op = op
        if op == "call" and re.match(r"^0x[0-9a-f]+$", x): calls.add(int(x, 16))
        elif op == "jmp" and "*4+0x" in x:
            m = re.match(r"^DWORD PTR \[(e[a-z]{2})\*4\+0x([0-9a-f]+)\]$", x)
            if m:
                cnt = None
                for _, hop, hx in reversed(hist):
                    mm = re.match(rf"^{m.group(1)},(0x[0-9a-f]+|\d+)$", hx.replace(" ", ""))
                    if hop in ("cmp", "and") and mm: cnt = int(mm.group(1), 0) + 1; break
                tables[int(m.group(2), 16)] = cnt
        hist.append((a, op, x))
        if len(hist) > 5: hist.pop(0)
    # ranuras de las tablas de switch (en este exe estan en .rdata): no son entradas de funcion
    relset = set(pe.relocs)
    tslots = set()
    for tb, cnt in tables.items():
        i = 0
        while (cnt is None and i < 4096) or (cnt is not None and i < cnt):
            if tb + 4 * i not in relset: break
            tslots.add(tb + 4 * i); i += 1
    sys.stderr.write(f"tablas de switch {len(tables)} ({sum(1 for c in tables.values() if c is None)} sin cmp), "
                     f"ranuras {len(tslots)}\n")
    # punteros a codigo desde .reloc
    rel_out, rel_imm = set(), set()
    for slot in pe.relocs:
        v = pe.u32(slot)
        if v is None or not (TEXT_LO <= v < TEXT_HI) or not start[v - TEXT_LO]: continue
        if slot in tslots: continue
        if TEXT_LO <= slot < TEXT_HI:
            if not start[slot - TEXT_LO]: rel_imm.add((slot, v))   # inmediato dentro de una instruccion
        else:
            rel_out.add(v)
    entries = set(a for a in names if TEXT_LO <= a < TEXT_HI and start[a - TEXT_LO])
    nbad_calls = sum(1 for c in calls if TEXT_LO <= c < TEXT_HI and not start[c - TEXT_LO])
    entries |= {c for c in calls if TEXT_LO <= c < TEXT_HI and start[c - TEXT_LO]}
    entries |= rel_out
    # el punto de entrada del PE: ninguna llamada ni .reloc lo nombra (solo el cargador de Windows)
    if TEXT_LO <= pe.entry < TEXT_HI and start[pe.entry - TEXT_LO]: entries.add(pe.entry)
    # los inmediatos de .reloc dentro del codigo incluyen tambien tablas de switch (jmp [r*4+T])
    # y destinos de esas tablas: solo cuentan como entrada si la ranura NO esta en una tabla.
    # Se resuelve en la pasada 2 (se ve que instruccion contiene la ranura).
    imm = {}
    for slot, v in rel_imm: imm.setdefault(slot, v)
    sys.stderr.write(f"instrucciones {ninsn}; entradas: gml {len(names)}, call {len(calls)} "
                     f"({nbad_calls} a mitad de instruccion), reloc fuera de .text {len(rel_out)}, "
                     f"inmediatos {len(imm)}\n")
    # pasada 2: inmediatos que estan dentro de una instruccion que no es un jmp por tabla
    imm_slots = sorted(imm)
    k = 0; prev = None; added = 0
    for a, op, x in lines(dis):
        while k < len(imm_slots) and imm_slots[k] < a:
            s = imm_slots[k]
            if prev and prev[0] < s and not (prev[1] == "jmp" and "*4+" in prev[2]):
                if imm[s] not in entries: entries.add(imm[s]); added += 1
            k += 1
        prev = (a, op, x)
    sys.stderr.write(f"inmediatos que son punteros a funcion: {added}\n")
    in_text = set()
    tbytes = set()  # solo los bytes de las tablas (datos): nunca son entrada
    nfalse = 0
    for tb, cnt in tables.items():
        if TEXT_LO <= tb < TEXT_HI and cnt:
            # una "tabla" cuyos bytes contienen el destino de un call no es una tabla: es codigo
            if any(a in calls for a in range(tb, tb + 4 * cnt)): nfalse += 1; continue
            # una tabla de saltos de verdad solo tiene direcciones de codigo cercanas (la misma funcion);
            # si alguna entrada no lo es, son otros bytes (relleno int3, thunks) leidos como tabla
            vals = [pe.u32(tb + 4 * k) for k in range(cnt)]
            if any(v is None or not (TEXT_LO <= v < TEXT_HI) or abs(v - tb) >= 0x10000 for v in vals): nfalse += 1; continue
            for k in range(cnt):
                in_text.update(range(tb + 4 * k, tb + 4 * k + 4))
                tbytes.update(range(tb + 4 * k, tb + 4 * k + 4))
                v = pe.u32(tb + 4 * k)
                if v is not None: in_text.add(v)
    in_text -= calls  # un destino directo de call siempre es una funcion de verdad
    sys.stderr.write(f"tablas dentro de .text descartadas por contener destinos de call: {nfalse}\n")
    gone = entries & in_text
    entries -= in_text
    sys.stderr.write(f"tablas de salto dentro de .text: {sum(1 for t in tables if TEXT_LO <= t < TEXT_HI)}; "
                     f"entradas quitadas (bytes de tabla o sus destinos): {len(gone)}\n")
    # pasada 3: por funcion, alcanzabilidad desde la entrada. Se repite si aparecen entradas nuevas:
    # destinos de saltos que salen de su funcion y caen en una instruccion a la que no se llega
    # cayendo (detras de ret/jmp/int3): son funciones que solo se alcanzan por llamada de cola
    # (p. ej. __scrt_common_main_seh desde el punto de entrada). Las colas compartidas de verdad
    # (se llega tambien cayendo) siguen como externas.
    cont = set()
    for vuelta in range(4):
        ents = sorted(entries)
        sys.stderr.write(f"funciones {len(ents)}\n")
        outt = delimit(ents, dis, out, pe, names)
        # tambien colas compartidas (se llega cayendo): x86c llama a la continuacion al caer. Un destino
        # de tabla al que salta codigo de otra funcion es una entrada legitima: solo se excluyen los
        # bytes de las tablas (antes se excluian tambien sus destinos y se perdian thunks)
        new = {t for t in outt if TEXT_LO <= t < TEXT_HI and start[t - TEXT_LO]} - entries - tbytes
        dbg = int(os.environ.get("FUNCS_DEBUG", "0"), 16)
        if dbg:
            sys.stderr.write(f"  depuracion {dbg:x}: en salidas {dbg in outt}, comienzo {bool(start[dbg - TEXT_LO])}, "
                             f"ya entrada {dbg in entries}, en bytes de tabla {dbg in tbytes}, nueva {dbg in new}\n")
        if not new: break
        sys.stderr.write(f"vuelta {vuelta + 1}: {len(new)} entradas nuevas por llamada de cola\n")
        entries |= new
        cont |= new
    # continuaciones: se llega por jmp desde otra funcion (llamada de cola o un trozo de la madre
    # separado por un bloque __finally). x86c les pasa todos los registros (X86C_CONT).
    open(out + ".cont", "w").write("".join(f"{a:x}\n" for a in sorted(cont)))


def delimit(ents, dis, out, pe, names):
    import bisect
    outt_all = set()
    fo = open(out, "w")
    fo.write("inicio\tfin\tnombre\ttipo\tinstrucciones\talcanzables\tbytes_inalcanzables\tsaltos_fuera\ttablas\n")
    tot = dict(fn=0, ins=0, reach=0, unreach_b=0, out=0)
    cur, buf = 0, []

    def flush(lo, hi, ins):
        if not ins: return
        st = {}
        seen = reach(ins, lo, pe, st)
        outj, tables = st["out"], st["tables"]
        outt_all.update(st["outt"])
        r = sum(seen)
        ub = sum((ins[i + 1][0] if i + 1 < len(ins) else hi) - ins[i][0] for i in range(len(ins)) if not seen[i])
        nm = names.get(lo, "")
        # funclet de desenrollado de excepciones (MSVC): recupera el marco del padre al empezar
        # (lea esi,[ebp-X]; mov ebp,[esi+Y]). Solo corre si se lanza una excepcion C++.
        head = ins[:4]
        eh = any(op == "lea" and x.startswith("esi,[ebp-") for _, op, x in head) and \
            any(op == "mov" and x.startswith("ebp,DWORD PTR [esi+") for _, op, x in head)
        kind = "gml" if nm.startswith("gml_") else "eh" if eh else "rt"
        fo.write(f"{lo:x}\t{hi:x}\t{nm}\t{kind}\t{len(ins)}\t{r}\t{ub}\t{outj}\t{tables}\n")
        tot["fn"] += 1; tot["ins"] += len(ins); tot["reach"] += r; tot["unreach_b"] += ub; tot["out"] += outj
        k = kind
        tot[k + "_n"] = tot.get(k + "_n", 0) + 1
        tot[k + "_b"] = tot.get(k + "_b", 0) + hi - lo
        tot[k + "_i"] = tot.get(k + "_i", 0) + r

    nxt = ents[0] if ents else TEXT_HI
    lo = None
    for a, op, x in lines(dis):
        if a >= nxt:
            if lo is not None: flush(lo, nxt, buf)
            k = bisect.bisect_right(ents, a) - 1
            lo = ents[k]; buf = []
            nxt = ents[k + 1] if k + 1 < len(ents) else TEXT_HI
        if lo is not None: buf.append((a, op, x))
    if lo is not None: flush(lo, nxt, buf)
    fo.close()
    for k, t in (("gml", "GML"), ("rt", "runtime y bibliotecas"), ("eh", "funclets de excepcion")):
        sys.stderr.write(f"  {t:24s} funciones {tot.get(k + '_n', 0):7d}  {tot.get(k + '_b', 0) / 2**20:6.1f} MiB  "
                         f"instrucciones alcanzables {tot.get(k + '_i', 0)}\n")
    sys.stderr.write(
        f"instrucciones {tot['ins']}, alcanzables {tot['reach']} ({100 * tot['reach'] / max(1, tot['ins']):.1f} %), "
        f"bytes inalcanzables {tot['unreach_b'] / 2**20:.2f} MiB, saltos que salen de su funcion {tot['out']}\n")
    return outt_all


if __name__ == "__main__":
    main()
