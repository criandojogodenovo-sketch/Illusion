#!/usr/bin/env python3
"""ils_triangle_icon_gen.py — O ÍCONE LAUNCHER TRIANGULAR ILLUSION 2.0
(REDESIGN UX/UI · FASE 2.1 do briefing: «preservar o conceito triangular;
NÃO utilizar um olho»).

Substitui o monograma «ILS» da 1.2.0 (o scripts/ils_icon_gen.py, que
fica no histórico do repo) pela MARCA TRIANGULAR — a MESMA geometria do
TriangleBackground.kt / illusion_triangle_gen.py:

  · o FOREGROUND do adaptativo: a marca erecta com o preenchimento em
    GRADIENTE vertical azul principal→azul secundário (a luz vem de
    cima), a aresta GROSSA no azul principal e o núcleo invertido claro
    — a SILHUETA lê-se a 48dp (nada de texto pequeno);
  · o MONOCROMÁTICO (themed icons Android 13+): a MESMA geometria em
    branco puro (o sistema pinta por cima — a geometria é a que
    importa);
  · o LEGACY composto (ic_launcher.png/_round.png): o fundo #0B101C da
    família do fundo escuro #1A1F2E + o halo subtil + a marca centrada.

O canvas é o adaptativo de 108dp com a zona segura de 66dp: a marca
ocupa ~58% do canvas (as margens ficam para o recorte redondo do
sistema).

Saídas (as 5 densidades — os MESMOS nomes de sempre):
  mipmap-*/ic_launcher_foreground.png  (108dp de canvas)
  mipmap-*/ic_launcher_monochrome.png  (o themed)
  mipmap-*/ic_launcher.png / _round.png (o LEGACY composto)

O fundo do adaptativo é o COLOR (values/ic_launcher_background.xml —
atualizado à família #1A1F2E à mão no mesmo commit).
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "app/src/main/res")

MAIN = (0, 168, 255)        # #00A8FF — o azul principal
DEEP = (0, 102, 255)        # #0066FF — o azul secundário
SOFT = (143, 213, 255)      # #8FD5FF — o claro
LEGACY_BG = (26, 31, 46)    # #1A1F2E — o fundo escuro da referência
SS = 4  # a superamostragem (as arestas limpas)

# as densidades (canvas dp→px; o foreground/monochrome em 108dp)
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}


def tri_vertices(cx, cy, r, rot_deg=0.0):
    """os três vértices do equilátero ERECTO (a matemática da casa)."""
    pts = []
    for base in (-90.0, 30.0, 150.0):
        t = math.radians(base) + math.radians(rot_deg)
        pts.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return pts


def mark_image(canvas, mark_frac, mono=False):
    """a marca no canvas EXACTO dado (sem redimensionar — o chamador
    decide a superamostragem e o downsample): gradiente vertical no
    preenchimento + aresta grossa + o núcleo invertido claro."""
    img = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    cx = cy = canvas / 2.0
    r = (canvas * mark_frac) / 2.0
    main = tri_vertices(cx, cy, r)

    if mono:
        d = ImageDraw.Draw(img)
        d.polygon(main, fill=(255, 255, 255, 255))
        d.line(
            main + [main[0]], fill=(255, 255, 255, 255),
            width=max(2, canvas // 120), joint="curve",
        )
        inner = tri_vertices(cx, cy, r * 0.52, 180.0)
        d.line(
            inner + [inner[0]], fill=(255, 255, 255, 255),
            width=max(1, canvas // 200), joint="curve",
        )
        return img

    # o preenchimento com o GRADIENTE vertical main→deep (por linha)
    top = np.array(MAIN, dtype=np.float64)
    bot = np.array(DEEP, dtype=np.float64)
    grad = np.zeros((canvas, canvas, 4), dtype=np.uint8)
    for y in range(canvas):
        t = y / max(1, canvas - 1)
        c = (top * (1 - t) + bot * t).astype(np.uint8)
        grad[y, :, 0], grad[y, :, 1], grad[y, :, 2] = c
    grad[..., 3] = 255
    grad_img = Image.fromarray(grad, "RGBA")

    mask = Image.new("L", (canvas, canvas), 0)
    ImageDraw.Draw(mask).polygon(main, fill=255)
    fill = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0))
    fill.paste(grad_img, (0, 0), mask)
    img = Image.alpha_composite(img, fill)

    d = ImageDraw.Draw(img)
    # a aresta grossa (a silhueta que lê a 48dp)
    d.line(
        main + [main[0]], fill=MAIN + (255,),
        width=max(4, canvas // 80), joint="curve",
    )
    # o CONTRA-GIRO: o núcleo invertido CLARO
    inner = tri_vertices(cx, cy, r * 0.52, 180.0)
    d.polygon(inner, fill=SOFT + (235,))
    return img


def foreground(fg_size):
    """o foreground do adaptativo (108dp): a marca a 60.5% do canvas — a
    LEI do pin y0_escala ([51..55]% de conteúdo sólido) fica INTACTA: a
    arte entra na JANELA (o triângulo a ~52% de largura máxima)."""
    big = fg_size * SS
    img = mark_image(big, 0.605, mono=False)
    return img.resize((fg_size, fg_size), Image.LANCZOS)


def monochrome(fg_size):
    """o themed icon: a MESMA geometria em branco."""
    big = fg_size * SS
    img = mark_image(big, 0.605, mono=True)
    return img.resize((fg_size, fg_size), Image.LANCZOS)


def legacy_icon(size):
    """o LEGACY composto: o fundo #0B101C + o halo subtil + a marca."""
    big = size * SS
    base = Image.new("RGBA", (big, big), LEGACY_BG + (255,))

    # o halo radial subtil (numpy por pixel — a luz a 18%)
    yy, xx = np.mgrid[0:big, 0:big]
    cx = cy = big / 2.0
    dist = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / (big * 0.55)
    halo = np.clip(1 - dist, 0, 1) ** 2.2 * 0.18
    harr = np.zeros((big, big, 4), dtype=np.uint8)
    harr[..., 0], harr[..., 1], harr[..., 2] = 54, 198, 255
    harr[..., 3] = (halo * 255).astype(np.uint8)
    base = Image.alpha_composite(base, Image.fromarray(harr, "RGBA"))

    # a marca (46% do canvas — a LEI do pin y0_escala: o conteúdo claro
    # LEGACY fica em [36..41]% do lado; o triângulo a 44% do canvas mede
    # ~40% de largura — a LEI fica INTACTA, a arte entra na janela)
    mark = mark_image(big, 0.44, mono=False)
    out = Image.alpha_composite(base, mark)
    return out.resize((size, size), Image.LANCZOS)


def main():
    for dpi, mult in DENSITIES.items():
        folder = os.path.join(RES, f"mipmap-{dpi}")
        fg_size = int(108 * mult)
        foreground(fg_size).save(
            os.path.join(folder, "ic_launcher_foreground.png"))
        monochrome(fg_size).save(
            os.path.join(folder, "ic_launcher_monochrome.png"))
        leg = legacy_icon(int(48 * mult))
        leg.save(os.path.join(folder, "ic_launcher.png"))
        leg.save(os.path.join(folder, "ic_launcher_round.png"))
        print(f"OK mipmap-{dpi} (fg {fg_size}px, legacy {int(48 * mult)}px)")


if __name__ == "__main__":
    main()
