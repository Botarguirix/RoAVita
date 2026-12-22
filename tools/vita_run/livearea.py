"""Prepara el icono y la LiveArea de la VPK privada a partir de las imagenes del usuario.
Entrada (work/livearea/orig): icono.png, carga.png (al abrir el juego), fondo.png (pagina) y logo.png sobre negro o logo.webp sobre blanco (boton de inicio).
Salida (work/livearea): icon0 128x128, pic0 960x544, bg 840x500, startup 280x158, template.xml.
La Vita solo acepta PNG de 8 bits con paleta de 256 colores y sin transparencia (si no, error 0x8010113D).
Las imagenes llevan arte del juego: no van al repositorio.   Uso: python tools/vita_run/livearea.py"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

D = "work/livearea"
NAVY = (13, 14, 34)


def fit(im, w, h, cx=0.5):
    s = max(w / im.width, h / im.height); im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    x = round((im.width - w) * cx); y = (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))


def save(im, name):
    q = im.convert("RGB").quantize(256, Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
    p = q.getpalette(); q.putpalette((p + [0] * 768)[:768]); q.info.clear(); q.save(os.path.join(D, name), bits=8)


def logo():
    """Boton de inicio: logo.png (sobre negro) o logo.webp (sobre blanco, se quita el blanco que toca el borde), centrado en 280x158."""
    if os.path.exists(f"{D}/orig/logo.png"):
        im = Image.open(f"{D}/orig/logo.png").convert("RGB")
        box = im.point(lambda v: 255 if v > 24 else 0).convert("L").getbbox(); im = im.crop(box)
        s = min(268 / im.width, 148 / im.height); z = (round(im.width * s), round(im.height * s))
        bg = Image.new("RGB", (280, 158), (0, 0, 0)); bg.paste(im.resize(z, Image.LANCZOS), ((280 - z[0]) // 2, (158 - z[1]) // 2))
        return bg
    im = Image.open(f"{D}/orig/logo.webp").convert("RGB"); w, h = im.size
    big = Image.new("RGB", (w + 40, h + 40), (255, 255, 255)); big.paste(im, (20, 20))
    m = big.copy(); ImageDraw.floodfill(m, (0, 0), (255, 0, 255), thresh=40)
    a = np.array(m); out = (a[..., 0] == 255) & (a[..., 1] == 0) & (a[..., 2] == 255)
    mask = Image.fromarray(np.where(out, 0, 255).astype(np.uint8)).filter(ImageFilter.MinFilter(5)).filter(ImageFilter.GaussianBlur(1.5))
    box = mask.point(lambda v: 255 if v > 128 else 0).getbbox(); big, mask = big.crop(box), mask.crop(box)
    s = min(268 / big.width, 148 / big.height); z = (round(big.width * s), round(big.height * s))
    bg = Image.new("RGB", (280, 158), NAVY)
    lay = Image.new("RGB", big.size, NAVY); lay.paste(big, (0, 0), mask); lay = lay.resize(z, Image.LANCZOS)
    bg.paste(lay, ((280 - z[0]) // 2, (158 - z[1]) // 2))
    return bg


save(Image.open(f"{D}/orig/icono.png").convert("RGB").resize((128, 128), Image.LANCZOS), "icon0.png")
save(fit(Image.open(f"{D}/orig/carga.png").convert("RGB"), 960, 544), "pic0.png")
save(fit(Image.open(f"{D}/orig/fondo.png").convert("RGB"), 840, 500, 0.3), "bg.png")
save(logo(), "startup.png")
open(f"{D}/template.xml", "w", newline="\n").write("""<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="2">
  <livearea-background><image>bg.png</image></livearea-background>
  <gate><startup-image>startup.png</startup-image></gate>
</livearea>
""")
for n in ("icon0", "pic0", "bg", "startup"):
    i = Image.open(f"{D}/{n}.png"); print(n, i.mode, i.size, len(i.getpalette()), "tRNS" if "transparency" in i.info else "", os.path.getsize(f"{D}/{n}.png"))
