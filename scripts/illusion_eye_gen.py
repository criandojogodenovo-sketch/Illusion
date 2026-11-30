#!/usr/bin/env python3
"""illusion_eye_gen.py — o gerador do OLHO da marca ILLUSION.

A identidade visual definida pelo dono (Stage 1 §3): olho humano
hiper-realista, íris azul-safira, reflexos violeta subtis, fundo grafite
escuro. O asset é ESTÁTICO (o contrato de performance: zero trabalho GPU
em runtime — carregado assíncrono, sem animação contínua).

A renderização é por pixel com numpy (camadas de sombreamento suaves
impossíveis com vetores achatados):
  · esclera com sombreamento esférico e tinte azulado-cinza;
  · íris: anel límbico escuro, fibras radiais (ruído senoidal em 2 bandas),
    zona criptal, puxe radial para a pupila;
  · reflexos violeta subtis (dois arcos de brilho);
  · pupila com micro-desfoco e brilho especular (catchlight) canto
    superior-esquerdo + reflexo secundário inferior-direito;
  · pálpebra superior/esquerda: sombra suave projetada;
  · pós-processo: vinheta, aberração cromática subtil no limbo, grão fino.

Saída: PNG RGBA 1024² (a fonte) + 512² (drawable-nodpi — o tamanho que a
tela de boas-vindas usa em qualquer densidade).
"""
import numpy as np
import struct
import zlib
import sys
import os


def write_png(path: str, rgba: np.ndarray) -> None:
    """PNG RGBA mínimo (sem dependências)."""
    h, w = rgba.shape[:2]
    raw = b"".join(
        b"\x00" + rgba[y].tobytes() for y in range(h)
    )

    def chunk(tag: bytes, data: bytes) -> bytes:
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def render(size: int = 1024, seed: int = 20261128) -> np.ndarray:
    rng = np.random.default_rng(seed)
    N = size
    cx = cy = N / 2.0
    ys, xs = np.mgrid[0:N, 0:N].astype(np.float64)
    x = (xs - cx) / (N / 2.0)
    y = (ys - cy) / (N / 2.0)
    r = np.sqrt(x * x + y * y)
    theta = np.arctan2(y, x)

    out = np.zeros((N, N, 4), dtype=np.uint8)
    rgb = np.zeros((N, N, 3), dtype=np.float64)

    # ---- geometria ---------------------------------------------------------
    # olho aberto: as pálpebras recortam uma amêndoa (limbus elíptico)
    lid_top = -0.98 * (1.05 - 0.45 * x * x) + 0.22      # pálpebra sup.
    lid_bot = 0.92 * (1.05 - 0.50 * x * x) - 0.16       # inferior
    eye_open = (y > lid_top) & (y < lid_bot)
    iris_r = 0.44
    pupil_r = 0.175
    in_iris = r < iris_r * (1.0 + 0.012 * np.cos(2 * theta))  # leve assimetria
    in_pupil = r < pupil_r * (1.0 + 0.03 * np.cos(theta + 0.6))

    # ---- esclera (sombras esféricas + tinte azulado) -----------------------
    sclera = np.array([0.855, 0.872, 0.902])            # branco azulado
    sphere = 1.0 - 0.42 * (r ** 2.4)                    # curvatura do globo
    corner = np.clip(1.0 - 0.75 * np.abs(x) ** 3.0, 0.0, 1.0)  # cantos rosados
    pink = np.array([0.78, 0.56, 0.56])
    scl = (sclera[None, None, :] * sphere[..., None]
           * (corner ** 1.6)[..., None]
           + pink[None, None, :] * (1.0 - corner ** 1.6)[..., None])
    # veias finíssimas (ruído de baixa frequência, quase subliminar)
    veins = 0.02 * np.sin(12.0 * theta + 3.0 * np.sin(6.0 * r)) * (r > 0.5)
    scl *= (1.0 + veins[..., None])

    # ---- íris (a joia safira) ----------------------------------------------
    rn = np.clip(r / iris_r, 0.0, 1.0)                  # raio normalizado
    # fibras radiais: 2 bandas de ruído senoidal (as estrias da íris)
    fibA = np.sin(theta * 96.0 + 4.0 * np.sin(theta * 7.0 + 1.3)) * 0.5 + 0.5
    fibB = np.sin(theta * 53.0 + 2.2 + 3.0 * np.sin(theta * 11.0)) * 0.5 + 0.5
    fibers = 0.55 * fibA + 0.45 * fibB
    # gradiente radial da safira: externa profunda → interna luminosa
    deep = np.array([0.045, 0.115, 0.335])              # azul profundo
    mid = np.array([0.110, 0.290, 0.620])               # azul-safira
    inner = np.array([0.265, 0.505, 0.830])             # azul claro
    t = np.clip((rn - pupil_r / iris_r) / (1.0 - pupil_r / iris_r), 0.0, 1.0)
    iris_col = (deep[None, None, :] * (1.0 - t[..., None]) ** 1.7
                + mid[None, None, :] * 1.6 * t[..., None] * (1.0 - t[..., None])
                + inner[None, None, :] * t[..., None] ** 1.9)
    # as fibras modulam luminosidade (estrias claras/escuras)
    fib_amt = 0.30 * np.clip(1.0 - np.abs(rn - 0.55) * 1.4, 0.12, 1.0)
    iris_col *= (1.0 - fib_amt * (0.5 - fibers))[..., None]
    # zona criptal (colarete): anel irregular mais escuro a ~55%
    crypt = np.exp(-((rn - 0.56) ** 2) / 0.004) * (0.65 + 0.35 * fibers)
    iris_col *= (1.0 - 0.22 * crypt)[..., None]
    # puxe radial junto à pupila (a musculatura)
    pull = np.exp(-((rn - 0.30) ** 2) / 0.010)
    iris_col *= (1.0 + 0.10 * pull * fibers)[..., None]
    # anel LÍMBICO escuro (a moldura da íris)
    limbal = np.exp(-((rn - 0.965) ** 2) / 0.0016)
    iris_col *= (1.0 - 0.72 * limbal)[..., None]
    # reflexos violeta subtis (a assinatura ILLUSION): 2 arcos frios
    arc1 = np.exp(-((theta - 0.85) ** 2) / 0.10) * np.exp(
        -((rn - 0.62) ** 2) / 0.028)
    arc2 = np.exp(-((theta - 0.85 - np.pi) ** 2) / 0.16) * np.exp(
        -((rn - 0.50) ** 2) / 0.040)
    violet = np.array([0.58, 0.42, 0.92])
    iris_col += violet[None, None, :] * (0.20 * arc1 + 0.12 * arc2)[..., None]
    # brilho especular global suave (topo-esquerda do globo)
    spec = np.exp(-(((x + 0.42) ** 2 + (y + 0.55) ** 2) / 0.10))
    iris_col += np.array([0.30, 0.36, 0.46])[None, None, :] * spec[..., None]

    iris_col = np.clip(iris_col, 0.0, 1.0)

    # ---- pupila ------------------------------------------------------------
    pupil_col = np.array([0.015, 0.020, 0.033])
    # micro suavidade na borda da pupila
    pupil_soft = np.exp(-((r - pupil_r) ** 2) / 0.00012)

    # ---- composição ----------------------------------------------------------
    img = scl.copy()
    # a íris cobre a esclera
    m_iris = in_iris & ~in_pupil
    img[m_iris] = iris_col[m_iris]
    img[in_pupil] = pupil_col[None, :]
    # suavização da borda da pupila
    blend = pupil_soft * in_iris
    img = img * (1.0 - blend[..., None]) + pupil_col[None, None, :] * blend[
        ..., None]
    # suavização da borda da íris (o limbo com aberração cromática subtil)
    iris_edge = np.exp(-((r - iris_r) ** 2) / 0.00030) * eye_open
    ca_shift = 0.006  # aberração cromática: o canal R "sai" um pouco mais
    r_shift = np.sqrt((x - ca_shift) ** 2 + y ** 2)
    iris_edge_r = np.exp(-((r_shift - iris_r) ** 2) / 0.00030) * eye_open
    img[..., 0] = img[..., 0] * (1.0 - iris_edge_r * 0.5) + iris_col[
        ..., 0] * iris_edge_r * 0.5
    img = img * (1.0 - iris_edge[..., None] * 0.35) + np.clip(
        iris_col, 0, 1) * iris_edge[..., None] * 0.35

    # ---- catchlight (o reflexo da janela — a vida do olho) -----------------
    cl_cx, cl_cy, cl_r = -0.175, -0.235, 0.085
    dc = np.sqrt((x - cl_cx) ** 2 + (y - cl_cy) ** 2)
    catch = np.clip(1.0 - dc / cl_r, 0.0, 1.0) ** 1.6
    catch = np.minimum(1.0, catch + 0.35 * np.clip(
        1.0 - dc / (cl_r * 2.1), 0.0, 1.0) ** 2.0)
    img = img * (1.0 - 0.92 * catch[..., None]) + np.array(
        [0.97, 0.99, 1.0])[None, None, :] * 0.92 * catch[..., None]
    # reflexo secundário (canto inferior-direito, mais fraco e frio)
    dc2 = np.sqrt((x - 0.275) ** 2 + (y - 0.30) ** 2)
    catch2 = np.clip(1.0 - dc2 / 0.045, 0.0, 1.0) ** 2.0
    img = img * (1.0 - 0.30 * catch2[..., None]) + np.array(
        [0.72, 0.80, 0.98])[None, None, :] * 0.30 * catch2[..., None]

    # ---- pálpebras: sombra projetada suave ---------------------------------
    lid_shade = np.exp(-((y - lid_top) ** 2) / 0.012) * 0.55
    lid_shade += np.exp(-((y - lid_bot) ** 2) / 0.010) * 0.38
    lid_shade *= np.clip(1.0 - np.abs(x) ** 2.2, 0.15, 1.0)
    img *= (1.0 - lid_shade[..., None])

    # ---- fora do olho: o grafite profundo da marca -------------------------
    bg = np.array([0.043, 0.043, 0.051])               # #0B0B0D
    halo = 1.0 + 0.22 * np.exp(-r ** 2 / 1.1)          # halo suave
    bg_grad = bg[None, None, :] * halo[..., None]
    img = img * eye_open[..., None] + bg_grad * (~eye_open)[..., None]

    # transição suave das pálpebras (o recorte da amêndoa)
    edge_soft = np.clip(
        (y - lid_top) / 0.030, 0.0, 1.0) * np.clip(
        (lid_bot - y) / 0.030, 0.0, 1.0)
    edge_soft = edge_soft ** 0.8
    img = bg_grad * (1.0 - edge_soft)[..., None] + img * edge_soft[..., None]

    # ---- vinheta + grão fino -----------------------------------------------
    vig = 1.0 - 0.34 * np.clip(r ** 2.2 - 0.30, 0.0, 1.0)
    img *= vig[..., None]
    grain = (rng.random((N, N, 1)) - 0.5) * 0.012
    img = np.clip(img + grain, 0.0, 1.0)

    out[..., :3] = (img * 255.0 + 0.5).astype(np.uint8)
    out[..., 3] = 255   # opaco (fundo grafite PRÓPRIO — não transparente)
    return out


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(here)
    res = os.path.join(repo, "app/src/main/res/drawable-nodpi")
    os.makedirs(res, exist_ok=True)

    big = render(1024)
    write_png(os.path.join(res, "illusion_eye.png"), big)

    # 512: downsample por caixa 2x2 (a tela de boas-vindas usa ESTA)
    small = big.reshape(512, 2, 512, 2, 4).mean(axis=(1, 3)).astype(np.uint8)
    write_png(os.path.join(res, "illusion_eye_512.png"), small)

    # 256: a versão compacta (a barra/ícone de marca)
    tiny = big.reshape(256, 4, 256, 4, 4).mean(axis=(1, 3)).astype(np.uint8)
    write_png(os.path.join(res, "illusion_eye_256.png"), tiny)

    for f in ("illusion_eye.png", "illusion_eye_512.png",
              "illusion_eye_256.png"):
        p = os.path.join(res, f)
        print(f"{f}: {os.path.getsize(p)} bytes")


if __name__ == "__main__":
    main()
