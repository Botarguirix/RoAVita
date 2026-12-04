"""Corrige el desensamblado lineal (zdis_all.txt) detras de las tablas de salto que MSVC pone
DENTRO de .text (memcpy y similares de la CRT: `jmp [reg*4+T]` con T en el codigo).
objdump decodifica los bytes de la tabla como instrucciones y se desincroniza: la primera
instruccion real despues de la tabla, y a veces los destinos de los casos, quedan a mitad de una
instruccion falsa. Para cada tabla (tamano por el `cmp reg, N` o el `and reg, mascara` previos)
se vuelve a desensamblar desde el final de la tabla hasta que coincide con el original, y se
sustituye ese tramo; los bytes de la tabla se quitan (son datos).
Uso: python3 fixtext.py roa.exe zdis_all.txt zdis_fix.txt
"""
import bisect
import re
import subprocess
import sys

TEXT_LO, TEXT_HI = 0x401000, 0x57BC7EB
LINE = re.compile(r"^\s*([0-9a-f]+):\t")
JT = re.compile(r"^\s*([0-9a-f]+):\tjmp\s+DWORD PTR \[(e[a-z]{2})\*4\+0x([0-9a-f]+)\]")
WIN = 0x600


def main():
    exe, dis, out = sys.argv[1:4]
    # pasada 1: tablas dentro de .text
    hist, tables = [], {}
    for line in open(dis):
        m = JT.match(line)
        if m:
            reg, t = m.group(2), int(m.group(3), 16)
            if TEXT_LO <= t < TEXT_HI and t not in tables:
                cnt = None
                for h in reversed(hist):
                    mm = re.search(rf"\t(cmp|and)\s+{reg},(0x[0-9a-f]+|\d+)$", h.replace(" ", "").replace("\t", "\t", 1)) \
                        or re.search(rf"\t(cmp|and)\s+{reg},\s*(0x[0-9a-f]+|\d+)\s*$", h)
                    if mm: cnt = int(mm.group(2), 0) + 1; break
                if cnt and cnt <= 256: tables[t] = cnt
        hist.append(line.rstrip("\n"))
        if len(hist) > 5: hist.pop(0)
    sys.stderr.write(f"tablas dentro de .text con limite: {len(tables)}\n")
    # ventanas [T, T+WIN): lineas originales (pasada 2) y desensamblado nuevo desde el final
    wins = sorted(tables)
    old = {t: [] for t in wins}
    for line in open(dis):
        m = LINE.match(line)
        if not m: continue
        a = int(m.group(1), 16)
        k = bisect.bisect_right(wins, a) - 1
        if k >= 0 and a < wins[k] + WIN: old[wins[k]].append((a, line))
    fixes = {}  # inicio de la tabla -> (fin del tramo sustituido, lineas nuevas)
    for t in wins:
        start = t + 4 * tables[t]
        r = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", f"--start-address=0x{start:x}",
                            f"--stop-address=0x{t + WIN:x}", exe], capture_output=True, text=True).stdout
        new = [(int(m.group(1), 16), l + "\n") for l in r.splitlines() for m in [LINE.match(l)] if m]
        olds = {a for a, _ in old[t]}
        end = next((a for a, _ in new if a in olds), None)
        if end is None: continue
        fixes[t] = (end, [l for a, l in new if a < end])
    sys.stderr.write(f"tramos corregidos: {len(fixes)}\n")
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
