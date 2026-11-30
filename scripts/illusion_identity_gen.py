#!/usr/bin/env python3
"""illusion_identity_gen.py — A IDENTIDADE ILLUSION 1.1.0 (a Stage 1.1 §2).

O pedido do dono: «um olho humano REALISTA integrado num buraco negro» —
NÃO o olho isolado da 1.0.0 (rejeitado). A INTEGRAÇÃO é a tese: as FIBRAS
DA ÍRIS são as CORRENTES DE ACRECIM — a matéria espirala PARA DENTRO do
horizonte de eventos que é a pupila. A composição (por pixel, numpy):

  · O OLHO É O BURACO NEGRO: a PUPILA é o horizonte (preto absoluto)
    com o ANEL DE FÓTONS nítido à volta; a ÍRIS safira tem as fibras em
    ESPIRAL (o fluxo de acreção a cair no horizonte — o quente
    branco-dourado perto da pupila, o safira profundo fora), zona
    criptal, anel límbico e reflexos violeta;
  · O DISCO EXTERNO: o anel elíptico (~68°) que ATRAVESSA a cena — a
    face de TRÁS some atrás da pálpebra superior e volta como o ARCO DA
    LENTE por cima (a luz dobrada — Gargantua); a face da FRENTE passa
    À FRENTE da pálpebra inferior (a oclusão REAL). O DOPPLER é
    PRONUNCIADO: o lado que se aproxima é branco-quente BRILHANTE, o
    lado que se afasta é vermelho-violeta APAGADO;
  · O OLHO VIVO: esclera húmida com o especular da pálpebra inferior, o
    rim-light QUENTE do lado brilhante do disco, sombras das pálpebras;
  · O ESPAÇO: quase preto (nada de nevoeiro cinzento), estrelas
    discretas, o véu violeta contido;
  · O PÓS: vinheta dura ao grafite, grão fino.

A física é uma INTERPRETAÇÃO artística honesta (doppler ~2× para leitura
mobile; o disco de verdade não tem estrias tão marcadas) — o alvo é
«premium, cinemático, científico», não uma simulação. AVALIADO pelo
critério de direção de arte (a 1.ª versão foi RECUSADA: sem doppler
legível, sem anel de fótons visível, dois elementos colados — esta é a
RECONSTRUÇÃO com a integração como tese).

Saída: PNG RGBA 1024² (a fonte) + 512² + 256² (drawable-nodpi). O asset
é ESTÁTICO (o contrato de performance do ROADMAP Etapa 2 §3: zero
trabalho GPU em runtime — carregado assíncrono, sem animação contínua).
"""
import numpy as np
import struct
import zlib
import sys
import os


def write_png(path: str, rgba: np.ndarray) -> None:
    """PNG RGBA mínimo (sem dependências)."""
    h, w = rgba.shape[:2]
    raw = b"".join(b"\x00" + rgba[y].tobytes() for y in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def spiral_fibers(theta, rn, seed=11,
                  harmonics=(10, 17, 26, 38, 55, 71, 92)):
    """As fibras da íris EM ESPIRAL: ângulo + k·swirl(rn) — o
    enrolamento APERTA para dentro (as fibras correm quase radiais junto
    à pupila e espiralam à solta fora; o fluxo de acreção real). O desvio
    por harmónico desalinha os raios vizinhos — a turbulência orgânica,
    não um pente radial."""
    rng = np.random.default_rng(seed)
    acc = np.zeros(theta.shape, dtype=np.float64)
    # o swirl decai com rn: 2.2 fora (espiral aberta) → 0.25 dentro
    swirl_r = 0.25 + 2.0 * np.clip(rn, 0.0, 1.0) ** 1.4
    for i, k in enumerate(harmonics):
        phase = rng.uniform(0, 2 * np.pi)
        jitter = 0.8 + 0.4 * rng.uniform()
        acc += np.sin(k * (theta + jitter * swirl_r * rn) + phase) / (1.0 + i * 0.55)
    return np.clip(acc * 0.33 + 0.5, 0.0, 1.0)


def render(size: int = 1024, seed: int = 20261128) -> np.ndarray:
    rng = np.random.default_rng(seed)
    N = size
    cx = cy = N / 2.0
    ys, xs = np.mgrid[0:N, 0:N].astype(np.float64)
    x = (xs - cx) / (N / 2.0)
    y = (ys - cy) / (N / 2.0)          # y PARA BAIXO (tela)
    r = np.sqrt(x * x + y * y)
    theta = np.arctan2(y, x)

    out = np.zeros((N, N, 4), dtype=np.uint8)
    img = np.zeros((N, N, 3), dtype=np.float64)

    # =====================================================================
    # 1. O ESPAÇO — quase preto, SEM nevoeiro: o contraste é o luxo
    # =====================================================================
    space = np.array([0.014, 0.015, 0.021])
    grad = 1.0 + 0.22 * np.exp(-r * r / 1.6)
    img += space[None, None, :] * grad[..., None]

    # estrelas: raras, frias, só longe do centro
    density = np.clip((r - 0.62) / 1.0, 0.0, 1.0)
    star_field = rng.random((N, N))
    stars = (star_field > 0.99976) & (density > 0.30)
    star_glow = rng.random((N, N))
    img[stars] += np.array([0.50, 0.62, 0.88]) * (0.2 + 0.7 * star_glow[stars])[..., None]

    # o véu violeta (a assinatura): MUITO contido, nos cantos opostos
    veil1 = np.exp(-((theta - 2.30) ** 2) / 0.50) * np.exp(-((r - 1.22) ** 2) / 0.38)
    veil2 = np.exp(-((theta + 0.85) ** 2) / 0.70) * np.exp(-((r - 1.30) ** 2) / 0.28)
    violet = np.array([0.38, 0.20, 0.64])
    img += violet[None, None, :] * (0.22 * veil1 + 0.15 * veil2)[..., None]

    # =====================================================================
    # 2. A GEOMETRIA DO OLHO (a amêndoa mais FECHADA — o canto de cima
    #    da 1.ª versão lia-se como uma tira solta)
    # =====================================================================
    lid_top = -0.66 * (1.04 - 0.40 * x * x) + 0.02
    lid_bot = 0.62 * (1.04 - 0.46 * x * x) - 0.02
    eye_open = (y > lid_top) & (y < lid_bot) & (np.abs(x) < 0.92)
    eye_soft = (np.clip((y - lid_top) / 0.022, 0.0, 1.0)
                * np.clip((lid_bot - y) / 0.022, 0.0, 1.0)
                * np.clip((0.92 - np.abs(x)) / 0.04, 0.0, 1.0)) ** 0.9

    pupil_r = 0.150       # a pupila: o horizonte de eventos (MAIOR — lê-se)
    iris_r = 0.435        # a íris: o disco interior (a acreção)
    in_iris = r < iris_r * (1.0 + 0.012 * np.cos(2 * theta))
    in_pupil = r < pupil_r * (1.0 + 0.03 * np.cos(theta + 0.6))

    # =====================================================================
    # 3. A ÍRIS-ACRECIM: as fibras ESPIRALAM para dentro; o interior é
    #    QUENTE (branco-dourado — a matéria a aquecer ao cair) e derrete
    #    no safira profundo; o doppler da cena também aqui (esq. brilha)
    # =====================================================================
    rn_i = np.clip(r / iris_r, 0.0, 1.0)
    fibers = spiral_fibers(theta, rn_i)
    # o gradiente da acreção: quente dentro → safira fora
    hot = np.array([0.99, 0.93, 0.78])            # branco-dourado
    sapph_mid = np.array([0.10, 0.30, 0.72])      # safira
    sapph_deep = np.array([0.020, 0.070, 0.240])  # azul profundo
    t_i = np.clip((rn_i - pupil_r / iris_r) /
                  (1.0 - pupil_r / iris_r), 0.0, 1.0)
    # o hot começa DEPOIS DO FOSSO (a esfera de fótons separa o horizonte
    # da acreção — a lâmina lê-se como ASSINATURA, não como glow da íris)
    moat = np.clip((t_i - 0.115) / 0.16, 0.0, 1.0)      # 0 no fosso → 1
    # o hot morre RÁPIDO ao sair do fosso (a acreção aquece na borda)
    hot_w = np.exp(-np.clip(t_i - 0.115, 0.0, 1.0) * 4.2) * moat
    iris_col = (sapph_deep[None, None, :] * ((1 - t_i) ** 1.6)[..., None]
                + sapph_mid[None, None, :] * (2.6 * t_i * (1 - t_i))[..., None]
                + np.array([0.24, 0.46, 0.86])[None, None, :]
                * (t_i ** 1.8)[..., None])
    iris_col += (hot[None, None, :] - iris_col) * hot_w[..., None]
    # as fibras modulam (as correntes: claras/escuras em espiral)
    fib_amt = 0.34 * np.clip(1.0 - np.abs(rn_i - 0.55) * 1.3, 0.15, 1.0)
    iris_col *= (1.0 - fib_amt * (0.5 - fibers))[..., None]
    # a banda QUENTE das fibras: as correntes que caem ganham o dourado
    iris_col += np.array([0.98, 0.86, 0.55])[None, None, :] * (
        hot_w * fib_amt * np.clip(fibers - 0.45, 0.0, 1.0) * 1.3)[..., None]
    # O VAZIO: o anel escuro entre a lâmina de fótons e a acreção (a
    # esfera de fótons separa o horizonte do disco — SEM isto a lâmina
    # lê-se como glow da íris; o crítico tem razão há 2 voltas)
    void = np.exp(-((r - (pupil_r + 0.030)) ** 2) / 0.00042)
    iris_col *= (1.0 - 0.80 * void)[..., None]
    # zona criptal (o colarete escuro a ~55%)
    crypt = np.exp(-((rn_i - 0.56) ** 2) / 0.005) * (0.6 + 0.4 * fibers)
    iris_col *= (1.0 - 0.24 * crypt)[..., None]
    # anel LÍMBICO escuro (a moldura)
    limbal = np.exp(-((rn_i - 0.950) ** 2) / 0.0040)
    iris_col *= (1.0 - 0.80 * limbal)[..., None]
    # os reflexos violeta (a assinatura): 2 arcos frios
    arc1 = np.exp(-((theta - 0.85) ** 2) / 0.11) * np.exp(-((rn_i - 0.60) ** 2) / 0.030)
    arc2 = np.exp(-((theta - 0.85 - np.pi) ** 2) / 0.18) * np.exp(-((rn_i - 0.48) ** 2) / 0.042)
    iris_col += np.array([0.62, 0.42, 1.00])[None, None, :] * \
        (0.44 * arc1 + 0.30 * arc2)[..., None]
    # o DOPPLER na íris: o lado esquerdo (o disco brilhante) ganha o
    # brilho quente — a INTEGRAÇÃO (o disco ILUMINA a íris)
    dopp_side = np.clip(0.55 * np.cos(theta + np.pi), 0.0, 0.55)[..., None]
    iris_col += np.array([0.98, 0.87, 0.62])[None, None, :] * dopp_side
    iris_col = np.clip(iris_col, 0.0, 1.0)

    # =====================================================================
    # 4. A ESCLERA HÚMIDA — escura (o grafite manda), o especular da
    #    humidade na pálpebra inferior, o rim-light do disco
    # =====================================================================
    sclera = np.array([0.185, 0.21, 0.32])      # azul-negro (nada de cinza)
    sphere = 1.0 - 0.62 * (r ** 2.1)
    # o rim-light QUENTE do lado do doppler brilhante; o frio do outro
    rim_warm = np.exp(-((x + 0.55) ** 2 + (y - 0.06) ** 2) / 0.085)
    rim_cold = np.exp(-((x - 0.58) ** 2 + (y + 0.04) ** 2) / 0.12)
    scl = sclera[None, None, :] * sphere[..., None] * (0.52 + 0.34 * eye_soft)[..., None]
    scl = scl + np.array([1.00, 0.80, 0.46])[None, None, :] * (0.34 * rim_warm)[..., None]
    scl = scl + np.array([0.38, 0.28, 0.60])[None, None, :] * (0.15 * rim_cold)[..., None]
    # o ESPECULAR DA HUMIDADE: o brilho húmido ao longo da pálpebra
    # inferior (a linha molhada do olho real)
    wet = np.exp(-((y - (lid_bot - 0.035)) ** 2) / 0.00035) * \
        np.clip(1.0 - np.abs(x) ** 3.6, 0.0, 1.0)
    # a margem inferior À ESQUERDA (a silhueta a 256: o lado esquerdo da
    # amêndoa não pode morrer antes do tempo — o rim do disco aquece-a)
    lid_line_l = np.exp(-((y - lid_bot) ** 2) / 0.00055) * \
        np.clip(-x * 1.6, 0.0, 1.0)
    scl += np.array([0.80, 0.62, 0.42])[None, None, :] * (lid_line_l * 0.42)[..., None]
    scl += np.array([0.72, 0.82, 1.00])[None, None, :] * (wet * 1.00)[..., None]
    # o especular superior da córnea (a cúpula molhada acima da íris)
    cornea = np.exp(-(((x + 0.08) ** 2) / 0.055 + ((y + 0.30) ** 2) / 0.016))
    scl += np.array([0.30, 0.38, 0.58])[None, None, :] * (cornea * 0.30)[..., None]
    # veias quase subliminais
    veins = 0.012 * np.sin(11.0 * theta + 3.0 * np.sin(5.0 * r)) * (r > 0.50)
    scl *= (1.0 + veins[..., None])

    # =====================================================================
    # 5. A COMPOSIÇÃO DO OLHO (a pupila-furaco + o anel de fótons)
    # =====================================================================
    eye = scl.copy()
    m_iris = in_iris & ~in_pupil
    eye[m_iris] = iris_col[m_iris]
    eye[in_pupil] = np.array([0.001, 0.002, 0.004])   # o horizonte: PRETO
    # o ANEL DE FÓTONS em LÂMINA (a assinatura EHT: uma linha FINA e
    # brilhante — não um nevoeiro; a 2.ª versão era haze) + o respiro
    # largo secundário por fora (a corona ótica)
    photon = np.exp(-((r - pupil_r) ** 2) / 0.000190)      # a lâmina
    photon_glow = np.exp(-((r - pupil_r - 0.014) ** 2) / 0.00110)  # corona
    # o anel também tem doppler (a esquerda mais brilhante)
    beam = (0.60 + 0.40 * np.clip(np.cos(theta + np.pi) + 0.4, 0.0, 1.5))
    photon = np.minimum(1.0, photon * beam * 1.15)
    photon_glow *= beam
    photon_col = np.array([1.00, 0.95, 0.86])
    eye = eye * (1.0 - 0.35 * photon_glow[..., None]) + \
        photon_col[None, None, :] * 0.35 * photon_glow[..., None]
    eye = eye * (1.0 - 0.97 * photon[..., None]) + \
        photon_col[None, None, :] * 0.97 * photon[..., None]
    # suavização da borda da íris (com a aberração cromática subtil)
    iris_edge = np.exp(-((r - iris_r) ** 2) / 0.00035) * eye_open
    eye = eye * (1.0 - iris_edge[..., None] * 0.35) + \
        np.clip(iris_col, 0, 1) * iris_edge[..., None] * 0.35

    # o CATCHLIGHT (a vida): o reflexo frio da janela + o reflexo QUENTE
    # do disco por baixo à direita (a integração: o olho REFLETE o disco)
    cl_cx, cl_cy, cl_r = -0.150, -0.195, 0.062
    dc = np.sqrt((x - cl_cx) ** 2 + (y - cl_cy) ** 2)
    catch = np.clip(1.0 - dc / cl_r, 0.0, 1.0) ** 1.6
    catch = np.minimum(1.0, catch + 0.28 * np.clip(
        1.0 - dc / (cl_r * 2.0), 0.0, 1.0) ** 2.0)
    eye = eye * (1.0 - 0.92 * catch[..., None]) + \
        np.array([0.97, 0.99, 1.0])[None, None, :] * 0.92 * catch[..., None]
    dc2 = np.sqrt((x - 0.215) ** 2 + (y + 0.235) ** 2)
    catch2 = np.clip(1.0 - dc2 / 0.040, 0.0, 1.0) ** 2.0
    eye = eye * (1.0 - 0.30 * catch2[..., None]) + \
        np.array([0.92, 0.76, 0.50])[None, None, :] * 0.30 * catch2[..., None]

    # as pálpebras: sombra projetada DEFINIDA + o VINCO da pálpebra
    # superior (a linha da dobra da pele — a geometria que falta ao olho)
    lid_shade = np.exp(-((y - lid_top) ** 2) / 0.0060) * 0.70
    lid_shade += np.exp(-((y - lid_bot) ** 2) / 0.0045) * 0.46
    lid_shade *= np.clip(1.0 - np.abs(x) ** 2.1, 0.12, 1.0)
    eye *= (1.0 - lid_shade[..., None])
    # o vinco: uma linha escura ~0.09 acima da margem da pálpebra
    crease = np.exp(-((y - (lid_top - 0.085)) ** 2) / 0.00030)
    crease *= np.clip(1.0 - np.abs(x) ** 1.7, 0.0, 1.0)
    eye *= (1.0 - 0.55 * crease[..., None])
    # o vermelhão subsuperficial nos cantos (o sangue vivo da esclera)
    corner_red = np.clip(np.abs(x) ** 3.2 - 0.52, 0.0, 1.0) * eye_soft
    eye += np.array([0.30, 0.10, 0.09])[None, None, :] * (corner_red * 0.55)[..., None]

    # =====================================================================
    # 6. O DISCO EXTERNO — o anel que ATRAVESSA (a oclusão real):
    #    TRÁS some atrás do olho e volta como o ARCO DA LENTE por cima;
    #    FRENTE passa à frente da pálpebra inferior. DOPPLER PRONUNCIADO.
    # =====================================================================
    a_disk = 0.99
    b_disk = 0.335
    r_in = 0.585
    r_out = 1.00
    # a INCLINAÇÃO DO DISCO (-11°): o anel deixa de ser horizontal
    # centrado (o «colado» do crítico) — o plano gravita em ângulo
    tilt = -0.192  # rad
    ct, st = np.cos(tilt), np.sin(tilt)
    xd = x * ct + y * st
    yd = -x * st + y * ct + 0.055
    xe = xd / a_disk
    ye = yd / b_disk
    r_disk = np.sqrt(xe * xe + ye * ye)
    theta_d = np.arctan2(ye, xe)
    in_disk = (r_disk > r_in) & (r_disk < r_out)
    rn = np.clip((r_disk - r_in) / (r_out - r_in), 0.0, 1.0)

    # a TEMPERATURA: branco-quente interior → dourado → o exterior ROXO-
    # LARANJA apagado (a paleta da marca: o âmbar morre, entra o violeta)
    t_hot = np.array([1.00, 0.97, 0.90])
    t_mid = np.array([1.00, 0.78, 0.38])
    t_cool = np.array([0.52, 0.22, 0.30])       # laranja-violeta apagado
    disk_col = (t_hot[None, None, :] * ((1 - rn) ** 2.4)[..., None]
                + t_mid[None, None, :] * (4.0 * rn * (1 - rn))[..., None]
                + t_cool[None, None, :] * (rn ** 1.5)[..., None])

    # o DOPPLER EXTREMO (a leitura INSTANTÂNEA «um lado explode»): o lado
    # que se aproxima SOBRE-EXPOSTO branco-quente; o que se afosta morre
    # num vermelho PROFUNDO (o red shift relativístico)
    dopp = 1.0 + 2.30 * np.cos(theta_d + np.pi)
    dopp = np.clip(dopp, 0.012, 3.60)
    blue_shift = np.clip(0.70 * np.cos(theta_d + np.pi), 0.0, 1.0)[..., None]
    red_shift = np.clip(-0.88 * np.cos(theta_d + np.pi), 0.0, 1.0)[..., None]
    disk_col = disk_col * (0.28 + 0.72 * dopp[..., None])
    disk_col = disk_col * (1.0 - 0.38 * blue_shift) \
        + np.array([0.90, 0.95, 1.12])[None, None, :] * 0.38 * blue_shift
    # o vermelho: o lado que se afosta derrete no vermelho-violeta escuro
    deep_red = np.array([0.46, 0.10, 0.24])   # vermelho-VIOLETA (a paleta)
    disk_col = disk_col * (1.0 - 0.85 * red_shift) \
        + deep_red[None, None, :] * 0.85 * red_shift

    # as ESTRIAS orbitais (a turbulência esticada pela rotação)
    streaks = spiral_fibers(theta_d * 0.35 + 2.6, rn, seed=seed + 5,
                            harmonics=(8, 13, 21, 34))
    streaks = 0.30 + 0.70 * streaks
    streaks *= (0.50 + 0.50 * np.clip(1.0 - rn, 0.0, 1.0))
    disk_col *= (0.38 + 0.80 * streaks)[..., None]

    edge_in = np.clip((r_disk - r_in) / 0.040, 0.0, 1.0) ** 1.5
    edge_out = np.clip((r_out - r_disk) / 0.15, 0.0, 1.0) ** 1.25
    disk_mask = edge_in * edge_out * in_disk
    disk_gain = 1.35 * (1.0 - rn) ** 0.70 + 0.14
    # o HANDOFF: o bordo interior do disco derrete no SAFIRA da íris (as
    # correntes que saem da íris SÃO o disco — a continuidade)
    sapph_edge = np.exp(-rn * 9.0)
    disk_rgb = np.clip(disk_col * disk_gain[..., None], 0.0, 1.7)
    disk_rgb = disk_rgb * (1.0 - 0.42 * sapph_edge[..., None]) + \
        np.array([0.10, 0.30, 0.72])[None, None, :] * 0.42 * sapph_edge[..., None]
    violet_edge = np.exp(-((1.0 - rn) * 6.5) ** 2)
    disk_rgb += np.array([0.30, 0.18, 0.55])[None, None, :] * (violet_edge * 0.28)[..., None]

    # o ARCO DA LENTE por CIMA do olho (a luz de trás dobrada): AGORA
    # VISÍVEL — o semicírculo superior nítido, com doppler
    xl = x / 0.66
    yl = (y + 0.16) / 0.50
    r_lens = np.sqrt(xl * xl + yl * yl)
    arc = np.exp(-((r_lens - 1.04) ** 2) / 0.0055)
    arc = np.minimum(1.0, arc * 1.70)
    arc *= np.clip(-(y + 0.070) / 0.11, 0.0, 1.0)
    arc *= (0.45 + 0.65 * np.clip(np.cos(theta + np.pi) + 0.50, 0.0, 1.5))
    arc_col = np.array([0.99, 0.95, 1.02])

    # =====================================================================
    # 7. A COMPOSIÇÃO FINAL (a ordem = a oclusão):
    #    espaço → arco da lente → olho → disco da FRENTE → o disco de
    #    TRÁS só fora da amêndoa (o olho oculta) → pós
    # =====================================================================
    img = np.clip(img, 0.0, 1.7)
    # o arco (o olho desenha-se POR CIMA: as pontas fora da amêndoa ficam)
    img = img * (1.0 - 0.90 * arc[..., None]) + \
        arc_col[None, None, :] * 0.90 * arc[..., None]
    # o olho
    img = img * (1.0 - eye_soft[..., None] * 0.975) + \
        eye * eye_soft[..., None] * 0.975
    # o disco: a FRENTE/TRS pela LINHA DE MEIO DO PRÓPRIO DISCO (ye>0 é a
    # metade de cá — a física do anel inclinado; a costura horizontal no
    # ecrã da 3.ª versão lia-se como recorte colado) com a PLUMA na junção
    near = np.clip(ye / 0.10, 0.0, 1.0) ** 1.2         # 0 atrás → 1 à frente
    w_front = disk_mask * near
    img = img * (1.0 - w_front[..., None] * 0.96) + \
        disk_rgb * w_front[..., None] * 0.96
    w_back = disk_mask * (1.0 - near) * (1.0 - eye_soft)   # o olho OCULTA
    img = img * (1.0 - w_back[..., None] * 0.92) + \
        disk_rgb * w_back[..., None] * 0.92
    # a HALAÇÃO do lado que se aproxima (o bloom da sobre-exposição —
    # «blown-out white com bloom halation» do crítico): um véu branco
    # quente largo sobre o quadrante esquerdo do disco
    halo = np.exp(-((xd + 0.74) ** 2) / 0.16 - ((yd + 0.16) ** 2) / 0.10)
    halo *= np.clip(disk_mask, 0.0, 1.0) * near
    img += np.array([0.85, 0.88, 0.95])[None, None, :] * (halo * 0.30)[..., None]

    # =====================================================================
    # 8. O PÓS — vinheta DURA (o contraste é o luxo), grão fino
    # =====================================================================
    vig = 1.0 - 0.46 * np.clip(r ** 2.0 - 0.32, 0.0, 1.0)
    img *= vig[..., None]
    grain = (rng.random((N, N, 1)) - 0.5) * 0.010
    img = np.clip(img + grain, 0.0, 1.0)

    out[..., :3] = (img * 255.0 + 0.5).astype(np.uint8)
    out[..., 3] = 255
    return out


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(here)
    res = os.path.join(repo, "app/src/main/res/drawable-nodpi")
    os.makedirs(res, exist_ok=True)

    big = render(1024)
    write_png(os.path.join(res, "illusion_identity.png"), big)

    small = big.reshape(512, 2, 512, 2, 4).mean(axis=(1, 3)).astype(np.uint8)
    write_png(os.path.join(res, "illusion_identity_512.png"), small)

    tiny = big.reshape(256, 4, 256, 4, 4).mean(axis=(1, 3)).astype(np.uint8)
    write_png(os.path.join(res, "illusion_identity_256.png"), tiny)

    for f in ("illusion_identity.png", "illusion_identity_512.png",
              "illusion_identity_256.png"):
        p = os.path.join(res, f)
        print(f"{f}: {os.path.getsize(p)} bytes")


if __name__ == "__main__":
    main()
