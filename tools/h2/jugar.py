"""Jugar en directo en el arnes de PC (un jugador, reloj fijo, sin limite de velocidad, partidas aparte).
  python tools/h2/jugar.py <nombre> abre [carpeta home de partida]   arranca en work/<nombre> (carpeta nueva)
  python tools/h2/jugar.py <nombre> a b:20 r+a:5 w:60 k2 ...          botones (pasos: 6 y 24 de pausa), w = esperar, kN = KO al luchador N, pQ,X,Y = cursor Q a X,Y;
                                                                      al acabar deja work/<nombre>/captura.png
  python tools/h2/jugar.py <nombre> cierra"""
import os, shutil, subprocess, sys, time
B = dict(a=0x1000, b=0x2000, x=0x4000, y=0x8000, st=0x10, sel=0x20, lb=0x100, rb=0x200, u=1, d=2, l=4, r=8,
         R=0x10000, L=0x20000, U=0x40000, D=0x80000, H=0x100000)  # palanca izquierda; +H = a medias (andar)
EXE = "C:/Program Files (x86)/Steam/steamapps/common/Rivals of Aether/RivalsofAether.exe"
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
name, cmds = sys.argv[1], sys.argv[2:]
d = os.path.join(root, "work", name); pid = os.path.join(d, "pid.txt"); cap = os.path.join(d, "captura.bmp")


def alive():
    try: n = open(pid).read()
    except OSError: return False
    return n in subprocess.run(["tasklist", "/FI", "PID eq " + n, "/NH"], capture_output=True, text=True).stdout


def do(line, limit):
    if not alive(): sys.exit(name + ": el juego no esta en marcha (mirar h2_log.txt)")
    if os.path.exists(cap): os.remove(cap)
    with open(os.path.join(d, "mando.tmp"), "w") as f: f.write(line + " ")
    os.replace(os.path.join(d, "mando.tmp"), os.path.join(d, "mando.txt")); t = time.time(); i = 0
    while not os.path.exists(cap):
        time.sleep(0.1); i += 1
        if i % 20 == 0 and not alive(): sys.exit(name + ": se ha cerrado (mirar h2_log.txt)")
        if time.time() - t > limit: print(name, "sin respuesta: mirar h2_log.txt"); return
    time.sleep(0.1)
    from PIL import Image
    Image.open(cap).convert("RGB").resize((960, 540)).save(os.path.join(d, "captura.png")); print(name, "ok, %.0f s" % (time.time() - t))


if cmds[0] == "abre":
    if len(cmds) > 1 and not os.path.isdir(cmds[1]): sys.exit("no existe la carpeta de partida " + cmds[1])
    if os.path.exists(d): sys.exit("ya existe " + d + ": usar otro nombre (no se borra nada)")
    os.makedirs(os.path.join(d, "frames")); home = os.path.join(d, "home")
    shutil.copytree(cmds[1], home) if len(cmds) > 1 else os.makedirs(home)
    env = dict(os.environ, H2_HOME=home, H2_NOSTEAM="1", H2_TURNOS="1", H2_TURBO="1", H2_MANDO="1", H2_DUMP="100000000",
               H2_RED="%d:0:0:0:1" % (28100 + sum(map(ord, name)) % 800))
    p = subprocess.Popen([os.path.join(root, "work", "h2", "rivals_h2.exe"), EXE], cwd=d, env=env, stdout=open(os.path.join(d, "run.txt"), "w"), stderr=subprocess.STDOUT)
    open(pid, "w").write(str(p.pid)); do("0:600", 90)
elif cmds[0] == "cierra":
    subprocess.run(["taskkill", "/PID", open(pid).read(), "/F"], capture_output=True)
else:
    o = []
    for c in cmds:
        if c[0] == "k" and c[1:].isdigit(): o.append(c + " 0:30"); continue
        if c == "nan": o.append("n 0:10"); continue  # prueba de angulos con NaN
        if c[0] == "p" and "," in c: o.append(c + " 0:12"); continue
        k, _, n = c.partition(":")
        if k == "w": o.append("0:%d" % int(n or 60))
        else: o.append("%x:%d 0:24" % (sum(B[x] for x in k.split("+")), int(n or 6)))
    do(" ".join(o), 110)
