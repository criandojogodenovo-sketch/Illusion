#!/usr/bin/env python3
"""ils_icon_gen.py — O ÍCONE LAUNCHER «ILS» DA 1.2.0 (Stage 1.2 §E).

O pedido do dono: substituir o ícone (o «G em chama» da era VV) pelo
MONOGRAMA ILS — letreiro distintivo ou monograma integrado, fundo preto
profundo, detalhes safira/azul-elétrico, uma referência SUBTIL ao
olho/buraco negro se ajudar o reconhecimento, SILHUETA FORTE, LEGÍVEL a
48dp, o adaptativo com foreground + background + o MONOCROMÁTICO
(themed icons Android 13+), e NÃO um texto pequeno sobre uma ilustração
complexa.

O DESENHO (a decisão de direção):
  · O LETREIRO «ILS» em peso PESADO (DejaVu Sans Bold alargado pelo
    stroke + o tracking justo) — a SILHUETA manda: as três letras SÃO o
    ícone, nada mais compete;
  · o gradiente SAFIRA→ELÉTRICO na vertical (a luz vem de cima — a
    mesma lógica do olho: o brilho em cima, o profundo em baixo);
  · o bisel: a aresta de CIMA das letras acesa (o rim-light do
    reflexo da córnea — a assinatura do olho nas próprias letras);
  · A LÂMINA DO HORIZONTE: a barra fina branco-quente→ciano POR BAIXO
    das letras (o disco de acreção visto de lado — a referência ao
    buraco negro, subtil, 6% da altura do ícone);
  · o fundo: preto #05060A com o brilho radial azul MUITO contido e o
    arco diagonal quente quase subliminar (a presença do anel da
    identidade, não um grito);
  · o MONOCROMÁTICO: as letras + a lâmina em BRANCO puro (o themed icon
    do Android 13 pinta por cima — a geometria é a que importa).

Saídas (as 5 densidades + o anydpi-v26):
  mipmap-*/ic_launcher_foreground.png   (108dp de canvas, a zona segura
                                         de 66dp no centro)
  mipmap-*/ic_launcher_monochrome.png   (NOVO — o themed icon)
  drawable-nodpi/ils_background.png     (o fundo com o brilho) — o
                                         adaptativo usa o COLOR sólido
                                         (ic_launcher_background.xml)
                                         e o LEGACY usa este PNG
  mipmap-*/ic_launcher.png / _round.png (o LEGACY composto: quadrado
                                         com cantos + o redondo)
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

try:
    FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    ImageFont.truetype(FONT, 64)  # a prova de que existe
except OSError:
    print("ERRO: DejaVuSans-Bold.ttf indisponível")
    sys.exit(1)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "app/src/main/res")

# a paleta (os tokens da casa: safira #3E7BFA · elétrico #5EA0FF ·
# safira-soft #A9C4FF · deep #1D4ED8 — a MESMA família do IllusionTheme)
SAPPHIRE = np.array([62, 123, 250], dtype=np.float64) / 255.0
ELECTRIC = np.array([94, 160, 255], dtype=np.float64) / 255.0
SOFT = np.array([169, 196, 255], dtype=np.float64) / 255.0
DEEP = np.array([29, 78, 216], dtype=np.float64) / 255.0
WARM = np.array([255, 214, 130], dtype=np.float64) / 255.0
CYAN = np.array([120, 220, 255], dtype=np.float64) / 255.0
BG = np.array([5, 6, 10], dtype=np.float64) / 255.0

FG_CANVAS = 432          # o canvas do foreground @xxxhdpi (108dp × 4)
DENSITIES = {            # dpi → tamanho do canvas foreground
    "mdpi": 108, "hdpi": 162, "xhdpi": 216,
    "xxhdpi": 324, "xxxhdpi": 432,
}
LEGACY = {               # dpi → tamanho do ícone legacy
    "mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192,
}


def render_letters(canvas: int) -> Image.Image:
    """a MÁSCARA das letras ILS (branco sobre preto) — o stroke alarga o
    peso e o tracking justo mantém a SILHUETA sólida."""
    img = Image.new("L", (canvas, canvas), 0)
    d = ImageDraw.Draw(img)
    # o corpo: o tamanho calibra para a palavra caber na zona segura
    # (o círculo de 66dp = 61% do canvas) — as 3 letras + o tracking
    target_w = canvas * 0.545
    size = int(canvas * 0.62)
    while size > 8:
        f = ImageFont.truetype(FONT, size)
        tracking = int(size * -0.055)   # o tracking justo (as letras BEBEM)
        w = d.textlength("ILS", font=f) + tracking * 2
        if w <= target_w:
            break
        size -= 2
    f = ImageFont.truetype(FONT, size)
    tracking = int(size * -0.055)
    total_w = d.textlength("ILS", font=f) + tracking * 2
    ascent, descent = f.getmetrics()
    total_h = ascent + descent
    x = (canvas - total_w) / 2
    y = (canvas - total_h) / 2 - canvas * 0.045   # sobe: a lâmina entra por baixo
    stroke = max(2, int(size * 0.075))            # o PESO extra
    d.text((x, y), "I", font=f, fill=255, stroke_width=stroke)
    x += d.textlength("I", font=f) + tracking
    d.text((x, y), "L", font=f, fill=255, stroke_width=stroke)
    x += d.textlength("L", font=f) + tracking
    d.text((x, y), "S", font=f, fill=255, stroke_width=stroke)
    return img


def render_blade(canvas: int) -> Image.Image:
    """A LÂMINA DO HORIZONTE: a barra fina AZUL-ELÉTRICO→CIANO sob as
    letras (o disco de acreção visto de lado). 1.2.0-r2: a lâmina é SÓ
    azul/ciano — o quente ia NO FUNDO (arco subliminar) e o mix
    quente+frio a 48px lia-se LAMACENTO (a crítica da 1.ª ronda); a
    espessura sobe para sobreviver ao 48dp."""
    img = Image.new("L", (canvas, canvas), 0)
    d = ImageDraw.Draw(img)
    w = int(canvas * 0.50)
    h = max(3, int(canvas * 0.034))
    x0 = (canvas - w) // 2
    y0 = int(canvas * 0.685)
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], radius=h // 2, fill=255)
    return img


def gradient_fill(mask: Image.Image, top, bottom) -> Image.Image:
    """preenche a máscara com o gradiente vertical top→bottom."""
    n = canvas = mask.size[0]
    ys = np.linspace(0.0, 1.0, n)[:, None]
    grad = (top[None, :] * (1 - ys) + bottom[None, :] * ys)  # (n,3)
    out = np.zeros((n, n, 4), dtype=np.uint8)
    m = np.asarray(mask, dtype=np.float64) / 255.0
    out[..., :3] = (grad[:, None, :] * 255.0).astype(np.uint8)
    out[..., 3] = (m * 255).astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def bevel_top(mask: Image.Image, amount: float = 0.55) -> np.ndarray:
    """o bisel: a aresta de CIMA das letras acesa (o rim-light — o
    deslocamento da máscara para cima SUBTRAÍDO deixa só a aresta)."""
    n = mask.size[0]
    m = np.asarray(mask, dtype=np.float64) / 255.0
    shift = max(2, n // 180)
    m_up = np.zeros_like(m)
    m_up[shift:, :] = m[:-shift, :]
    edge = np.clip(m - m_up, 0.0, 1.0) * amount
    return edge


def build_foreground(canvas: int) -> np.ndarray:
    """o foreground ADAPTATIVO: as letras gradiente + o bisel + a lâmina
    (tudo dentro do círculo seguro de 66dp)."""
    letters = render_letters(canvas)
    blade = render_blade(canvas)

    # as LETRAS: o gradiente safira (a luz de cima) — 1.2.0-r2: o fundo do
    # gradiente sobe ao ELÉTRICO (o DEEP ia LAMACENTO a 48px — a crítica)
    letters_rgba = gradient_fill(letters, SOFT * 0.88 + ELECTRIC * 0.12, ELECTRIC)
    arr = np.asarray(letters_rgba, dtype=np.float64) / 255.0

    # o BISEL: a aresta superior no quase-branco-azulado
    edge = bevel_top(letters)
    edge_col = (SOFT * 0.55 + np.array([1.0, 1.0, 1.0]) * 0.45)
    arr[..., :3] = arr[..., :3] * (1 - edge[..., None]) + \
        edge_col[None, None, :] * edge[..., None]

    # a LÂMINA: azul-elétrico→ciano (FRIA e BRILHANTE — o contraste com as
    # letras vem do tom mais CLARO, não do calor)
    n = canvas
    xs = np.linspace(0.0, 1.0, n)[None, :, None]      # (1, n, 1)
    grad_h = ELECTRIC[None, None, :] * (1.0 - xs) + CYAN[None, None, :] * xs
    blade_col = np.broadcast_to(grad_h, (n, n, 3)).copy()
    blade_m = np.asarray(blade, dtype=np.float64) / 255.0

    out = arr.copy()
    ba = blade_m[..., None]
    out[..., :3] = blade_col * ba + out[..., :3] * (1.0 - ba)
    out[..., 3] = np.clip(blade_m + out[..., 3], 0.0, 1.0)

    rgba = np.zeros((n, n, 4), dtype=np.uint8)
    rgba[..., :3] = (np.clip(out[..., :3], 0, 1) * 255).astype(np.uint8)
    rgba[..., 3] = (out[..., 3] * 255).astype(np.uint8)
    return rgba


def build_monochrome(canvas: int) -> np.ndarray:
    """o MONOCROMÁTICO (themed icons): a MESMA geometria em branco puro."""
    letters = np.asarray(render_letters(canvas), dtype=np.float64) / 255.0
    blade = np.asarray(render_blade(canvas), dtype=np.float64) / 255.0
    alpha = np.clip(letters + blade, 0.0, 1.0)
    out = np.zeros((canvas, canvas, 4), dtype=np.uint8)
    out[..., 0:3] = 255
    out[..., 3] = (alpha * 255).astype(np.uint8)
    return out


def build_background(canvas: int) -> np.ndarray:
    """o FUNDO: preto profundo + o brilho radial azul contido + o arco
    diagonal quente quase subliminar (a presença, não o grito)."""
    n = canvas
    ys, xs = np.mgrid[0:n, 0:n].astype(np.float64)
    x = (xs - n / 2) / (n / 2)
    y = (ys - n / 2) / (n / 2)
    r = np.sqrt(x * x + y * y)

    col = np.zeros((n, n, 3)) + BG[None, None, :]
    # o brilho radial azul atrás das letras (MUITO contido: +8% no máx)
    glow = np.exp(-((x ** 2) * 2.6 + ((y + 0.22) ** 2) * 3.4))
    col += np.array([0.05, 0.10, 0.24])[None, None, :] * (glow * 0.40)[..., None]
    # o arco diagonal quente (o anel da identidade — quase subliminar)
    ang = np.deg2rad(-24.0)
    u = x * np.cos(ang) + y * np.sin(ang)
    v = -x * np.sin(ang) + y * np.cos(ang)
    ring = np.exp(-((np.abs(u) - 0.74) ** 2) / 0.010) * np.exp(-(v * v) / 0.34)
    col += WARM[None, None, :] * (ring * 0.10)[..., None]
    # a vinheta (as bordas ao PRETO)
    vig = np.clip(1.0 - np.clip((r - 0.55) / 0.60, 0.0, 1.0) * 0.30, 0.0, 1.0)
    col *= vig[..., None]

    out = np.zeros((n, n, 4), dtype=np.uint8)
    out[..., :3] = (np.clip(col, 0, 1) * 255).astype(np.uint8)
    out[..., 3] = 255
    return out


def round_mask(size: int, radius: int) -> np.ndarray:
    """a máscara de cantos arredondados do legacy."""
    y, x = np.mgrid[0:size, 0:size]
    r = radius
    cx = np.clip(x, r, size - 1 - r)
    cy = np.clip(y, r, size - 1 - r)
    d = np.sqrt((x - cx) ** 2 + (y - cy) ** 2)
    return (d <= r).astype(np.float64)


def circle_mask(size: int) -> np.ndarray:
    y, x = np.mgrid[0:size, 0:size].astype(np.float64)
    c = (size - 1) / 2
    return (np.sqrt((x - c) ** 2 + (y - c) ** 2) <= c).astype(np.float64)


def over(fg_u8: np.ndarray, bg_u8: np.ndarray) -> np.ndarray:
    """a composição src-over (as entradas chegam em UINT8 — a conversão
    AQUI: a 1.ª versão multiplicava 255×255 e o estouro VIRAVA as cores
    em dourado/verde — o bug que 3 rondas de crítica viram como «gold»)"""
    fg = fg_u8.astype(np.float64) / 255.0
    bg = bg_u8.astype(np.float64) / 255.0
    a = fg[..., 3:4]
    out = fg[..., :3] * a + bg[..., :3] * (1.0 - a)
    alpha = np.clip(a + bg[..., 3:4], 0.0, 1.0)
    res = np.zeros_like(fg)
    res[..., :3] = out
    res[..., 3:4] = alpha
    return (np.clip(res, 0.0, 1.0) * 255).astype(np.uint8)


def save(rgba: np.ndarray, path: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray(rgba).save(path, "PNG", optimize=True)
    print(f"  {os.path.relpath(path, ROOT):58s} "
          f"{os.path.getsize(path) / 1024:6.1f} KB")


def main() -> None:
    print("ils_icon_gen — o monograma ILS (o launcher da 1.2.0)")
    # a fonte de tudo: os canvases @xxxhdpi (432) — as densidades são
    # REDUÇÕES da mesma arte (nenhum re-render: a coerência é uma só)
    fg432 = build_foreground(FG_CANVAS)
    mono432 = build_monochrome(FG_CANVAS)
    bg432 = build_background(FG_CANVAS)

    # o composto LEGACY (o fundo + o foreground com o INSET da zona
    # segura — o conteúdo vive no círculo central de ~62%)
    legacy432 = over(
        _inset(fg432, 0.135), bg432)

    for dpi, fg_size in DENSITIES.items():
        fg = _resize(fg432, fg_size)
        mono = _resize(mono432, fg_size)
        save(fg, os.path.join(RES, f"mipmap-{dpi}", "ic_launcher_foreground.png"))
        save(mono, os.path.join(RES, f"mipmap-{dpi}", "ic_launcher_monochrome.png"))
        # o legacy: o composto no tamanho da densidade + as MÁSCARAS
        l = _resize(legacy432, LEGACY[dpi])
        sq = l.copy()
        m = round_mask(LEGACY[dpi], int(LEGACY[dpi] * 0.18))
        sq[..., 3] = (sq[..., 3].astype(np.float64) / 255.0 * m * 255).astype(np.uint8)
        save(sq, os.path.join(RES, f"mipmap-{dpi}", "ic_launcher.png"))
        rd = l.copy()
        mc = circle_mask(LEGACY[dpi])
        rd[..., 3] = (rd[..., 3].astype(np.float64) / 255.0 * mc * 255).astype(np.uint8)
        save(rd, os.path.join(RES, f"mipmap-{dpi}", "ic_launcher_round.png"))

    # o fundo (o LEGACY usa o PNG; o adaptativo usa o COLOR sólido)
    save(bg432, os.path.join(RES, "drawable-nodpi", "ils_background.png"))

    # a pré-visualização da direção de arte (docs/ — a prova da casa)
    pv = np.zeros((FG_CANVAS, FG_CANVAS * 3, 4), dtype=np.uint8)
    pv[:, :FG_CANVAS] = over(fg432, bg432)
    pv[:, FG_CANVAS:FG_CANVAS * 2] = legacy432
    pv[:, FG_CANVAS * 2:] = _on_dark(mono432)
    Image.fromarray(pv).save(
        os.path.join(ROOT, "docs", "ils-icon-1.2.0-preview.png"), "PNG",
        optimize=True)
    print("  preview: docs/ils-icon-1.2.0-preview.png "
          "(adaptativo · legacy · monocromático)")
    print("OK — o ILS está assado (o strong silhouette a 48dp é as letras)")


def _inset(rgba: np.ndarray, frac: float) -> np.ndarray:
    """reduz o conteúdo do canvas (o legacy compõe o foreground DENTRO)."""
    n = rgba.shape[0]
    img = Image.fromarray(_resize_premult(rgba, int(n * (1.0 - 2.0 * frac))))
    out = np.zeros((n, n, 4), dtype=np.uint8)
    off = (n - int(n * (1.0 - 2.0 * frac))) // 2
    inner = int(n * (1.0 - 2.0 * frac))
    out[off:off + inner, off:off + inner] = np.asarray(img)
    return out


def _resize_premult(rgba: np.ndarray, size: int) -> np.ndarray:
    return _resize(rgba, size)


def _resize(rgba: np.ndarray, size: int) -> np.ndarray:
    """o resize PREMULTIPLICADO (1.2.0-r2: o LANCZOS em alpha RETO cria
    os HALOS cromáticos; o premultiply compõe certo — e o un-premultiply
    CLAMPA: os px de alpha ~0 davam divisão estourada e cores LIXO)."""
    arr = rgba.astype(np.float64) / 255.0
    a = arr[..., 3:4]
    pre = np.zeros_like(arr)
    pre[..., :3] = arr[..., :3] * a
    pre[..., 3] = arr[..., 3]
    img = Image.fromarray((pre * 255).astype(np.uint8))
    img = img.resize((size, size), Image.LANCZOS)
    out = np.asarray(img, dtype=np.float64) / 255.0
    ao = out[..., 3:4]
    strong = ao > 0.5   # só o alpha FIRME volta a cor (o resto é borda)
    res = np.zeros_like(out)
    res[..., :3] = np.where(
        strong, np.clip(out[..., :3] / np.clip(ao, 1e-6, None), 0.0, 1.0), 0.0)
    res[..., 3] = out[..., 3]
    return (np.clip(res, 0.0, 1.0) * 255).astype(np.uint8)


def _on_dark(mono: np.ndarray) -> np.ndarray:
    """o monocromático sobre o preto (p/ o preview ver a geometria)."""
    n = mono.shape[0]
    out = np.zeros((n, n, 4), dtype=np.uint8)
    a = mono[..., 3:4].astype(np.float64) / 255.0
    out[..., :3] = (mono[..., :3] * a).astype(np.uint8)
    out[..., 3] = 255
    return out


if __name__ == "__main__":
    main()
