"""Conversor de Rivals of Aether para PS Vita: de TU copia de Steam a un VPK personal y sus datos.
Uso normal: doble clic en CONVERTIR.bat (raiz del repo). A mano, desde la raiz:
  python -X utf8 tools/convertidor/convertir.py [--juego CARPETA] [--procesos N] [--trabajo work/conv] [--salida work/para_la_vita]
                                                [--hasta juego|traducir|compilar|vpk|datos] [--comprobar]
Pasos: herramientas, copia del juego (SHA-256), traducir (x86 -> C), compilar (ARM), VPK, datos.
Se puede cortar y repetir: cada paso, y cada archivo compilado, se aprovecha si nada de lo que usa ha cambiado.
No descarga el juego ni envia nada. Todo lo que sale deriva del juego: carpetas ignoradas por git, solo para uso personal."""
import argparse, ctypes, glob, hashlib, json, os, re, shutil, struct, subprocess, sys, threading, time, zlib
from concurrent.futures import ThreadPoolExecutor, as_completed

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHA = {"RivalsofAether.exe": "920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8",
       "data.win": "2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751"}
ARM = "-mcpu=cortex-a9 -mthumb -mfpu=neon -mfloat-abi=hard -fno-strict-aliasing".split()
MOTOR = 0x5520000                       # desde aqui el .exe es motor y CRT: por velocidad; antes, GML: por tamano
SIN_SUSTITUIR = {"578ee3e", "5780fca", "5604e40"}
LIBS = ("vorbisfile vorbis ogg SceAudio_stub vitaGL vitashark SceShaccCgExt mathneon taihen_stub SceShaccCg_stub SceKernelDmacMgr_stub "
        "SceNet_stub SceNetCtl_stub ScePspnetAdhoc_stub SceRtc_stub SceGxm_stub SceDisplay_stub SceCommonDialog_stub SceAppMgr_stub "
        "SceSysmodule_stub SceCtrl_stub ScePower_stub SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceIofilemgr_stub stdc++ m").split()
NT = os.name == "nt"
EXE = ".exe" if NT else ""
BAJA = {"creationflags": 0x4000} if NT else {}   # prioridad por debajo de lo normal: el PC se puede seguir usando
LOG = None
ENV = dict(os.environ, PYTHONUTF8="1", LC_ALL="C")


class Error(Exception): pass


def log(s):
    if LOG: LOG.write(time.strftime("%H:%M:%S ") + s + "\n"); LOG.flush()


def di(s=""): print(s, flush=True); log(s)


def paso(n, s): di(); di(f"[{n}/6] {s}")


def corre(cmd, que, **k):
    log("$ " + " ".join(map(str, cmd))); r = subprocess.run(cmd, env=ENV, cwd=REPO, capture_output=True, text=True, encoding="utf-8", errors="replace", **BAJA, **k)
    for t in (r.stdout, r.stderr):
        if t.strip(): log(t.rstrip()[-20000:])
    if r.returncode: raise Error(f"Fallo al {que}.\n" + "\n".join((r.stderr or r.stdout).strip().splitlines()[-6:]))
    return r.stdout


def py(script, *a, que): return corre([sys.executable, "-X", "utf8", "tools/" + script, *map(str, a)], que)


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        while b := f.read(1 << 20): h.update(b)
    return h.hexdigest()


def huella(*cosas):
    """Huella de textos y archivos: un paso se repite solo si cambia algo de lo que usa."""
    h = hashlib.sha256()
    for c in cosas:
        if os.path.isfile(c): h.update(open(c, "rb").read().replace(b"\r\n", b"\n"))
        else: h.update(str(c).encode())
        h.update(b"\0")
    return h.hexdigest()


class Sello:
    """<carpeta>/<nombre>.ok guarda la huella con la que se termino el paso."""
    def __init__(s, nombre, h, *salidas): s.p, s.h, s.o = os.path.join(W, nombre + ".ok"), h, salidas
    def vale(s): return os.path.exists(s.p) and open(s.p).read() == s.h and all(os.path.exists(x) for x in s.o)
    def pon(s): open(s.p, "w").write(s.h)


def tiempo(s): return f"{int(s // 3600)} h {int(s % 3600 // 60):02d} min" if s >= 3600 else f"{int(s // 60)} min {int(s % 60):02d} s"


def ram_libre():
    if not NT: return 4096
    class M(ctypes.Structure): _fields_ = [("n", ctypes.c_uint32), ("l", ctypes.c_uint32)] + [(c, ctypes.c_uint64) for c in "abcdefg"]
    m = M(); m.n = ctypes.sizeof(M); ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)); return m.b >> 20


# 1. herramientas -----------------------------------------------------------------------------------------------------
LOC = os.path.join(REPO, "work", "herramientas")   # lo que baja preparar.py


def faltan_libs(sdk): return [l for l in LIBS if l != "vitaGL" and not os.path.exists(f"{sdk}/arm-vita-eabi/lib/lib{l}.a")]


def busca_sdk():
    D = [os.path.join(LOC, "vitasdk"), os.environ.get("VITASDK"), "C:/vitasdk", "C:/msys64/usr/local/vitasdk", os.path.expanduser("~/vitasdk")]
    return next((d for d in D if d and os.path.exists(os.path.join(d, "bin", "arm-vita-eabi-gcc" + EXE)) and not faltan_libs(d)), None)


def busca_objdump():
    for o in (LOC + "/binutils/ucrt64/bin/objdump.exe", os.environ.get("OBJDUMP"), "C:/msys64/ucrt64/bin/objdump.exe", "C:/msys64/mingw64/bin/objdump.exe",
              "C:/msys64/mingw32/bin/objdump.exe", shutil.which("objdump")):
        if not o or not os.path.exists(o): continue
        try: r = subprocess.run([o, "-i"], capture_output=True, text=True, env=dict(ENV, PATH=os.path.dirname(o) + os.pathsep + ENV["PATH"]))   # sus DLL estan junto a el
        except OSError: continue
        if "pei-i386" in r.stdout: return o


def herramientas():
    if not (3, 9) <= sys.version_info[:2]: raise Error("Hace falta Python 3.9 o posterior.")
    falta = []
    for m, p in (("numpy", "numpy"), ("PIL", "Pillow"), ("audioop", "audioop-lts")):
        try:
            import warnings; warnings.simplefilter("ignore"); __import__(m)
        except ImportError: falta.append(p)
    lz = False
    try: import lz4.block; lz = True  # noqa: E401,F401
    except ImportError:
        for d in [*glob.glob("C:/msys64/*/bin/liblz4.dll")]:
            try: ctypes.CDLL(d); ENV["LIBLZ4"] = d; lz = True; break
            except OSError: pass
    if not lz: falta.append("lz4")
    if falta: raise Error("Faltan paquetes de Python. Instalalos con:\n  python -m pip install " + " ".join(falta))
    sdk = busca_sdk()
    if not sdk: raise Error("No encuentro VitaSDK con todas sus librerias. Abre CONVERTIR.bat, que lo prepara, o indica su carpeta en la variable VITASDK.")
    ENV["VITASDK"] = sdk; ENV["PATH"] = os.path.join(sdk, "bin") + os.pathsep + ENV["PATH"]
    od = busca_objdump()
    if not od: raise Error("No encuentro objdump (binutils para Windows). Con MSYS2: pacman -S mingw-w64-ucrt-x86_64-binutils")
    v = subprocess.run([G("gcc"), "-dumpfullversion"], capture_output=True, text=True, env=ENV).stdout.strip()
    di(f"  VitaSDK: {sdk} (gcc {v})"); di(f"  objdump: {od}")
    return od, v


def G(t): return os.path.join(ENV["VITASDK"], "bin", (t if t.startswith("vita-") else "arm-vita-eabi-" + t) + EXE)


# 2. copia del juego --------------------------------------------------------------------------------------------------
def busca_juego(pedido):
    if pedido:
        p = pedido.strip().strip('"')
        return os.path.dirname(p) if os.path.isfile(p) else p
    raices = ["C:/Program Files (x86)/Steam", "C:/Program Files/Steam", os.path.expanduser("~/.steam/steam")]
    if NT:
        import winreg
        for h, k, n in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"), (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try: raices.insert(0, winreg.QueryValueEx(winreg.OpenKey(h, k), n)[0])
            except OSError: pass
    for r in list(raices):
        try: raices += [x.replace("\\\\", "/") for x in re.findall(r'"path"\s+"([^"]+)"', open(r + "/steamapps/libraryfolders.vdf", encoding="utf-8", errors="replace").read())]
        except OSError: pass
    for r in raices:
        d = r + "/steamapps/common/Rivals of Aether"
        if os.path.exists(d + "/RivalsofAether.exe"): return d
    if sys.stdin and sys.stdin.isatty():
        di("  No la encuentro en Steam. Arrastra aqui la carpeta del juego y pulsa Intro:"); return busca_juego(input("  > ") or ".")
    raise Error("No encuentro Rivals of Aether en Steam. Indica la carpeta con --juego.")


def juego(pedido):
    d = busca_juego(pedido)
    for f, h in SHA.items():
        p = os.path.join(d, f)
        if not os.path.exists(p): raise Error(f"En {d} no esta {f}: no es la carpeta del juego.")
        if sha(p) != h:
            raise Error(f"{f} no es el de la version admitida (Steam 2.1.9.1, build 18481652).\n"
                        "Si tienes el juego modificado, en Steam: Propiedades > Archivos instalados > Verificar integridad.\nSi Steam ya tiene otra version, este conversor aun no la admite.")
    di(f"  {d}\n  Version correcta."); return d


# 3. traducir ---------------------------------------------------------------------------------------------------------
def traducir(d, od, np):
    exe = f"{W}/roa.exe"; dis, tsv, c = f"{W}/zdis_all.txt", f"{W}/funciones.tsv", f"{W}/c"
    T = [f"{REPO}/tools/{x}" for x in ("petable.py", "fixtext.py", "funcs.py", "ebp_in.py", "abi.py", "x86c.py", "x86all.py", "rt_native.h")]
    s = Sello("traducir", huella(SHA["RivalsofAether.exe"], *T), c + "/externas.txt", tsv)
    if s.vale(): di("  Ya estaba hecho."); return
    if not os.path.exists(exe) or os.path.getsize(exe) != os.path.getsize(d + "/RivalsofAether.exe"): shutil.copyfile(d + "/RivalsofAether.exe", exe)
    t = time.time(); di("  Desensamblando el .exe...")
    p = subprocess.Popen([od, "-d", "-j", ".text", "-M", "intel", "--no-show-raw-insn", exe], stdout=subprocess.PIPE,
                         env=dict(ENV, PATH=os.path.dirname(od) + os.pathsep + ENV["PATH"]), **BAJA)
    ok = re.compile(rb" +[0-9a-f]+:"); n = 0
    with open(dis + ".t", "wb") as f:
        for l in p.stdout:
            if ok.match(l): f.write(l.replace(b"\r\n", b"\n")); n += 1
    if p.wait() or n != 22268251: raise Error(f"objdump ha dado {n} instrucciones y se esperaban 22268251 (version de objdump distinta?).")
    pa = ENV["PATH"]; ENV.update(OBJDUMP=od, PATH=os.path.dirname(od) + os.pathsep + pa)   # datos dentro del codigo: objdump se descoloca y hay que repasarlos
    py("fixtext.py", exe, dis + ".t", dis, que="repasar el desensamblado"); ENV["PATH"] = pa; os.remove(dis + ".t")
    di("  Buscando las funciones del juego...")
    py("petable.py", exe, f"{W}/gmltable.json", que="leer la tabla de funciones")
    py("funcs.py", exe, dis, f"{W}/gmltable.json", tsv, que="delimitar las funciones")
    py("ebp_in.py", dis, tsv, f"{W}/ebp_in.txt", que="analizar los registros")
    py("abi.py", exe, dis, tsv, f"{W}/abi.txt", que="analizar las llamadas")
    ENV.update(X86C_ABI=f"{W}/abi.txt", X86C_EBP_IN=f"{W}/ebp_in.txt", X86C_CONT=tsv + ".cont", X86C_LOGRET="")
    di("  Traduciendo a C (unos minutos)...")
    if os.path.isdir(c): shutil.rmtree(c)     # solo lo que genero este mismo paso
    o = py("x86all.py", exe, dis, tsv, c, "gml,rt", np, que="traducir")
    if "errores 0," not in o: raise Error("El traductor ha dejado funciones sin traducir (ver el registro).")
    os.remove(dis); s.pon(); di(f"  Hecho en {tiempo(time.time() - t)}: {len(os.listdir(c))} archivos.")


# 4. compilar ---------------------------------------------------------------------------------------------------------
LAB = re.compile(r"^L[0-9a-f]+:;$"); IFG = re.compile(r"^  if \((.*)\) goto (L[0-9a-f]+);$")


def marcas():
    """frio.bin: que bloques del juego casi nunca se ejecutan (medido jugando en el PC). Con el, los archivos que mas se usan se
    compilan con -O2 y esos bloques apartados: un 8 % mas rapido en la consola. Sin el, todo el GML va con -Os."""
    p = next((x for x in (f"{REPO}/tools/convertidor/frio.bin", f"{REPO}/work/convertidor/frio.bin") if os.path.exists(x)), None)
    if not p: return {}, ""
    b = zlib.decompress(open(p, "rb").read()); n = struct.unpack_from("<I", b)[0]; R = {}; q = 0; v = b[4 + n:]
    for l in b[4:4 + n].decode().split("\n"): f, k = l.split(); R[f] = (q, int(k)); q += int(k)
    return {f: (v, a, k) for f, (a, k) in R.items()}, sha(p)


def enfria(src, m):
    v, a, k = m; i = a; L = src.split("\n")
    for j, l in enumerate(L):
        c = l[:1]
        if c == "L" and LAB.match(l):
            if v[i >> 2] >> 2 * (i & 3) & 3: L[j] = l[:-1] + " __attribute__((cold));"
            i += 1
        elif c == " " and l.startswith("  if (") and (g := IFG.match(l)):
            z = v[i >> 2] >> 2 * (i & 3) & 3
            if z: L[j] = f"  if (__builtin_expect(!!({g[1]}), {int(z == 1)})) goto {g[2]};"
            i += 1
    if i - a != k: raise Error("Las marcas de velocidad (frio.bin) no corresponden a esta traduccion.")
    return "\n".join(L)


def sustituidas():
    """funciones del motor que tools/rt_engine.c trae reescritas"""
    t = open(f"{REPO}/tools/rt_engine.c", encoding="utf-8").read()
    return set(re.findall(r"^FN\(([0-9a-f]+)\)", t, re.M)) - SIN_SUSTITUIR


def compilar(v, np):
    c, o, h = f"{W}/c", f"{W}/o", f"{W}/caliente"; os.makedirs(o, exist_ok=True); os.makedirs(h, exist_ok=True)
    M, hm = marcas(); S = sustituidas(); DEF = re.compile(r"^uint64_t f_([0-9a-f]+)\(uint32_t esp[^;]*\{", re.M)
    base = huella(v, " ".join(ARM), f"{REPO}/tools/x86rt.h", f"{REPO}/tools/rt_native.h", c + "/protos.h", hm)
    try: hecho = json.load(open(f"{W}/hecho.json"))
    except (OSError, ValueError): hecho = {}
    fs = sorted(f for f in os.listdir(c) if f.endswith(".c")); di(f"  {len(fs)} archivos, {np} a la vez" + ("" if M else " (sin marcas de velocidad)"))
    vistas = set(); cerrojo = threading.Lock(); gcc = G("gcc")

    def uno(f):
        src = open(f"{c}/{f}", encoding="utf-8").read(); defs = DEF.findall(src); mias = [a for a in defs if a in S]
        opt = "-O2" if f in M or (f[0] == "t" and defs and int(defs[0], 16) >= MOTOR) else "-Os"
        k = huella(base, src, opt, ",".join(sorted(mias))); ob = f"{o}/{f[:-2]}.o"
        with cerrojo: vistas.update(mias)
        if hecho.get(f) == k and os.path.exists(ob): return f, k, 0
        a = f"{c}/{f}"
        if f in M: src = enfria(src, M[f])
        otra = [x for x in mias if any(re.search(rf"\bf_{x}[,(]", l) and not l.startswith(f"uint64_t f_{x}(") for l in src.split("\n"))] if mias else []
        if otra:   # el mismo archivo llama a una funcion sustituida: se renombra solo la definicion y las llamadas van a la nueva
            for x in mias: src = re.sub(rf"^uint64_t f_{x}(\(.*\{{)", rf"uint64_t orig_{x}\1", src, flags=re.M)
            opt = "-O2"
        if f in M or otra:
            a = f"{h}/{f}"
            with open(a, "w", encoding="utf-8", newline="\n") as z: z.write(src)
        r = subprocess.run([gcc, opt, *ARM, "-w", "-pipe", "-I", "tools", "-I", c, "-c", a, "-o", ob + ".t"], env=ENV, cwd=REPO, capture_output=True, text=True, errors="replace", **BAJA)
        if r.returncode:
            log(f"{f}: {r.stderr[-1500:]}"); mem = "out of memory" in r.stderr or "Killed" in r.stderr
            raise Error(f"No se pudo compilar {f}" + (": falta memoria. Cierra programas o repite con --procesos 2." if mem else " (ver el registro)."))
        if mias and not otra:
            corre([G("objcopy"), *sum((["--redefine-sym", f"f_{x}=orig_{x}"] for x in mias), []), ob + ".t"], "preparar " + f)
        os.replace(ob + ".t", ob)
        return f, k, 1

    peso = {f: os.path.getsize(f"{c}/{f}") + 20000 for f in fs}; tot = sum(peso.values()); ya = nuevo = 0; t = time.time(); ult = 0; n = 0
    with ThreadPoolExecutor(np) as ex:
        F = [ex.submit(uno, f) for f in sorted(fs, key=lambda f: -peso[f])]
        try:
            for i, q in enumerate(as_completed(F)):
                f, k, x = q.result(); hecho[f] = k; n += x
                if x: nuevo += peso[f]
                else: ya += peso[f]
                s = time.time() - t
                if s - ult > (2 if sys.stdout.isatty() else 60) or i == len(F) - 1:
                    ult = s; queda = s * (tot - ya - nuevo) / nuevo if nuevo else 0
                    m = f"  Compilando: {100 * (ya + nuevo) // tot:3d} %  ({i + 1} de {len(F)})  llevamos {tiempo(s)}, quedan unos {tiempo(queda)}   "
                    print(m, end="\r" if sys.stdout.isatty() else "\n", flush=True)
                    json.dump(hecho, open(f"{W}/hecho.t", "w")); os.replace(f"{W}/hecho.t", f"{W}/hecho.json")
        except BaseException:
            for q in F: q.cancel()
            json.dump(hecho, open(f"{W}/hecho.t", "w")); os.replace(f"{W}/hecho.t", f"{W}/hecho.json"); raise
    if S - vistas: raise Error("No encuentro estas funciones del motor: " + ", ".join(sorted(S - vistas)))
    if sys.stdout.isatty(): print()
    di(f"  Hecho en {tiempo(time.time() - t)}: {n} compilados, {len(fs) - n} aprovechados, {len(S)} funciones del motor sustituidas.")
    return [f"{o}/{f[:-2]}.o" for f in fs], base


# 5. VPK --------------------------------------------------------------------------------------------------------------
def vitagl(v, np):
    src = "tools/third_party/vitaGL"; d = f"{W}/vitaGL"; a = f"{d}/libvitaGL.a"; os.makedirs(d, exist_ok=True)
    fs = [f for k in ("source", "source/utils", "source/utils/preprocessor") for e in ("c", "cpp") for f in sorted(glob.glob(f"{REPO}/{src}/{k}/*.{e}"))]
    fl = ("-g -Wl,-q -O3 -ffast-math -mtune=cortex-a9 -mfpu=neon -Wno-incompatible-pointer-types -Wno-stringop-overflow -mfp16-format=ieee "
          "-DSKIP_SPLASHSCREEN -DHAVE_CUSTOM_HEAP -DHAVE_SHADER_CACHE -DDEPTH_STENCIL_HACK").split() + ['-DVGL_GIT_HASH="rivals1"', "-I", src + "/source"]
    s = Sello("vitagl", huella(v, " ".join(fl), *sorted(x for x in glob.glob(f"{REPO}/{src}/source/**/*", recursive=True) if os.path.isfile(x))), a)
    if s.vale(): return d
    di("  Compilando vitaGL...")

    def uno(f):
        r = os.path.relpath(f, REPO).replace("\\", "/"); ob = d + "/" + r[len(src) + 8:].replace("/", "_").rsplit(".", 1)[0] + ".o"
        corre([G("g++" if f.endswith("cpp") else "gcc"), *fl, *("-fexceptions -std=gnu++11 -Wno-write-strings".split() if f.endswith("cpp") else []), "-c", r, "-o", ob], "compilar vitaGL"); return ob
    with ThreadPoolExecutor(np) as ex: O = list(ex.map(uno, fs))
    if os.path.exists(a): os.remove(a)
    corre([G("gcc-ar"), "-rcs", a, *O], "crear libvitaGL.a"); s.pon(); return d


def imagenes(d, L):
    """Icono y pagina de la LiveArea, sacados de la pantalla de carga de la propia copia del usuario (o de work/livearea si existe)."""
    N = ("icon0.png", "pic0.png", "bg.png", "startup.png", "template.xml"); P = f"{REPO}/work/livearea"
    os.makedirs(L, exist_ok=True)
    if all(os.path.exists(f"{P}/{n}") for n in N):
        for n in N: shutil.copyfile(f"{P}/{n}", f"{L}/{n}")
        return
    from PIL import Image
    im = Image.open(d + "/splash.png").convert("RGB")
    if im.size != (960, 540): im = im.resize((960, 540), Image.LANCZOS)

    def pon(i, n):   # la Vita solo acepta PNG de 8 bits con paleta y sin transparencia
        q = i.quantize(256, Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG); p = q.getpalette(); q.putpalette((p + [0] * 768)[:768]); q.info.clear(); q.save(f"{L}/{n}", bits=8)
    logo = im.crop((272, 24, 692, 252)); z = logo.resize((128, 69), Image.LANCZOS); ic = im.crop((330, 260, 458, 388)); ic.paste(z, (0, 29))
    pon(ic, "icon0.png"); pon(im.resize((960, 544), Image.LANCZOS), "pic0.png")
    pon(im.crop((60, 0, 900, 450)).resize((840, 500), Image.LANCZOS), "bg.png"); pon(logo.resize((280, 158), Image.LANCZOS), "startup.png")
    open(f"{L}/template.xml", "w", newline="\n").write('<?xml version="1.0" encoding="utf-8"?>\n<livearea style="a1" format-ver="01.00" content-rev="2">\n'
        '  <livearea-background><image>bg.png</image></livearea-background>\n  <gate><startup-image>startup.png</startup-image></gate>\n</livearea>\n')


def vpk(d, v, objs, base, np):
    r = f"{W}/run"; os.makedirs(r, exist_ok=True); vg = vitagl(v, np)
    di("  Compilando la capa de la Vita..."); c = f"{W}/c"
    py("dispatch.py", f"{W}/roa.exe", f"{W}/funciones.tsv", c + "/externas.txt", r + "/dispatch.c", que="crear la tabla de funciones")
    cf = ["-O1", *ARM, "-I", "tools", "-I", c, "-I", "tools/vita_run", "-I", "tools/third_party/vitaGL/source"]  # la cabecera de vitaGL, la del repositorio: el VitaSDK descargado no la trae
    capa = [("main", "tools/vita_run/main.c")] + [(os.path.basename(x)[:-2], x) for x in ["tools/vita_run/com_tables.c", "tools/red.c"] +
            ["tools/vita_run/%s.c" % x for x in "red_vita com pool trace rtn_sym prof gfx gfxq port_opts mods_ui fontmod audio".split()] +
            sorted("tools/vita_run/" + os.path.basename(x) for x in glob.glob(f"{REPO}/tools/vita_run/imports_*.c"))]
    capa += [(x, f"tools/{x}.c") for x in ("imgload", "rt_native", "rt_text", "rt_engine")] + [("dispatch", r + "/dispatch.c")]
    with ThreadPoolExecutor(np) as ex:
        list(ex.map(lambda x: corre([G("gcc"), *cf, *(["-O2"] if x[0] == "rt_engine" else []), "-w", "-c", x[1], "-o", f"{r}/{x[0]}.o"], "compilar " + x[1]), capa))
    di("  Enlazando...")
    lista = [f"{r}/{n}.o" for n, _ in capa[:-1]] + [f"{r}/dispatch.o"] + objs
    open(r + "/objs.txt", "w").write("\n".join('"%s"' % x.replace("\\", "/") for x in lista) + "\n")
    corre([G("gcc"), "-L" + vg, "-Wl,-q,--wrap=sceGxmBeginScene,--wrap=sceGxmCreateRenderTarget", "-o", r + "/rivals.elf", "@" + r + "/objs.txt", *("-l" + x for x in LIBS)], "enlazar")
    di("  Creando el VPK...")
    corre([G("vita-elf-create"), r + "/rivals.elf", r + "/rivals.velf"], "crear el ejecutable")
    corre([G("vita-make-fself"), "-c", "-a", "0x2808000000000000", r + "/rivals.velf", r + "/eboot.bin"], "crear eboot.bin")
    corre([G("vita-mksfoex"), "-s", "APP_VER=01.01", "-s", "TITLE_ID=RIVRUN001", "-d", "ATTRIBUTE2=12", "Rivals (traducido)", r + "/param.sfo"], "crear param.sfo")
    L = r + "/livearea"; imagenes(d, L); A = []
    for n, s in (("icon0.png", ""), ("pic0.png", ""), ("bg.png", "livearea/contents/"), ("startup.png", "livearea/contents/"), ("template.xml", "livearea/contents/")): A += ["-a", f"{L}/{n}=sce_sys/{s}{n}"]
    for f in sorted(glob.glob(f"{REPO}/tools/vita_run/fuentes/*.ttf")):
        b = os.path.basename(f)[:-4]; A += ["-a", f"tools/vita_run/fuentes/{b}.ttf=fuentes/{b}.ttf", "-a", f"tools/vita_run/fuentes/{b} - OFL.txt=fuentes/{b}-OFL.txt"]
    os.makedirs(OUT, exist_ok=True)
    corre([G("vita-pack-vpk"), "-s", r + "/param.sfo", "-b", r + "/eboot.bin", *A, OUT + "/rivals_run.vpk"], "crear el VPK")
    di(f"  {OUT}/rivals_run.vpk ({os.path.getsize(OUT + '/rivals_run.vpk') >> 20} MB)")


# 6. datos ------------------------------------------------------------------------------------------------------------
LEEME = """RIVALS OF AETHER EN PS VITA - TU COPIA PERSONAL

Sale de tu copia de Steam y lleva codigo y archivos del juego: NO la compartas.

INSTALAR
1. En la Vita: HENkaku/Enso, VitaShell, los plugins DMR y CapUnlocker, y ur0:data/libshacccg.suprx
   (se extrae en la propia consola con ShaRKBR33D). Unos 600 MB libres en ux0:.
2. Copia la carpeta  data  de aqui dentro de ux0: (queda ux0:data/rivals).
3. Copia rivals_run.vpk a la Vita e instalalo con VitaShell.
4. El primer arranque tarda unos 2 minutos. L + R + SELECT abre el menu MODS.

Si actualizas, tus partidas (ux0:data/rivals/home) no se tocan: no borres esa carpeta.
Para jugar en red, todas las consolas necesitan un VPK hecho con la misma version del conversor.

---

YOUR PERSONAL COPY - made from your Steam copy, contains game code and files: DO NOT share it.
1. On the Vita: HENkaku/Enso, VitaShell, the DMR and CapUnlocker plugins, and ur0:data/libshacccg.suprx (ShaRKBR33D). About 600 MB free on ux0:.
2. Copy the  data  folder into ux0: (it becomes ux0:data/rivals).
3. Copy rivals_run.vpk to the Vita and install it with VitaShell.
4. The first start takes about 2 minutes. L + R + SELECT opens the MODS menu.
Your saves are in ux0:data/rivals/home: do not delete that folder when updating.
"""


def datos(d, np):
    D = f"{OUT}/data/rivals"; t = f"{W}/datos"; vr = "vita_run/"
    T = [f"{REPO}/tools/{x}" for x in ("sndpack.py", vr + "shdrconv.py", vr + "texconv.py", vr + "texpack.py", vr + "datacut.py", vr + "vitabot.py")]
    s = Sello("datos", huella(*SHA.values(), *T, *sorted(glob.glob(d + "/LOC_*.txt"))), t + "/sonido.pak", t + "/paginas.rvz", t + "/cut/data.win", t + "/shdr")
    if s.vale(): di("  Ya estaban convertidos.")
    else:
        di("  Convirtiendo texturas, sonidos y textos..."); os.makedirs(t, exist_ok=True); w = d + "/data.win"

        def tex(): py(vr + "texconv.py", w, t + "/tex", que="convertir las texturas"); py(vr + "texpack.py", t + "/tex", t + "/paginas.rvz", que="juntar las texturas")
        def cut(): py(vr + "datacut.py", w, t + "/cut", que="recortar data.win"); py(vr + "vitabot.py", d, t + "/cut", que="poner los botones de la Vita")
        J = [tex, cut, lambda: py("sndpack.py", d, t + "/sonido.pak", que="convertir los sonidos"), lambda: py(vr + "shdrconv.py", w, t + "/shdr", que="sacar los shaders")]
        with ThreadPoolExecutor(min(np, 4)) as ex: [f.result() for f in [ex.submit(j) for j in J]]
        s.pon()
    di("  Juntando los archivos para la Vita..."); C = {}
    for f in os.listdir(d):
        if os.path.isfile(f"{d}/{f}") and f != "data.win" and not f.lower().endswith((".exp", ".lib", ".bat")): C[f] = f"{d}/{f}"
    for f in os.listdir(t + "/cut"): C[("tex/" if f == "paginas.bin" else "") + f] = f"{t}/cut/{f}"
    for f in os.listdir(t + "/shdr"): C["shdr/" + f] = f"{t}/shdr/{f}"
    C["tex/paginas.rvz"] = t + "/paginas.rvz"; C["sonido.pak"] = t + "/sonido.pak"
    for f, o in C.items():
        p = f"{D}/{f}"; os.makedirs(os.path.dirname(p), exist_ok=True)
        if not (os.path.exists(p) and os.path.getsize(p) == os.path.getsize(o) and os.path.getmtime(p) == os.path.getmtime(o)): shutil.copy2(o, p)
    open(OUT + "/LEEME.txt", "w", encoding="utf-8-sig", newline="\r\n").write(LEEME)
    di(f"  {len(C)} archivos, {sum(os.path.getsize(o) for o in C.values()) >> 20} MB")


def main():
    global W, OUT, LOG
    a = argparse.ArgumentParser(); a.add_argument("--juego"); a.add_argument("--procesos", type=int, default=0); a.add_argument("--trabajo", default="work/conv")
    a.add_argument("--salida", default="work/para_la_vita"); a.add_argument("--hasta", default="datos", choices=["juego", "traducir", "compilar", "vpk", "datos"])
    a.add_argument("--comprobar", action="store_true", help="solo mira herramientas y copia del juego"); x = a.parse_args(); os.chdir(REPO)
    W, OUT = x.trabajo.replace("\\", "/"), x.salida.replace("\\", "/"); os.makedirs(W, exist_ok=True); LOG = open(W + "/convertir.log", "a", encoding="utf-8")
    log("=" * 20 + " " + time.strftime("%F")); t = time.time(); hasta = "juego" if x.comprobar else x.hasta
    di("Rivals of Aether para PS Vita - conversor. Usa tu copia de Steam; el resultado es solo para ti.")
    paso(1, "Herramientas"); od, v = herramientas(); r = ram_libre()
    np = x.procesos or max(1, min((os.cpu_count() or 2) - 1, (r - 1500) // 450)); di(f"  {np} tareas a la vez ({r} MB de memoria libre)")
    g = shutil.disk_usage(W).free >> 30
    if g < 6: raise Error(f"Hacen falta 6 GB libres en el disco y hay {g}.")
    paso(2, "Tu copia del juego"); d = juego(x.juego).replace("\\", "/")
    if hasta == "juego": return
    paso(3, "Traducir el juego"); traducir(d, od, np)
    if hasta == "traducir": return
    paso(4, "Compilar para la Vita (es lo mas largo: de una a varias horas; se puede cerrar y seguir luego)"); objs, base = compilar(v, np)
    if hasta == "compilar": return
    paso(5, "Crear el VPK"); vpk(d, v, objs, base, np)
    if hasta == "vpk": return
    paso(6, "Datos del juego"); datos(d, np)
    di(); di(f"TERMINADO en {tiempo(time.time() - t)}. Todo esta en:\n  {os.path.abspath(OUT)}\nAbre LEEME.txt para copiarlo a la consola.")


if __name__ == "__main__":
    try: main()
    except Error as e: di(); di("ERROR: " + str(e)); di(f"Registro completo: {os.path.abspath(W)}/convertir.log"); sys.exit(1)
    except KeyboardInterrupt: print("\nCortado. Al volver a abrirlo sigue por donde iba."); sys.exit(1)
