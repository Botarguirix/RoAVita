"""Partida en red de 3 o 4 copias del arnes de PC, con botones al azar repetibles. Compara el estado de todas paso a paso.
Uso: python tools/h2/red_varios.py <nombre> <copias> <segundos> [%perdida] [semilla] [puerto]   (nombre nuevo cada vez: no borra nada)
H2_AUTO=solo: entrada directa a la seleccion (red_auto) sin que nadie pulse nada; H2_AUTO=pelea: eligen y pelean"""
import os, random, re, subprocess, sys
R = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..")); nom, n, secs = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
loss, seed, port = (int(x) for x in (sys.argv[4:] + ["0", "1", "28100"][len(sys.argv) - 4:])); D = os.path.join(R, "work", nom)
if os.path.exists(D): sys.exit("ya existe " + D)
EXE = r"C:\Program Files (x86)\Steam\steamapps\common\Rivals of Aether\RivalsofAether.exe"
def pads(r):
    o = "600:1000,900:1000,1200:1000,1500:1000,1700:1000,1900:1000,2100:1000,2300:0010,2500:1000,2700:1000".split(","); t = 3050
    while t < 30000 and len(o) < 900:
        d = r.choice([0, 0x10000, 0x20000, 0x40000, 0x80000, 0x50000, 0x60000, 0x90000, 0xA0000]); b = r.choice([0x1000, 0x2000, 0x4000, 0x8000, 0x100, 0x200, 0])
        if d | b: o.append("%d:%x:%d" % (t, d | b, r.randint(3, 20)))
        t += r.randint(14, 30)
    return ",".join(o)
def pelea(k):  # con H2_AUTO: todos unidos ya en la seleccion (paso ~700); elegir, empezar y golpes al azar
    o = "800:40000:20,850:80000:8,900:1000:6,1300:0010:6,1700:1000:6,1900:1000:6,"  # el mismo para todos: el numero de jugador no es el de la copia
    return o + ",".join(x for x in pads(random.Random(seed + 1000 * k)).split(",") if int(x.split(":")[0]) > 2500)
def turno(k):  # TURNO=1: cada uno entra en la seleccion cuando ya estan los anteriores, como con consolas de verdad
    if k: return "%d:1000,%d:1000," % (2000 + 400 * k, 2200 + 400 * k) + ",".join(x for x in pads(random.Random(seed + 1000 * k)).split(",") if int(x.split(":")[0]) > 4600)
    return "600:1000,900:1000,1200:1000,1500:1000,1700:1000,3900:0010,4150:1000,4400:1000," + ",".join(x for x in pads(random.Random(seed)).split(",") if int(x.split(":")[0]) > 4600)
ps = []
for k in range(n):
    c = os.path.join(D, "c%d" % (k + 1)); os.makedirs(c + r"\home"); os.makedirs(c + r"\frames")
    e = dict(os.environ, H2_HOME=c + r"\home", H2_NOSTEAM="1", H2_TURNOS="1", H2_DUMP=os.environ.get("DUMP", "1000"), H2_REDLOG="1", H2_TURBO="1",
             H2_PADS="" if os.environ.get("H2_AUTO") == "solo" else pelea(k) if os.environ.get("H2_AUTO") == "pelea" else turno(k) if os.environ.get("TURNO") else pads(random.Random(seed + 1000 * k)), H2_RED="%d:%d:%d:0:%d" % (port + k, port, loss, n))
    if k: e["H2_SALTA"] = str(k + 1)  # cada copia salta dibujos distintos, como consolas a distinto ritmo
    ps.append(subprocess.Popen([os.path.join(R, "work", "h2", "rivals_h2.exe"), EXE], cwd=c, env=e, stdout=open(c + r"\run.txt", "w"), stderr=subprocess.STDOUT))
for p in ps:
    try: p.wait(secs if p is ps[0] else 1)
    except subprocess.TimeoutExpired: pass
for p in ps: p.kill(); p.wait()
L = []
for k in range(n):
    c = os.path.join(D, "c%d" % (k + 1)); t = open(c + r"\h2_log.txt", errors="replace").read()
    print("== %d" % (k + 1), "|".join(re.findall(r"soy el \d|red: paso \d+|DESINC[^\n]*|EXCEP[^\n]*|perdido al[^\n]*|saltados \d+", t)[-4:])); q = c + r"\red_pasos.txt"
    L.append(open(q, errors="replace").read().split("\n")[:-1] if os.path.exists(q) else [])
m = min(map(len, L)); dif = next((i for i in range(m) if len({x[i] for x in L}) > 1), None)
print("pasos comparados:", m, "| primera diferencia:", dif if dif is not None else "ninguna")
if dif is not None: print("\n".join(x[dif][:160] for x in L))
