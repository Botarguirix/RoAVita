import re,sys
sys.path.insert(0,"tools")
src=open("tools/x86c.py",encoding="utf8").read()
ns={}
exec(re.search(r"^NATIVE = \{.*?^NATIVE_TAIL[^\n]*",src,re.S|re.M)[0],ns)
h=open("tools/rt_native.h",encoding="utf8").read()
pop={int(a,16):int(b) for a,b in re.findall(r"RTN_POP_([0-9a-f]+) (\d+)",h)}
fn=sorted({int(x,16) for x in re.findall(r"^FN\(([0-9a-f]+)\)",open("tools/rt_engine.c",encoding="utf8").read(),re.M)})
skip={0x578ee3e,0x5780fca,0x5604e40}
with open("work/directo/nat.txt","w") as f:
    for a in sorted(ns["NATIVE"]): f.write(f"{a:x} rtn {pop[a]} {'t' if a in ns['NATIVE_TAIL'] else 'c'}\n")
    for a in fn:
        if a not in skip: f.write(f"{a:x} fn 0 t\n")
print(len(ns["NATIVE"]),len(fn),set(pop[a] for a in ns["NATIVE"]))
