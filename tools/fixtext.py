"""Corrige el desensamblado lineal (zdis_all.txt) donde objdump se desincroniza:
  1) detras de las tablas de salto que MSVC pone DENTRO de .text (memcpy y similares de la CRT:
     `jmp [reg*4+T]` con T en el codigo). objdump decodifica los bytes de la tabla como
     instrucciones; la primera instruccion real despues de la tabla, y a veces los destinos de los
     casos, quedan a mitad de una instruccion falsa. Tamano de la tabla: `cmp reg, N` o
     `and reg, mascara` previos. Los bytes de la tabla se quitan (son datos).
  2) en los destinos de `call` directo que caen a mitad de una instruccion (codigo precedido de
     datos o relleno que objdump leyo como instrucciones).
Para cada tramo se vuelve a desensamblar desde el punto bueno hasta que coincide con el original
y se sustituye.
Uso: python3 fixtext.py roa.exe zdis_orig.txt zdis_fix.txt   (siempre sobre el desensamblado original)
"""
import bisect
import os
import re
import subprocess
import sys

TEXT_LO, TEXT_HI = 0x401000, 0x57BC7EB
LINE = re.compile(r"^\s*([0-9a-f]+):\t")
JT = re.compile(r"^\s*([0-9a-f]+):\tjmp\s+DWORD PTR \[(e[a-z]{2})\*4\+0x([0-9a-f]+)\]")
CALL = re.compile(r"^\s*([0-9a-f]+):\tcall\s+0x([0-9a-f]+)\s*$")
BR = re.compile(r"^\s*[0-9a-f]+:\t(?:call|j[a-z]+)\s+0x([0-9a-f]+)\s*$")
# punteros a codigo como constante (funciones integradas que se registran, retrollamadas):
# `push 0x55607a0`, `mov reg, 0x...`, `mov DWORD PTR [...], 0x...`; no direcciones de memoria
IMM = re.compile(r"^\s*[0-9a-f]+:\t(?:push\s+|mov\s+(?:e[a-z]{2}|DWORD PTR \[[^\]]*\]),)0x([0-9a-f]+)\s*$")
MOVZX = re.compile(r"\tmovzx\s+(e[a-z]{2}),\s*BYTE PTR \[e[a-z]{2}\+0x([0-9a-f]+)\]")
WIN = 0x600


def main():
    exe, dis, out = sys.argv[1:4]
    # pasada 1: tablas dentro de .text, destinos de call y comienzos de instruccion
    n = TEXT_HI - TEXT_LO
    starts = bytearray(n)
    hist, tables, calls, targets = [], {}, set(), {}
    for line in open(dis):
        m = LINE.match(line)
        if m:
            a = int(m.group(1), 16)
            if TEXT_LO <= a < TEXT_HI: starts[a - TEXT_LO] = 1
        mc = CALL.match(line)
        if mc: calls.add((int(mc.group(1), 16), int(mc.group(2), 16)))
        mb = BR.match(line) or IMM.match(line)
        if mb: t_ = int(mb.group(1), 16); targets[t_] = targets.get(t_, 0) + 1
        mj = JT.match(line)
        if mj:
            reg, t = mj.group(2), int(mj.group(3), 16)
            if TEXT_LO <= t < TEXT_HI and t not in tables:
                cnt = None
                for h in reversed(hist):
                    mm = re.search(rf"\t(cmp|and)\s+{reg},\s*(0x[0-9a-f]+|\d+)\s*$", h)
                    if mm: cnt = int(mm.group(2), 0) + 1; break
                # switch con tabla de indices de un byte (movzx reg, [reg+T2]; jmp [reg*4+T]): el
                # limite cuenta los bytes de T2, y el codigo que sigue empieza detras de T2
                t2 = None
                for h in reversed(hist):
                    mz = MOVZX.search(h)
                    if mz and mz.group(1) == reg: t2 = int(mz.group(2), 16); break
                if cnt and cnt <= 256: tables[t] = (cnt, t2)
        hist.append(line.rstrip("\n"))
        if len(hist) > 5: hist.pop(0)
    # tramos: clave = donde empieza lo que se sustituye; valor = desde donde se desensambla de nuevo
    # solo donde objdump de verdad se desincronizo: si la primera instruccion tras la tabla ya
    # empieza donde debe, el tramo esta bien (reescribirlo estropeaba codigo bueno: tablas mal
    # detectadas o con tamano erroneo hacian decodificar desalineado)
    def resume(t, c, t2):
        return t2 + c if t2 is not None and t < t2 < t + 0x1000 else t + 4 * c
    spans = {t: resume(t, c, t2) for t, (c, t2) in tables.items()
             if TEXT_LO <= resume(t, c, t2) < TEXT_HI and not starts[resume(t, c, t2) - TEXT_LO]}
    nbad = 0
    # un `call` decodificado dentro de una tabla de .text es un falso (bytes de la tabla de memcpy
    # en 0x577dfc4 daban `call 0x17d57b0` y se cortaba codigo bueno de un script GML)
    tr = sorted((t, resume(t, c_, t2)) for t, (c_, t2) in tables.items())
    trs = [a for a, _ in tr]
    def in_table(a):
        k = bisect.bisect_right(trs, a) - 1
        return k >= 0 and a < tr[k][1]
    for site, c in calls:
        if in_table(site): continue
        if not (TEXT_LO <= c < TEXT_HI) or starts[c - TEXT_LO]: continue
        L = next((c - k for k in range(1, 16) if c - k >= TEXT_LO and starts[c - k - TEXT_LO]), None)
        if L is not None and L not in spans: spans[L] = c; nbad += 1
    sys.stderr.write(f"tablas dentro de .text con limite: {len(tables)}; destinos de call a mitad de instruccion: {nbad}\n")
    # pasada 2: lineas originales de cada ventana [clave, clave+WIN)
    keys = sorted(spans)
    old = {k: [] for k in keys}
    for line in open(dis):
        m = LINE.match(line)
        if not m: continue
        a = int(m.group(1), 16)
        k = bisect.bisect_right(keys, a) - 1
        if k >= 0 and a < keys[k] + WIN: old[keys[k]].append((a, line))
    fixes = {}  # clave -> (fin del tramo sustituido, lineas nuevas)
    rejected = 0
    for k in keys:
        start = spans[k]
        r = subprocess.run([os.environ.get("OBJDUMP") or "objdump", "-d", "-M", "intel", "--no-show-raw-insn", f"--start-address=0x{start:x}",
                            f"--stop-address=0x{k + WIN:x}", exe], capture_output=True, text=True).stdout
        new = [(int(m.group(1), 16), l + "\n") for l in r.splitlines() for m in [LINE.match(l)] if m]
        olds = {a for a, _ in old[k] if a > start}
        end = next((a for a, _ in new if a in olds), None)
        if end is None: continue
        # validacion: no romper ningun destino de salto/call que antes era comienzo de instruccion
        # (una tabla con tamano mal detectado hace empezar a decodificar a mitad de codigo bueno)
        # solo cuentan los destinos a los que salta algo DE FUERA del tramo: los bytes de una tabla
        # mal decodificados traen saltos falsos (ja 0x...) que no hay que proteger
        inner = {}
        for a, l in old[k]:
            mb = (BR.match(l) or IMM.match(l)) if a < end else None
            if mb: t_ = int(mb.group(1), 16); inner[t_] = inner.get(t_, 0) + 1
        real = {t_ for t_, c_ in targets.items() if c_ > inner.get(t_, 0)}
        before = {a for a, _ in old[k] if a < end and a in real}
        after = {a for a, _ in new if a < end and a in real}
        if before - after: rejected += 1; continue
        fixes[k] = (end, [l for a, l in new if a < end])
    sys.stderr.write(f"tramos rechazados (romperian destinos buenos): {rejected}; tramos corregidos: {len(fixes)}\n")
    # pasada 3: escribir con los tramos sustituidos
    fs = sorted(fixes)
    written = set()
    with open(out, "w") as fo:
        for line in open(dis):
            m = LINE.match(line)
            if m:
                a = int(m.group(1), 16)
                k = bisect.bisect_right(fs, a) - 1
                if k >= 0 and a < fixes[fs[k]][0]:
                    if fs[k] not in written:  # primera linea del tramo: va el desensamblado nuevo
                        fo.writelines(fixes[fs[k]][1]); written.add(fs[k])
                    continue
            fo.write(line)


if __name__ == "__main__":
    main()
