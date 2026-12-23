"""Pone en work/herramientas lo que le falte al PC para convertir (nada se instala en Windows: borrar esa carpeta lo quita todo).
Lo llama CONVERTIR.bat. Primero mira lo que ya hay; de lo que falta dice que es, de donde sale y cuanto ocupa, y pregunta.
Son versiones fijas, comprobadas con su SHA-256, de los sitios oficiales de cada proyecto. Lo ya bajado se guarda en
work/herramientas/bajadas (o --cache CARPETA) y no se baja otra vez.
Uso: python tools/convertidor/preparar.py [--si] [--todo] [--destino work/herramientas] [--cache CARPETA]..."""
import argparse, hashlib, io, os, shutil, subprocess, sys, tarfile, urllib.request, zipfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SDK = "https://github.com/vitasdk/autobuilds/releases/download/sdk-snapshot-20260825.611.1/"
PKG = "https://github.com/vitasdk/vitasdk-autobuild/releases/download/packages-2026.08-snapshot-20261118.73.1/"
MSY = "https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-"
PYP = "https://files.pythonhosted.org/packages/"
# grupo: [(direccion, bytes, SHA-256)]
COSAS = {
 "python": ("Paquetes de Python: NumPy, Pillow, lz4, zstandard (pypi.org)", [
  (PYP + "d1/71/b1ce51834c21020d189332979d38ba7350eb6cd7ca8c8ec424a663b0ca6f/numpy-2.5.5-cp312-cp312-win_amd64.whl", 12580189, "919eb420662b0b4ba34889df503f3d5329775b0c1d5f7e5f5af4fba8315b1e30"),
  (PYP + "ff/cd/73a79ecdc822076002eb24b5e1e4a530b0bb5310fcb6d239abbec877110b/pillow-13.0.0-cp312-cp312-win_amd64.whl", 7272166, "ff3fe9eb621fbb9db4c4be33ab946f6bac5f98ab50ca8d3260503653656c961b"),
  (PYP + "a5/0b/a54cd7406995ab097fceb907c7eb13a6ddd49e0b231e448f1a81a50af65c/lz4-4.4.5-cp312-cp312-win_amd64.whl", 99497, "713a777de88a73425cf08eb11f742cd2c98628e79a8673d6a52e3c5f0c116f33"),
  (PYP + "64/ad/2984cd6fcb24fedfe84e6180c775b4021d4dc3fec2b046aeb648211ee09d/zstandard-0.26.0-cp312-cp312-win_amd64.whl", 541778, "9e8bab3f46895deceff6f1476d06023c691ba4915d3b40f593a93af30621212a")]),
 "vitasdk": ("VitaSDK, el compilador de la Vita, y sus librerias (github.com/vitasdk)", [
  (SDK + "vitasdk-core-2026.08.1-1-x86_64-w64-mingw32.pkg.tar.xz", 61044044, "1a4104b22addff410db254c88e71a2fec6957498398b0c71f5d6fc8e5618d393"),
  (PKG + "libmathneon-0.0.0.r11.g0faab81-1-vita.pkg.tar.xz", 12360, "a95d46d74f6e7acab5986592aec2432f8395af0975551d29dfe9a04421e25184"),
  (PKG + "libogg-1.3.6-2-vita.pkg.tar.xz", 23496, "23541837874e80e5a5ef2881a37496e179c0fe7f006dc52b478fa889f5130d72"),
  (PKG + "libvorbis-1.3.7-3-vita.pkg.tar.xz", 189436, "5b9884a50f505dbcfc1d10f18a85ef8c76ccd7b7ab4d2e88f0ae6f16ba1998be"),
  (PKG + "SceShaccCgExt-1.0.1-2-vita.pkg.tar.xz", 17276, "535bd8d6845d2ec6e9924efba98c1b8cb7432fffdc84ce07dc164442d5cdd148"),
  (PKG + "taihen-0.11-1-vita.pkg.tar.xz", 7484, "93d2075b6b61a164224a2aad651d3d6787f31f3a19c3e2bada7c99844f9fae90"),
  (PKG + "vitaShaRK-1.7-1-vita.pkg.tar.xz", 20496, "d41879db12c8e1434dc41d9936b14701a9d064b24b8b1c56a74680099db632a9")]),
 "binutils": ("objdump, para leer el .exe (msys2.org)", [
  (MSY + "binutils-2.47-5-any.pkg.tar.zst", 6625711, "5a7d1127df76c2a06e37659cee57b18a3e4a59b2714e71469aa90049831a667d"),
  (MSY + "zstd-1.5.7-2-any.pkg.tar.zst", 668277, "dbdb8427280046a2b41697780aa4c52983b708082b0da4755951dc3bea96ca89"),
  (MSY + "zlib-1.4-2-any.pkg.tar.zst", 889083, "172541cf5e2391a402f092104988699b0163129d22be1d6b4b201bfb84af6fcf"),
  (MSY + "gettext-runtime-1.0-1-any.pkg.tar.zst", 417977, "ba693dda4ac375af76ce481ff3a6e7481286546cc7dc6d56c7021dae34084157"),
  (MSY + "libiconv-1.19.1-1-any.pkg.tar.zst", 742799, "8a45dc317a285a036bddd79e01505d67b79e44ff49fc3f6e7177a5ea98d098cf")]),
}


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        while b := f.read(1 << 20): h.update(b)
    return h.hexdigest()


def baja(u, n, h, caches, dest):
    f = u.rsplit("/", 1)[1]
    for c in caches:
        p = os.path.join(c, f)
        if os.path.exists(p) and sha(p) == h: return p
    p = os.path.join(dest, f); print(f"  Bajando {f} ({n / 2**20:.1f} MB)...", flush=True)
    r = urllib.request.Request(u, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(r, timeout=60) as s, open(p + ".t", "wb") as o: shutil.copyfileobj(s, o, 1 << 20)
    if sha(p + ".t") != h: os.remove(p + ".t"); sys.exit(f"ERROR: {f} no es el archivo esperado (su SHA-256 no coincide). No se ha usado.")
    os.replace(p + ".t", p); return p


def abre(p, dest):
    if p.endswith(".whl"): zipfile.ZipFile(p).extractall(dest); return
    if p.endswith(".zst"):
        import zstandard
        with open(p, "rb") as f: b = io.BytesIO(zstandard.ZstdDecompressor().stream_reader(f).read())
        t = tarfile.open(fileobj=b)
    else: t = tarfile.open(p)
    with t: t.extractall(dest, members=[m for m in t if not m.name.startswith(".")], filter="data")


def falta(dest):
    """lo que convertir.py no encuentra en este PC"""
    F = []
    try: import numpy, PIL, audioop, lz4.block  # noqa: E401,F401
    except ImportError: F.append("python")
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import convertir as c
    if not c.busca_sdk(): F.append("vitasdk")
    if not c.busca_objdump(): F.append("binutils")
    return F


def main():
    a = argparse.ArgumentParser(); a.add_argument("--si", action="store_true"); a.add_argument("--todo", action="store_true")
    a.add_argument("--destino", default=os.path.join(REPO, "work", "herramientas")); a.add_argument("--cache", action="append", default=[]); x = a.parse_args()
    import warnings; warnings.simplefilter("ignore")
    F = list(COSAS) if x.todo else falta(x.destino)
    if not F: return
    if "binutils" in F and "python" not in F:
        try: import zstandard  # noqa: F401
        except ImportError: F.insert(0, "python")
    if "python" in F and (sys.version_info[:2] != (3, 12) or os.name != "nt"):
        sys.exit("ERROR: faltan paquetes de Python. Instalalos con: python -m pip install numpy Pillow lz4 zstandard audioop-lts")
    b = os.path.join(x.destino, "bajadas"); os.makedirs(b, exist_ok=True)
    print("\nPara convertir hacen falta estas herramientas (gratuitas). Se guardan en work\\herramientas; no se instala nada en Windows:")
    for g in F: print(f"  - {COSAS[g][0]}: {sum(n for _, n, _ in COSAS[g][1]) / 2**20:.0f} MB")
    if not x.si and input("Descargarlas? / Download them? [S/N] ").strip().lower()[:1] not in ("s", "y"): sys.exit("No se ha descargado nada.")
    for g in F:
        d = {"python": os.path.join(sys.prefix, "Lib", "site-packages"), "vitasdk": os.path.join(x.destino, "vitasdk"), "binutils": os.path.join(x.destino, "binutils")}[g]
        os.makedirs(d, exist_ok=True); ps = [baja(u, n, h, [b, *x.cache], b) for u, n, h in COSAS[g][1]]
        print(f"  Preparando {g}...", flush=True)
        for p in ps: abre(p, d)
        import importlib; importlib.invalidate_caches()
    print("  Herramientas listas.")


if __name__ == "__main__": main()
