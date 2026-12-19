"""Objetos rapidos: los archivos con uso real (tratados por cold.py) con -O2; el resto, los de build_all.sh (GML con -Os).
Uso (Windows, desde la raiz): python tools/build_hot.py <lista de .c> <carpeta de .c tratados> <.o de partida> <.o de salida> [procesos=7]
Ejemplo: python tools/build_hot.py work/tmp/hot.txt work/h2/ccold work/home/rv/all_o3 work/home/rv/all_o4
Si la salida ya existe, solo rehace los .o mas viejos que su .c tratado."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
lista, src, base, out = sys.argv[1:5]; np = int(sys.argv[5]) if len(sys.argv) > 5 else 7
sdk = os.environ.get('VITASDK', 'C:/vitasdk')
G = sdk + '/bin/arm-vita-eabi-gcc' + ('.exe' if os.name == 'nt' else '')
CF = '-O2 -mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing -w -pipe -I tools -I work/h2/c'.split() + os.environ.get('DEFS', '').split()  # DEFS: variantes (p. ej. -DRTN_INLINE_REAL)
env = dict(os.environ, PATH=sdk + '/bin' + os.pathsep + os.environ['PATH'])
hot = open(lista).read().split(); hs = {f[:-2] + '.o' for f in hot}
os.makedirs(out, exist_ok=True)
for f in os.listdir(base):
    if f.endswith('.o') and f not in hs: shutil.copy2(os.path.join(base, f), os.path.join(out, f))
def one(f):
    c = src + '/' + f; o = out + '/' + f[:-2] + '.o'
    if os.path.exists(o) and os.path.getmtime(o) >= os.path.getmtime(c): return 0
    r = subprocess.run([G] + CF + ['-c', c, '-o', o + '.t'], env=env, capture_output=True, text=True, creationflags=0x4000 if os.name == 'nt' else 0)
    if r.returncode: print('FALLO', f, r.stderr[-300:], flush=True); return 1
    os.replace(o + '.t', o); return 0
with ThreadPoolExecutor(np) as ex: bad = sum(ex.map(one, sorted(hot, key=lambda f: -os.path.getsize(src + '/' + f))))
print(len(hot), 'archivos, fallos', bad); sys.exit(bool(bad))
