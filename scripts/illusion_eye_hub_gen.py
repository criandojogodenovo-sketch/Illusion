#!/usr/bin/env python3
"""illusion_eye_hub_gen.py — O OLHO ANIMADO DO HUB ILLUSION 1.2.0 (Stage 1.2 §B/§C).

O pedido do dono: «um OLHO HIPER-REALISTA ENORME que ocupa quase o ecrã
inteiro, parcialmente cortado pelas bordas» — o hub deixa de ter um logo
estático ao centro e ganha O OLHO como IDENTIDADE VIVA. A ARQUITETURA é
a cláusula de performance do briefing (Parte C: «avoid expensive
per-frame bitmap generation»): o gerador ASSA as camadas em PNGs e o
runtime só faz TRANSFORMAÇÕES GPU (rotação/escala/translação/alpha) —
ZERO geração de bitmap por frame.

AS CAMADAS (todas 1024² RGBA, drawable-nodpi, centro EXATO no centro do
canvas — a rotação exige isso):

  hub_eye_bg.png        o espaço quase preto + as estrelas frias + o VÉU
                        violeta + o ANEL DIAGONAL QUENTE (o detalhe de
                        contraste preservado da identidade 1.1.0 — o
                        branco-dourado contido do disco) + a vinheta.
  hub_eye_iris.png      a ÍRIS SAFIRA com as FIBRAS RADIAIS EM ESPIRAL
                        (a acreção da casa): o CIANO VIVO junto à pupila
                        → o azul-elétrico → o safira profundo, os criptos
                        escuros, o anel límbico, os toques violeta.
  hub_eye_pupil.png     a PUPILA: o horizonte de eventos (preto absoluto)
                        + o ANEL DE FÓTONS em lâmina + a corona fria.
  hub_eye_stream_a.png  as CORRENTES ELÉTRICAS internas (r 0.16..0.36):
                        filamentos pretos e azul-elétrico em ESPIRAL de
                        acreção com faíscas brancas/ciano ocasionais.
  hub_eye_stream_b.png  as correntes MÉDIAS (r 0.30..0.64) — ATRAVESSAM o
                        limbo e SAEM para o ecrã (o pedido: «extend beyond
                        the iris into the surrounding screen»).
  hub_eye_stream_c.png  os WISPS exteriores (r 0.55..1.05) — arcos
                        esparsos, quase subliminares.
  hub_eye_specular.png  os REFLEXOS MOLHADOS FIXOS (não rodam com a íris
                        — são do AMBIENTE): os dois catchlights, a cúpula
                        da córnea, a linha húmida inferior.
  hub_eye_lid.png       a PÁLPEBRA (o piscar): a curva da amêndoa com a
                        penumbra suave e o rim-light frio; a de baixo é a
                        MESMA espelhada no runtime.
  hub_eye_static.png    o COMPOSTO (bg+íris+pupila+correntes+reflexos) —
                        o modo de MOVIMENTO REDUZIDO desenha SÓ isto (a
                        cláusula low-power: um único asset, zero loop).

A física segue a INTERPRETAÇÃO artística honesta da casa (a 1.1.0): o
doppler lê-se ~2×, o anel de fótons é LÂMINA (não nevoeiro), o espaço é
QUASE preto — o contraste é o luxo. O gerador VERIFICA-SE sozinho
(perfis radiais numéricos + coberturas — a mesma cultura do
illusion_identity_gen.py).
"""
import numpy as np
import sys
import os

try:
    from PIL import Image
except ImportError:  # pragma: no cover — o CI tem PIL (gen_app_icon.py usa)
    print("ERRO: PIL indisponível (pip install pillow)")
    sys.exit(1)

SIZE = 1024
OUT_DIR = os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
    "app/src/main/res/drawable-nodpi")


def coords(n: int = SIZE):
    """malha normalizada: x,y ∈ [-1,1], y para BAIXO (tela)."""
    ys, xs = np.mgrid[0:n, 0:n].astype(np.float64)
    x = (xs - (n - 1) / 2.0) / (n / 2.0)
    y = (ys - (n - 1) / 2.0) / (n / 2.0)
    r = np.sqrt(x * x + y * y)
    theta = np.arctan2(y, x)
    return x, y, r, theta


def save(rgba: np.ndarray, name: str) -> str:
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name)
    Image.fromarray(rgba.astype(np.uint8)).save(
        path, "PNG", optimize=True)
    return path


def coverage(rgba: np.ndarray, label: str) -> None:
    """o relatório de cobertura (a cultura da casa: números, não achismo)."""
    a = rgba[..., 3].astype(np.float64) / 255.0
    nz = a > 0.02
    lum = ((rgba[..., 0] * 0.30 + rgba[..., 1] * 0.59 +
            rgba[..., 2] * 0.11) / 255.0)
    lum_nz = (lum * a)[nz].mean() if nz.any() else 0.0
    print(f"  {label:22s} alpha>2%: {nz.mean() * 100:5.1f}% · "
          f"luminância média (visível): {lum_nz:.3f} · "
          f"px máx alpha: {rgba[..., 3].max()}")


# ---------------------------------------------------------------------------
# A ÍRIS — as fibras em ESPIRAL de acreção (a evolução 1.2.0: mais
# harmónicos = textura MICROSCÓPICA; o ciano VIVO junto à pupila)
# ---------------------------------------------------------------------------
def spiral_fibers(theta, rn, seed=11,
                  harmonics=(10, 17, 26, 38, 55, 71, 92, 131, 173)):
    rng = np.random.default_rng(seed)
    acc = np.zeros(theta.shape, dtype=np.float64)
    # o swirl decai com rn: 2.2 fora (espiral aberta) → 0.25 dentro
    swirl_r = 0.25 + 2.0 * np.clip(rn, 0.0, 1.0) ** 1.4
    for i, k in enumerate(harmonics):
        phase = rng.uniform(0, 2 * np.pi)
        jitter = 0.8 + 0.4 * rng.uniform()
        acc += np.sin(k * (theta + jitter * swirl_r * rn) + phase) / (1.0 + i * 0.55)
    return np.clip(acc * 0.33 + 0.5, 0.0, 1.0)


def render_iris() -> np.ndarray:
    n = SIZE
    x, y, r, theta = coords(n)
    rng = np.random.default_rng(20261129)

    iris_r = 0.435
    rn = np.clip(r / iris_r, 0.0, 1.0)

    # ---- A ANATOMIA DA ÍRIS REAL (a crítica da 1.ª ronda: «flat royal-blue
    # disc» — a cura são DOIS planos de feços + o colarete + os criptos) --
    # o plano RADIAL (o esfíncter): feços fortes e CONTRASTADOS que nascem
    # junto à pupila e se abrem em LEQUE (o r do enrolamento decai)
    radial = spiral_fibers(theta, rn, seed=11,
                            harmonics=(14, 23, 37, 51, 69))
    # o plano DILATADOR (o segundo músculo): mais fino, CRUZADO — o
    # cruzamento dos dois planos é o que faz a íris real ler-se ORGÂNICA
    dilator = spiral_fibers(theta, rn, seed=47,
                             harmonics=(89, 131, 193, 271, 353))
    # os FEÇOS em LÂMINA: |v-0.5| elevado = filamentos FINOS e claros com
    # VALES escuros entre eles (a 1.ª ronda tinha modulação suave demais —
    # «uniform noise texture»)
    blades = np.abs(radial - 0.5) ** 0.62
    blades = np.clip((blades - 0.06) / 0.44, 0.0, 1.0)
    fine = np.abs(dilator - 0.5) ** 0.55
    # o grain orgânico (a íris real tem manchas, não só raios)
    grain = rng.random((n, n))

    # o GRADIENTE RADIAL (o ciano vivo junto à pupila → o elétrico → o
    # safira profundo — mantém o pedido do dono)
    cyan_hot = np.array([0.44, 0.90, 1.00])
    electric = np.array([0.16, 0.44, 0.96])
    sapphire = np.array([0.070, 0.230, 0.660])
    deep = np.array([0.016, 0.062, 0.210])

    t = rn ** 0.78
    col = (deep[None, None, :]
           + (sapphire - deep)[None, None, :] * np.clip(t / 0.45, 0, 1)[..., None]
           + (electric - sapphire)[None, None, :] *
           np.clip((t - 0.35) / 0.45, 0, 1)[..., None]
           + (cyan_hot - electric)[None, None, :] *
           np.clip((t - 0.74) / 0.26, 0, 1)[..., None])
    # o brilho ciano APERTA junto à pupila (a acreção aquece ao cair)
    inner_glow = np.exp(-((rn - 0.24) ** 2) / 0.010) * 0.85 + \
        np.exp(-((rn - 0.10) ** 2) / 0.004) * 0.55
    col += np.array([0.30, 0.72, 1.00])[None, None, :] * inner_glow[..., None]

    # ---- A MODULAÇÃO DOS BEÇOS (o contraste que faltava): os feços
    # BRILHANTES ganham o elétrico-claro; os VALES entre eles afundam no
    # azul-negro — a profundidade da câmara anterior do olho real (a 2.ª
    # ronda ESTOUROU: 0.62+0.9 empilhavam >2.0 no azul — a 3.ª calibra)
    mid_zone = np.clip(1.0 - np.abs(rn - 0.50) * 1.35, 0.10, 1.0)
    bright = np.clip(blades * (0.55 + 0.45 * fine) - 0.18, 0.0, 1.0)
    col += np.array([0.22, 0.44, 0.78])[None, None, :] * \
        (bright * mid_zone * 0.42)[..., None]
    valleys = np.clip(0.5 - blades, 0.0, 1.0) * mid_zone
    col *= (1.0 - 0.55 * valleys)[..., None]
    # as correntes que caem no horizonte: o ciano-branco dos beços internos
    col += np.array([0.62, 0.90, 1.00])[None, None, :] * (
        inner_glow * bright * 0.42)[..., None]

    # O COLARETE (a coroa zigzag a ~42% — a estrutura anatômica que a
    # crítica pediu): um anel claro com DENTES
    zig = 0.5 + 0.5 * np.sin(theta * 61.0 + 2.0 * np.sin(theta * 7.0))
    collarette = np.exp(-((rn - 0.42) ** 2) / 0.0016) * (0.35 + 0.65 * zig)
    col += np.array([0.50, 0.78, 1.00])[None, None, :] * \
        (collarette * 0.18)[..., None]
    # a sombra interna do colarete (o degrau de profundidade)
    col *= (1.0 - 0.30 * np.exp(-((rn - 0.50) ** 2) / 0.0030))[..., None]

    # os CRIPTOS (as manchas escuras orgânicas — a zona criptal)
    crypt_noise = rng.random((n // 4, n // 4))
    crypt = np.array(Image.fromarray(
        (crypt_noise * 255).astype(np.uint8)).resize((n, n)),
        dtype=np.float64) / 255.0
    crypt_band = np.exp(-((rn - 0.62) ** 2) / 0.030)
    crypt_mask = ((crypt > 0.60) & (crypt_band > 0.25)).astype(np.float64)
    col *= (1.0 - 0.38 * crypt_mask * crypt_band)[..., None]

    # o grain fino (a textura microscópica)
    col *= (1.0 + 0.075 * (grain - 0.5))[..., None]

    # os toques VIOLETA (a assinatura — só onde a luz dobra)
    arc1 = np.exp(-((theta - 0.95) ** 2) / 0.10) * np.exp(-((rn - 0.66) ** 2) / 0.030)
    arc2 = np.exp(-((theta - 0.95 - np.pi) ** 2) / 0.16) * np.exp(-((rn - 0.50) ** 2) / 0.045)
    col += np.array([0.56, 0.40, 1.00])[None, None, :] * \
        (0.30 * arc1 + 0.20 * arc2)[..., None]

    # O ANEL LÍMBICO NÍTIDO (a crítica: «no limbal ring — soft haze»): a
    # moldura escura GROSSA com a borda interior CRISP (o corte do limbo
    # esclerocorneal real) e o corte exterior em 2px
    limbal = np.clip((0.985 - rn) / 0.105, 0.0, 1.0) ** 0.72
    col *= (1.0 - 0.88 * limbal)[..., None]
    # o brilho úmido EXTERNO do limbo (a transição da córnea)
    col += np.array([0.24, 0.44, 0.86])[None, None, :] * \
        (np.exp(-((rn - 0.955) ** 2) / 0.00020) * 0.5)[..., None]

    col = np.clip(col, 0.0, 1.0)

    # o ALPHA: opaco ATÉ ao corte do limbo (a moldura TAPA o fundo — o
    # «soft haze» da 1.ª ronda era o alpha a derreter a moldura); o corte
    # exterior é UM feather de 2px, nada mais. ATENÇÃO: o alpha usa o raio
    # NÃO-CLAMPADO (o rn clampado a 1.0 fazia o feather valer 0.68 em
    # TODO o exterior — a íris virava um quadrado translúcido)
    rn_raw = r / iris_r
    feather = np.clip((1.015 - rn_raw) / 0.022, 0.0, 1.0)
    alpha = np.maximum(feather, np.where(rn_raw < 0.995, 1.0, 0.0))
    alpha = np.clip(alpha, 0.0, 1.0)

    out = np.zeros((n, n, 4), dtype=np.uint8)
    out[..., :3] = (col * 255.0).astype(np.uint8)
    out[..., 3] = (alpha * 255.0).astype(np.uint8)
    return out


# ---------------------------------------------------------------------------
# A PUPILA — o horizonte de eventos + o anel de fótons em LÂMINA
# ---------------------------------------------------------------------------
def render_pupil() -> np.ndarray:
    n = SIZE
    x, y, r, theta = coords(n)
    pupil_r = 0.150

    out = np.zeros((n, n, 4), dtype=np.uint8)
    # o horizonte: PRETO ABSOLUTO, opaco
    in_pupil = r < pupil_r * (1.0 + 0.018 * np.cos(2 * theta))
    # a borda orgânica (o horizonte real não é um compasso)
    edge = np.clip((pupil_r * 1.012 - r) / 0.008, 0.0, 1.0)
    # o ANEL DE FÓTONS em LÂMINA (a assinatura EHT: linha FINA brilhante)
    photon = np.exp(-((r - (pupil_r + 0.006)) ** 2) / 0.000045)
    # a corona fria (o respiro largo secundário)
    corona = np.exp(-((r - (pupil_r + 0.020)) ** 2) / 0.000420)
    # o doppler do anel (o lado que se aproxima brilha MAIS — a esquerda)
    dopp = 0.68 + 0.32 * np.clip(np.cos(theta + np.pi) * 0.5 + 0.5, 0.0, 1.0)

    ring_col = (np.array([0.72, 0.93, 1.00])[None, None, :] * photon[..., None]
                + np.array([0.30, 0.66, 1.00])[None, None, :] * corona[..., None])
    ring_col *= dopp[..., None]
    ring_alpha = np.clip(photon * 1.6 + corona * 0.85, 0.0, 1.0)

    out[..., 3] = (np.clip(np.maximum(edge, ring_alpha), 0.0, 1.0) * 255).astype(np.uint8)
    rgb = np.zeros((n, n, 3))
    rgb[..., :3] = np.clip(ring_col, 0.0, 1.0)
    out[..., :3] = (rgb * 255).astype(np.uint8)
    return out


# ---------------------------------------------------------------------------
# AS CORRENTES ELÉTRICAS (3 camadas — espirais de acreção que SAEM do olho)
# ---------------------------------------------------------------------------
def render_streams(r_in: float, r_out: float, arms: int, seed: int,
                   intensity: float, spark: float, swirl_k: float) -> np.ndarray:
    n = SIZE
    x, y, r, theta = coords(n)
    rng = np.random.default_rng(seed)

    # ---- AS CORRENTES EM CAMADAS (a crítica da 1.ª ronda: «too uniform,
    # one brush one pass» — a cura são TRÊS passes com pincéis DIFERENTES)
    field = np.zeros((n, n), dtype=np.float64)
    arm_seeds = rng.uniform(0, 2 * np.pi, arms)
    # PASSO 1: os braços PRINCIPAIS — largura/intensidade VARIÁVEIS por
    # braço (o desigual do real; nada de carimbo)
    for k in range(arms):
        ph = arm_seeds[k]
        width = (0.035 + 0.11 * rng.uniform()) * (0.55 + 0.9 * (r / r_out))
        amp = 0.45 + 0.55 * rng.uniform()
        arm_theta = ph + swirl_k * np.log(np.clip(r, r_in * 0.8, None) / r_in + 0.18)
        d = np.angle(np.exp(1j * (theta - arm_theta)))
        wob = 1.0 + 0.55 * np.sin(3.1 * r * 7.0 + ph * 5.0) * np.exp(-r)
        band = np.exp(-(d * d) / (2.0 * (width * wob) ** 2))
        radial = np.exp(-((r - (r_in + r_out) / 2) ** 2) /
                        (2.0 * ((r_out - r_in) / 2.1) ** 2))
        # os SEGMENTOS PARTIDOS: o braço é INTERROMPIDO ao longo do caminho
        # (a turbulência real come os filetes — nada de arcos contínuos)
        seg = 0.5 + 0.5 * np.sin(d * 0.0 + 2.3 * np.sin(arm_theta * 2.0 + r * 9.0)
                                  + ph)
        seg = (seg > 0.24).astype(np.float64) * (0.55 + 0.45 * seg)
        field += band * radial * amp * seg
    # PASSO 2: os FILETES FINOS por cima (mais numerosos, mais fracos, com
    # o swirl DIFERENTE — as camadas de profundidade diferentes)
    for k in range(arms * 3):
        ph = rng.uniform(0, 2 * np.pi)
        width = 0.014 + 0.030 * rng.uniform()
        amp = 0.16 + 0.22 * rng.uniform()
        k2 = swirl_k * (0.6 + 0.8 * rng.uniform())
        arm_theta = ph + k2 * np.log(np.clip(r, r_in * 0.8, None) / r_in + 0.18)
        d = np.angle(np.exp(1j * (theta - arm_theta)))
        band = np.exp(-(d * d) / (2.0 * width ** 2))
        radial = np.exp(-((r - (r_in + r_out * 1.02) / 2) ** 2) /
                        (2.0 * ((r_out - r_in) / 1.85) ** 2))
        field += band * radial * amp
    field = np.clip(field, 0.0, 1.0)

    # PASSO 3: os RELÂMPAGOS — desvios finos e BRILHANTES (o pedido
    # «lightning-like»: jagged, não bandas suaves)
    bolt = np.abs(np.sin(theta * 23.0 + 4.0 * np.sin(r * 11.0) + seed))
    bolt = np.exp(-((bolt - 1.0) ** 2) / 0.004) * (field ** 0.5)
    bolt2 = np.abs(np.sin(theta * 41.0 + 9.0 * np.sin(r * 17.0 + 2.0) + seed * 2))
    bolt2 = np.exp(-((bolt2 - 1.0) ** 2) / 0.0025) * (field ** 0.7)

    electric = np.array([0.24, 0.52, 1.00])
    white_core = np.array([0.88, 0.97, 1.00])

    col = (electric[None, None, :] * (field ** 0.80)[..., None]
           + white_core[None, None, :] * ((bolt * 0.75 + bolt2 * 0.55))[..., None])
    # as FAÍSCAS ocasionais (pontos brancos/ciano — «occasional highlights»)
    spark_field = rng.random((n, n))
    sparks = (spark_field > (1.0 - spark * 0.00030)) & (field > 0.18)
    col[sparks] = np.array([0.95, 1.00, 1.00])

    # o alpha com o DEPTH FALLOFF (as camas de fora mais fracas e mais
    # transparentes — «different depths and motion speeds» do briefing)
    depth = np.clip((r_out * 1.35 - r) / (r_out * 0.9), 0.0, 1.0) ** 0.8
    alpha = np.clip(field * 1.15 + bolt * 0.65 + bolt2 * 0.4, 0.0, 1.0)
    alpha *= intensity * depth
    # a PUPILA come tudo (o horizonte não perdoa) e o degradê para fora
    alpha *= np.clip((r - 0.155) / 0.03, 0.0, 1.0)
    alpha *= np.clip((r_out * 1.10 - r) / (r_out * 0.14), 0.0, 1.0)
    alpha = np.clip(alpha, 0.0, 1.0)

    out = np.zeros((n, n, 4), dtype=np.uint8)
    out[..., :3] = (np.clip(col, 0.0, 1.0) * 255).astype(np.uint8)
    out[..., 3] = (alpha * 255).astype(np.uint8)
    return out


# ---------------------------------------------------------------------------
# OS REFLEXOS MOLHADOS (FIXOS — são do AMBIENTE, não rodam com a íris)
# ---------------------------------------------------------------------------
def render_specular() -> np.ndarray:
    n = SIZE
    x, y, r, theta = coords(n)
    out = np.zeros((n, n, 4), dtype=np.uint8)

    # ---- O SISTEMA DE REFLEXOS DE 3 ATOS (a crítica da 1.ª ronda: «lazy
    # — one soft blob»): a córnea molhada real tem a CHAVE DURA + o
    # AMBIENTE LARGO + o CONTRALUZ pequeno — os três juntos vendem «wet»
    # 1. a CHAVE (a janela): borda quase NÍTIDA (o corte da luz)
    kx, ky = -0.185, -0.150
    key_soft = np.exp(-(((x - kx) ** 2) / 0.00160 + ((y - ky) ** 2) / 0.00110))
    key_hard = np.exp(-(((x - kx) ** 2) / 0.00042 + ((y - ky) ** 2) / 0.00030))
    # 2. o AMBIENTE (a sala refletida na cúpula): GRANDE, suave, frio
    env = np.exp(-(((x + 0.26) ** 2) / 0.085 + ((y + 0.30) ** 2) / 0.045))
    # 3. o CONTRALUZ pequeno (o rebordo do anel quente) inf-dir
    c2 = np.exp(-(((x - 0.230) ** 2) / 0.00130 + ((y - 0.240) ** 2) / 0.00090))
    # o ARCO DA CÚPULA: o brilho que CURVA na dome (segue a curvatura)
    dome_arc = np.exp(-((r - 0.315) ** 2) / 0.0105) * \
        np.exp(-((theta - (np.pi * 0.5 + 2.75)) ** 2) / 0.55)
    # a linha húmada inferior (o menisco da lágrima)
    wet = np.exp(-((y - 0.300) ** 2) / 0.00042) * \
        np.exp(-((x - 0.02) ** 2) / 0.150) * np.clip((0.34 - r) / 0.2, 0.0, 1.0)

    white = np.array([1.00, 1.00, 1.00])
    cyan = np.array([0.78, 0.93, 1.00])
    warm = np.array([1.00, 0.90, 0.72])

    col = (white[None, None, :] * (key_soft * 0.55 + key_hard * 1.05)[..., None]
           + np.array([0.36, 0.50, 0.84])[None, None, :] * (env * 0.20)[..., None]
           + warm[None, None, :] * (c2 * 0.40)[..., None]
           + np.array([0.40, 0.58, 0.92])[None, None, :] * (dome_arc * 0.30)[..., None]
           + cyan[None, None, :] * (wet * 0.55)[..., None])
    alpha = np.clip(key_soft * 0.8 + key_hard * 1.35 + env * 0.30 + c2 * 0.5 +
                    dome_arc * 0.38 + wet * 0.65, 0.0, 1.0)
    # os reflexos vivem na ZONA DO OLHO (r < 0.5) — fora disso nada
    alpha *= np.clip((0.52 - r) / 0.06, 0.0, 1.0)

    out[..., :3] = (np.clip(col, 0.0, 1.0) * 255).astype(np.uint8)
    out[..., 3] = (alpha * 255).astype(np.uint8)
    return out


# ---------------------------------------------------------------------------
# A PÁLPEBRA (o piscar) — a curva da amêndoa; a de baixo é a MESMA
# espelhada no runtime (graphicsLayer scaleY -1)
# ---------------------------------------------------------------------------
def render_lid() -> np.ndarray:
    n = SIZE
    half = n // 2          # 512×1024: a pálpebra SUPERIOR (âncora no topo)
    ys, xs = np.mgrid[0:half, 0:n].astype(np.float64)
    x = (xs - (n - 1) / 2.0) / (n / 2.0)
    y = (ys - (half - 1) / 2.0) / (half / 2.0)   # [-1,1] na METADE

    # a CURVA da amêndoa: a borda da pálpebra desce ao centro (o arco)
    curve = 0.34 * (1.0 - 0.62 * x * x) - 0.10
    d = y - curve
    # o couro: TUDO acima da curva é a pálpebra — com o GRADIENTE vertical
    # (a crítica da 2.ª ronda: «large dead black zones» — o couro reflete
    # o ambiente azulado e ilumina-se PERTO da borda, o bulbo da pálpebra)
    skin = np.clip(-d / 0.06, 0.0, 1.0)
    skin_shade = np.clip(0.35 + 0.65 * np.clip((-d + 0.06) / 0.22, 0.0, 1.0),
                         0.0, 1.0)
    # a PENUMBRA LARGA (a crítica: «shadow is too hard — no soft penumbra»):
    # a sombra que a pálpebra PROJETA no globo — começa NA borda e morre
    # suave ~0.16 abaixo (a profundidade real da cavidade)
    penumbra = np.exp(-(d * d) / 0.0075)
    cast = np.exp(-((np.clip(d, 0.0, None) - 0.055) ** 2) / 0.016) * 0.55
    # o RIM-LIGHT frio na própria borda (o reflexo do ambiente)
    rim = np.exp(-((d - 0.040) ** 2) / 0.00040) * np.clip(1.0 - abs(x) * 0.7, 0, 1)

    col = np.zeros((half, n, 3))
    col += np.array([0.026, 0.033, 0.058])[None, None, :] * skin_shade[..., None]
    col += np.array([0.30, 0.52, 0.95])[None, None, :] * (rim * 0.60)[..., None]
    col = np.clip(col, 0.0, 1.0)
    # o alpha: o couro opaco + a PENUMBRA + a SOMBRA PROJETADA (a sombra é
    # ESCURA translúcida — o azul-negro do couro ESCURECE o globo por
    # baixo: é isto que faz a pálpebra ler-se como PÁLPEBRA e não recorte)
    alpha = np.clip(skin + penumbra * 0.72 + cast * 0.85 + rim * 0.32, 0.0, 1.0)

    out = np.zeros((half, n, 4), dtype=np.uint8)
    out[..., :3] = (col * 255).astype(np.uint8)
    out[..., 3] = (alpha * 255).astype(np.uint8)
    return out


# ---------------------------------------------------------------------------
# O FUNDO — o espaço, as estrelas, o véu e o ANEL DIAGONAL QUENTE
# ---------------------------------------------------------------------------
def render_bg() -> np.ndarray:
    n = SIZE
    x, y, r, theta = coords(n)
    rng = np.random.default_rng(20261129)

    out = np.zeros((n, n, 4), dtype=np.uint8)
    # o espaço: QUASE preto (a crítica: «push contrast — no near-black
    # blacks»; o fundo desce ao preto REAL nos cantos)
    space = np.array([0.008, 0.010, 0.016])
    grad = 1.0 + 0.34 * np.exp(-r * r / 1.9)
    col = space[None, None, :] * grad[..., None]

    # as estrelas frias (raras, pequenas — o fundo NÃO compete com o olho)
    density = np.clip((r - 0.60) / 1.0, 0.0, 1.0)
    sf = rng.random((n, n))
    stars = (sf > 0.99966) & (density > 0.30)
    glow = rng.random((n, n))
    col[stars] += np.array([0.42, 0.55, 0.86]) * (0.15 + 0.65 * glow[stars])[..., None]

    # ---- A ÓRBITA DO OLHO (a crítica: «the eye floats in a smear» — o
    # olho senta-se numa CASA): a cavidade amendoada, o vermelhão
    # subsuperficial NOS CANTOS (a carúncula — o vivo do órgão) e as
    # linhas molhadas das pálpebras
    lid_top = -0.70 * (1.05 - 0.42 * x * x) + 0.02
    lid_bot = 0.66 * (1.05 - 0.48 * x * x) - 0.02
    # a cavidade: escurece FORA da amêndoa (o olho é a coisa ILUMINADA)
    almond_soft = np.clip((y - lid_top) / 0.045, 0.0, 1.0) * \
        np.clip((lid_bot - y) / 0.045, 0.0, 1.0) * \
        np.clip((0.95 - np.abs(x)) / 0.08, 0.0, 1.0)
    col *= (0.40 + 0.60 * np.clip(almond_soft, 0.0, 1.0))[..., None]
    # o vermelhão subsuperficial nos cantos (a carúncula — MUITO contido)
    corner_l = np.exp(-(((x + 0.86) ** 2) / 0.006 + (y + 0.06) ** 2 / 0.010))
    corner_r = np.exp(-(((x - 0.88) ** 2) / 0.005 + (y - 0.10) ** 2 / 0.008))
    col += np.array([0.36, 0.10, 0.12])[None, None, :] * \
        (0.38 * corner_l + 0.30 * corner_r)[..., None]
    # a linha húmada da pálpebra inferior (o reflexo da íris na esclera)
    wet_line = np.exp(-((y - (lid_bot - 0.045)) ** 2) / 0.00035) * \
        np.clip(1.0 - np.abs(x) ** 2.6, 0.0, 1.0)
    col += np.array([0.24, 0.40, 0.78])[None, None, :] * \
        (wet_line * 0.55)[..., None]
    # o rim frio da pálpebra superior (a borda da sombra)
    rim_top = np.exp(-((y - (lid_top + 0.03)) ** 2) / 0.00030) * \
        np.clip(1.0 - np.abs(x) ** 2.0, 0.0, 1.0)
    col += np.array([0.20, 0.34, 0.70])[None, None, :] * (rim_top * 0.30)[..., None]

    # O ANEL DIAGONAL QUENTE (preservado da identidade 1.1.0 — a crítica:
    # «too nebulous»): a banda ganha a BORDA DEFINIDA (a linha interna
    # NÍTIDA do anel de acreção) e a DIREÇÃO (a luz vem de cima-esq)
    ang = np.deg2rad(-25.0)
    u = x * np.cos(ang) + y * np.sin(ang)
    v = -x * np.sin(ang) + y * np.cos(ang)
    ring_core = np.exp(-((np.abs(u) - 0.90) ** 2) / 0.0060)
    ring_halo = np.exp(-((np.abs(u) - 0.90) ** 2) / 0.075) * \
        np.exp(-(v * v) / 0.52)
    warm = np.array([1.00, 0.84, 0.52])
    col += warm[None, None, :] * (ring_core * 0.42 * np.exp(-(v * v) / 0.42))[..., None]
    col += warm[None, None, :] * (ring_halo * 0.16)[..., None]

    # o VÉU violeta (a assinatura — MUITO contido, nos cantos opostos)
    veil1 = np.exp(-((theta - 2.30) ** 2) / 0.50) * np.exp(-((r - 1.28) ** 2) / 0.38)
    veil2 = np.exp(-((theta + 0.85) ** 2) / 0.70) * np.exp(-((r - 1.36) ** 2) / 0.28)
    col += np.array([0.34, 0.18, 0.60])[None, None, :] * \
        (0.14 * veil1 + 0.10 * veil2)[..., None]

    # a VINHETA DURA (os cantos morrem no PRETO — «disciplined extremes»)
    vig = np.clip(1.0 - np.clip((r - 0.80) / 0.80, 0.0, 1.0) * 0.80, 0.0, 1.0)
    col *= vig[..., None]

    out[..., :3] = (np.clip(col, 0.0, 1.0) * 255).astype(np.uint8)
    out[..., 3] = 255
    return out


# ---------------------------------------------------------------------------
# O COMPOSTO ESTÁTICO (o modo de movimento reduzido: UM asset, zero loop)
# ---------------------------------------------------------------------------
def composite(layers) -> np.ndarray:
    """a composição alfa sobre fundo opaco (src-over), em float."""
    base = layers[0].astype(np.float64) / 255.0
    for lay in layers[1:]:
        l = lay.astype(np.float64) / 255.0
        a = l[..., 3:4]
        base = l[..., :3] * a + base[..., :3] * (1.0 - a)
    out = np.zeros(base.shape[:2] + (4,), dtype=np.uint8)
    out[..., :3] = (np.clip(base, 0.0, 1.0) * 255).astype(np.uint8)
    out[..., 3] = 255
    return out


def radial_profile(rgba: np.ndarray, label: str) -> None:
    """o perfil radial do composto (a lâmina → o fosso → a pupila: a
    assinatura lê-se DOS DOIS lados — a mesma prova da 1.1.0)."""
    n = rgba.shape[0]
    c = (n - 1) / 2.0
    lum = (rgba[..., 0] * 0.30 + rgba[..., 1] * 0.59 + rgba[..., 2] * 0.11) / 255.0
    rr = np.linspace(0.05, 0.45, 25)
    prof = []
    for rad in rr:
        ring = []
        for a in np.linspace(0, 2 * np.pi, 72, endpoint=False):
            px, py = int(c + rad * n / 2), int(c + np.sin(a) * rad * n / 2)
            ring.append(lum[py, px])
        prof.append(np.mean(ring))
    peak = max(prof)
    idx = prof.index(peak)
    pup = prof[-1]
    moat = min(prof[idx:])
    print(f"  perfil {label}: anel@r={rr[idx]:.3f} lum={peak:.3f} · "
          f"fosso={moat:.3f} · pupila={pup:.3f} "
          f"{'OK (lâmina>2×fosso)' if peak > 2.0 * max(moat, 0.01) else 'FRACO!'}")


def main() -> None:
    print("illusion_eye_hub_gen — as camadas do OLHO ANIMADO do hub (1.2.0)")
    bg = render_bg()
    iris = render_iris()
    pupil = render_pupil()
    stream_a = render_streams(0.16, 0.36, 7, seed=41, intensity=0.92,
                               spark=1.0, swirl_k=2.6)
    stream_b = render_streams(0.30, 0.64, 9, seed=77, intensity=0.62,
                              spark=0.7, swirl_k=3.4)
    stream_c = render_streams(0.55, 1.05, 11, seed=13, intensity=0.34,
                              spark=0.45, swirl_k=4.2)
    specular = render_specular()
    lid = render_lid()

    static = composite([bg, stream_c, stream_b, iris, stream_a, pupil, specular])

    for arr, name in [
        (bg, "hub_eye_bg.png"),
        (iris, "hub_eye_iris.png"),
        (pupil, "hub_eye_pupil.png"),
        (stream_a, "hub_eye_stream_a.png"),
        (stream_b, "hub_eye_stream_b.png"),
        (stream_c, "hub_eye_stream_c.png"),
        (specular, "hub_eye_specular.png"),
        (lid, "hub_eye_lid.png"),
        (static, "hub_eye_static.png"),
    ]:
        path = save(arr, name)
        kb = os.path.getsize(path) / 1024.0
        print(f"  {name:24s} {kb:7.1f} KB")
        coverage(arr, name)

    radial_profile(static, "hub_eye_static")

    # a pré-visualização de validação (docs/ — a cultura da casa: o PNG é
    # a prova da direção de arte; o VLM critica DEPOIS com esta imagem).
    # A pálpebra no preview: a de cima + a MESMA espelhada em baixo (como
    # o runtime desenha o piscar)
    blink = np.zeros((SIZE, SIZE, 4), dtype=np.uint8)
    blink[:SIZE // 2] = lid
    blink[SIZE // 2:] = lid[::-1]
    pv = np.zeros((SIZE, SIZE * 2, 4), dtype=np.uint8)
    pv[:, :SIZE] = static
    pv[:, SIZE:] = composite([bg, stream_c, stream_b, iris, stream_a,
                              pupil, specular, blink])
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    pv_path = os.path.join(ROOT, "docs", "olho-hub-1.2.0-preview.png")
    Image.fromarray(pv).save(pv_path, "PNG", optimize=True)
    print(f"  preview: {pv_path} (esq: aberto · dir: com a pálpebra)")
    print("OK — as camadas do olho estão assadas (o runtime só transforma)")


if __name__ == "__main__":
    main()
