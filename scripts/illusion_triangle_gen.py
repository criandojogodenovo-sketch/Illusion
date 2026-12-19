#!/usr/bin/env python3
"""illusion_triangle_gen.py — A IDENTIDADE TRIANGULAR ILLUSION 2.0
(REDESIGN UX/UI · FASE 2.1 do briefing).

O briefing da identidade é EXPLÍCITO: «preservar o conceito triangular;
não utilizar um olho como símbolo; não substituir o triângulo por outro
conceito». Este gerador substitui o conteúdo dos assets de identidade
(que eram o olho da 1.1.0, gerado pelo illusion_identity_gen.py — que
fica no histórico do repo como referência) pelo MARCO TRIANGULAR:
o MESMO composto do TriangleBackground.kt (o fundo animado do hub),
congelado em PNG:

  · o HALO radial subtil (a luz, 10% — nunca blur decorativo);
  · o ANEL ORBITAL (o contorno triangular externo, azul secundário,
    ligeiramente rodado — a órbita);
  · a MARCA erecta (o triângulo cheio de arestas grossas em azul
    principal — a silhueta);
  · o CONTRA-GIRO (o triângulo interno INVERTIDO, azul claro fino —
    a geometria impossível);
  · o NÚCLEO cheio (azul secundário);
  · os TRÊS pontos de luz nos vértices.

A paleta é a da referência da missão: azul principal #00A8FF · azul
secundário #0066FF · o claro derivado #8FD5FF · o elétrico #36C6FF (o
halo). Fundo TRANSPARENTE (o asset vive sobre o vidro do hub).

Saída (o MESMO contrato de ficheiros do olho — os nomes ficam, o
CONTEÚDO muda): drawable-nodpi/illusion_identity.png (1024² RGBA) +
illusion_identity_512.png + illusion_identity_256.png. Render em
SUPERAMOSTRAGEM 4× (as arestas ficam limpas a 256px).

O asset é ESTÁTICO (o contrato de performance de sempre: zero trabalho
GPU em runtime — carregado assíncrono, sem animação contínua; o fundo
ANIMADO é o TriangleBackground.kt vectorial).
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "app/src/main/res/drawable-nodpi")

# a paleta da missão (a família do IllusionTheme.kt 2.0)
MAIN = (0, 168, 255)        # #00A8FF — o azul principal
DEEP = (0, 102, 255)        # #0066FF — o azul secundário
SOFT = (143, 213, 255)      # #8FD5FF — o claro
ELECTRIC = (54, 198, 255)   # #36C6FF — o halo

SS = 4  # a superamostragem (as arestas anti-aliased)


def tri_vertices(cx, cy, r, rot_deg=0.0):
    """os três vértices do equilátero ERECTO (ponta para CIMA) de
    semi-altura r — a MESMA matemática do TriangleBackground.kt."""
    import math
    a = math.radians(rot_deg)
    pts = []
    for base in (-90.0, 30.0, 150.0):
        t = math.radians(base) + a
        pts.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return pts


def halo(cx, cy, radius, color, peak_alpha, size):
    """o halo radial subtil (numpy por pixel — a luz a 10%)."""
    yy, xx = np.mgrid[0:size, 0:size]
    d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / max(radius, 1.0)
    fall = np.clip(1.0 - d, 0.0, 1.0) ** 2.2
    layer = np.zeros((size, size, 4), dtype=np.float64)
    layer[..., 0] = color[0] / 255.0
    layer[..., 1] = color[1] / 255.0
    layer[..., 2] = color[2] / 255.0
    layer[..., 3] = fall * peak_alpha
    return layer


def draw_triangle_mark(size):
    """o composto estático da marca em RGBA float [0..1] (size×size)."""
    out = np.zeros((size, size, 4), dtype=np.float64)
    cx = cy = size / 2.0
    # o quadrado da marca (o MESMO 1.8× da tela menor em 360dp → a marca
    # a ~46% do quadrado): o r final calibrado para a marca respirar
    mark_r = size * 0.40

    # 1. o HALO (a luz subtil por trás)
    out = np.clip(out + halo(cx, cy, size * 0.52, ELECTRIC, 0.16, size), 0, 1)

    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    def stroke_tri(pts, color, width, alpha=255):
        c = color + (alpha,)
        pts2 = pts + [pts[0]]
        d.line(pts2, fill=c, width=width, joint="curve")
        # as juntas redondas dos vértices
        for p in pts:
            d.ellipse(
                [p[0] - width / 2, p[1] - width / 2,
                 p[0] + width / 2, p[1] + width / 2],
                fill=c,
            )

    # 2. o ANEL ORBITAL (rodado 15° — a órbita parada num instante)
    stroke_tri(tri_vertices(cx, cy, mark_r * 1.22, 15.0), DEEP, max(2, size // 256), 140)
    # 3. a MARCA erecta (as arestas grossas)
    main = tri_vertices(cx, cy, mark_r)
    stroke_tri(main, MAIN, max(10, size // 100), 255)
    # 4. o CONTRA-GIRO (o interno INVERTIDO — 180°)
    stroke_tri(tri_vertices(cx, cy, mark_r * 0.62, 180.0), SOFT, max(3, size // 340), 115)
    # 5. o NÚCLEO cheio (o triângulo pequeno central — NÃO a marca toda)
    d.polygon(tri_vertices(cx, cy, mark_r * 0.34), fill=DEEP + (217,))

    pil = np.asarray(img, dtype=np.float64) / 255.0
    # a marca por CIMA do halo (o alfa compõe: a geometria é opaca)
    out = np.clip(out * (1 - pil[..., 3:4]) + pil, 0, 1)
    return out


def render(size_out):
    big = size_out * SS
    arr = draw_triangle_mark(big)
    img = Image.fromarray((arr * 255).round().astype(np.uint8), "RGBA")
    img = img.resize((size_out, size_out), Image.LANCZOS)
    return img


def main():
    for name, sz in (
        ("illusion_identity.png", 1024),
        ("illusion_identity_512.png", 512),
        ("illusion_identity_256.png", 256),
    ):
        render(sz).save(os.path.join(OUT, name))
        print(f"OK {name} ({sz}×{sz})")


if __name__ == "__main__":
    main()
