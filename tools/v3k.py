"""Manejar el juego dentro de Vita3K sin tocar el resto del escritorio (Windows, solo ctypes + Pillow).
Las teclas se mandan a la ventana del juego con PostMessage (no hace falta que este delante) y las capturas
salen de esa ventana con PrintWindow.
Uso:
  python tools/v3k.py arranca [carpeta de Vita3K]        restaura <carpeta>/estado_base y lanza RIVRUN001 (por defecto E:\\Vita3k-rivals)
  python tools/v3k.py captura salida.png
  python tools/v3k.py teclas boton[:ms][:espera] ...      cross, circle, square, triangle, start, select, l, r, up, down, left, right
                                                          (unidos con +); tras cada una, captura si V3K_CAPTURAS=<prefijo>
  python tools/v3k.py instala archivo.vpk
  python tools/v3k.py cierra
Variables: V3K=2 usa la segunda copia; V3K_RED="wifi 2 27991 127.0.0.1:27992" arranca en una partida en red (red_vita.c).
"foto" (P) hace la captura propia de Vita3K, en <Vita3K>/.../screenshots: sirve aunque Windows no pinte la ventana (pantalla apagada).
Teclas: las del config.yml de Vita3K por defecto (Enter, Shift derecho, X, C, Z, V, Q, E, flechas)."""
import ctypes
import os
import subprocess
import sys
import time
from ctypes import wintypes

u32, g32 = ctypes.windll.user32, ctypes.windll.gdi32
u32.FindWindowW.restype = wintypes.HWND
TITLE = ("Rivals (traducido)", "Rivals of Aether")  # el VPK del conversor de PC y el que se convierte solo
N = os.environ.get("V3K", "")  # V3K=2: la segunda copia (E:\\Vita3k-rivals2), con su estado, para probar partidas en red
PID = os.path.join(os.environ.get("TEMP", "."), "v3k_rivals%s.pid" % N)  # solo se cierra el Vita3K que se lanzo aqui (otros proyectos usan el suyo)
WM_KEYDOWN, WM_KEYUP = 0x100, 0x101
# boton: (codigo virtual, codigo de exploracion, extendida)
KEYS = {"start": (0x0D, 0x1C, 0), "select": (0x10, 0x36, 0), "cross": (0x58, 0x2D, 0), "circle": (0x43, 0x2E, 0),
        "square": (0x5A, 0x2C, 0), "triangle": (0x56, 0x2F, 0), "l": (0x51, 0x10, 0), "r": (0x45, 0x12, 0),
        "foto": (0x50, 0x19, 0), "up": (0x26, 0x48, 1), "down": (0x28, 0x50, 1), "left": (0x25, 0x4B, 1), "right": (0x27, 0x4D, 1)}


def window():
    found = []
    try: mine = int(open(PID).read())
    except (OSError, ValueError): return None
    cb = ctypes.WINFUNCTYPE(ctypes.c_bool, wintypes.HWND, wintypes.LPARAM)

    def each(h, _):
        n = u32.GetWindowTextLengthW(h)
        if n:
            b = ctypes.create_unicode_buffer(n + 1); u32.GetWindowTextW(h, b, n + 1)
            q = wintypes.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(q))
            if q.value == mine and b.value.startswith(TITLE) and u32.IsWindowVisible(h): found.append(h)
        return True
    u32.EnumWindows(cb(each), 0)
    return found[0] if found else None


def lparam(scan, ext, up):
    return 1 | scan << 16 | ext << 24 | (0xC0000000 if up else 0)


def press(h, names, ms):
    ks = [KEYS[n] for n in names.split("+")]
    for vk, sc, ex in ks: u32.PostMessageW(h, WM_KEYDOWN, vk, lparam(sc, ex, 0))
    time.sleep(ms / 1000)
    for vk, sc, ex in reversed(ks): u32.PostMessageW(h, WM_KEYUP, vk, lparam(sc, ex, 1))


def capture(h, out):
    from PIL import Image
    import time
    for _ in range(20):  # ventana minimizada o cambiando de tamano: area 0x0; se espera un poco
        r = wintypes.RECT(); u32.GetClientRect(h, ctypes.byref(r)); w, hh = r.right, r.bottom
        if w > 0 and hh > 0: break
        if u32.IsIconic(h): u32.ShowWindow(h, 4)  # SW_SHOWNOACTIVATE
        time.sleep(0.25)
    else:
        print("captura omitida: ventana sin area (%s)" % out); return False
    dc = u32.GetDC(h); mdc = g32.CreateCompatibleDC(dc); bmp = g32.CreateCompatibleBitmap(dc, w, hh); g32.SelectObject(mdc, bmp)
    ok = u32.PrintWindow(h, mdc, 3)  # solo el area de cliente, con lo que pinta la GPU
    class BIH(ctypes.Structure):
        _fields_ = [("biSize", wintypes.DWORD), ("biWidth", ctypes.c_long), ("biHeight", ctypes.c_long), ("biPlanes", wintypes.WORD),
                    ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD), ("biSizeImage", wintypes.DWORD), ("a", ctypes.c_long),
                    ("b", ctypes.c_long), ("c", wintypes.DWORD), ("d", wintypes.DWORD)]
    bi = BIH(ctypes.sizeof(BIH), w, -hh, 1, 32, 0, 0, 0, 0, 0, 0); buf = ctypes.create_string_buffer(w * hh * 4)
    g32.GetDIBits(mdc, bmp, 0, hh, buf, ctypes.byref(bi), 0)
    g32.DeleteObject(bmp); g32.DeleteDC(mdc); u32.ReleaseDC(h, dc)
    Image.frombuffer("RGBA", (w, hh), buf, "raw", "BGRA", 0, 1).convert("RGB").save(out)
    return ok


def restore(d):
    """Estados separados: cada prueba empieza desde <Vita3K>/estado_base (partidas y opciones tomadas de la consola); lo que
    dejo la prueba anterior en home/, options.ini, mods.ini... se borra. Sin estado_base no se toca nada."""
    import shutil
    base, dst = os.path.join(d, "estado_base"), os.path.join(d, "fs", "ux0", "data", "rivals")
    if not os.path.isdir(base): print("sin estado_base: se arranca con lo que haya"); return
    for n in os.listdir(base):
        t = os.path.join(dst, n)
        if os.path.isdir(t): shutil.rmtree(t)
        (shutil.copytree if os.path.isdir(os.path.join(base, n)) else shutil.copy2)(os.path.join(base, n), t)
    print("estado base restaurado")


def main(a):
    if not a: print(__doc__); return 1
    if a[0] == "arranca":
        d = a[1] if len(a) > 1 else r"E:\Vita3k-rivals" + N
        if not os.environ.get("V3K_SIGUE"): restore(d)  # V3K_SIGUE=1: seguir con lo que dejo la vez anterior (probar que se guarda)
        open(os.path.join(d, "fs", "ux0", "data", "rivals", "run.txt"), "w").close()  # Vita3K no lo vacia al abrirlo
        if os.environ.get("V3K_RED"): open(os.path.join(d, "fs", "ux0", "data", "rivals", "red.txt"), "w").write(os.environ["V3K_RED"] + "\n")
        p = subprocess.Popen([os.path.join(d, "Vita3K.exe"), "-r", "RIVRUN001"], cwd=d, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        open(PID, "w").write(str(p.pid))
        for _ in range(60):
            time.sleep(1)
            if window(): print("ventana lista"); return 0
        print("sin ventana"); return 2
    if a[0] == "instala":
        import zipfile
        with zipfile.ZipFile(a[1]) as z: z.extractall(os.path.join("E:\\Vita3k-rivals" + N, "fs", "ux0", "app", "RIVRUN001"))
        print("instalado en la copia", N or "1"); return 0
    if a[0] == "cierra":
        if os.path.exists(PID): subprocess.run(["taskkill", "/PID", open(PID).read().strip(), "/F"], capture_output=True); os.remove(PID)
        return 0
    h = window()
    if not h: print("no encuentro la ventana del juego"); return 2
    if a[0] == "captura": print("ok" if capture(h, a[1]) else "PrintWindow fallo"); return 0
    if a[0] == "teclas":
        pre = os.environ.get("V3K_CAPTURAS")
        for i, x in enumerate(a[1:], 1):
            b, ms, w = (x.split(":") + ["120", "1"])[:3]
            if b != "-": press(h, b, int(ms))
            time.sleep(float(w))
            if pre: capture(h, f"{pre}_{i}.png")
            print(i, b)
        return 0
    print(__doc__); return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
