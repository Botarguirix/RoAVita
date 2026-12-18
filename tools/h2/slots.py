# huecos del marco (esi+K / ebp-K) en el C traducido de una funcion: cuantos accesos y cuantos huecos "escapan" (su direccion se usa como valor)
import re,sys,glob,collections
pre=sys.argv[1]; src=""
for f in glob.glob("work/h2/c/*.c"):
    t=open(f,errors="ignore").read()
    if f"_{pre}" in t or f"f_{pre}(" in t: src+=t
body="".join(m.group(0) for m in re.finditer(r"^(?:static )?uint(?:32|64)_t [cf]_%s\w*\([^)]*\) \{.*?^\}"%pre, src, re.M|re.S))
acc=collections.Counter(); esc=collections.Counter(); other=0
for m in re.finditer(r"(LD(?:8|16|32|64|D|F)?|ST(?:8|16|32|64|D|F)?)\(\(uint32_t\)\((esi|ebp|esp)([+-]0x[0-9a-f]+u)\)", body): acc[(m[2],m[3])]+=1
for m in re.finditer(r"(?<!LD32\()(?<!ST32\()(?<!LD8\()(?<!ST8\()(?<!LDD\()(?<!STD\()(?<!LD64\()(?<!ST64\()(?<!LD16\()(?<!ST16\()\(uint32_t\)\((esi|ebp|esp)([+-]0x[0-9a-f]+u)\)", body): esc[(m[1],m[2])]+=1
tot=sum(acc.values()); keys=set(acc)
import os
W=int(os.environ.get("W","16"))
def off(k): return int(k[1].rstrip("u").replace("0x",""),16)*(1 if k[1][0]=="+" else -1)
E={}
for k in esc:
    E.setdefault(k[0],[]).append(off(k))
def escapes(k):
    o=off(k); return any(e<=o<e+W for e in E.get(k[0],[]))
prom=sum(v for k,v in acc.items() if k[0]!='esp' and not escapes(k))
print(f"{pre}: {len(body)//1024} KiB de C, {tot} accesos a huecos fijos, {len(keys)} huecos; sin escapar (esi/ebp): {prom} accesos ({100*prom/max(tot,1):.0f} %)")
print("  todos los LD/ST:", len(re.findall(r"\b(?:LD|ST)(?:8|16|32|64|D|F)?\(", body)))
