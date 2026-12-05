#!/usr/bin/env python3
"""1.2.1 — CHECK ESTRUTURAL DO MODELO DE MEDIDA DO OVERLAY + HUB.

1.2.10 (FASE 3.2): o hub do mockup do dono — barra lateral com os 4
itens (Projetos/Instalar/Definições/Ajuda), pesquisa da lista e rodapé
de versão; o fundo animado SAI (EyeBackground proibido no HubPortal).

O dono viu a 1.2.0 FALHAR no C33 real (o Inspector solto no centro, a
viewport em fatia, faixas pretas, a hierarquia escura) e o briefing 1.2.1
traz o LAYOUT ALVO em números. O CI não tem instrumentação Android (o
Compose nunca correu num ecrã — a limitação declarada do RELATORIO-1.2.0
§7); aferimos a ESTRUTURA pelo fonte (a MESMA cultura do jni_parity.py e
do projects_ui_check.py: asserts determinísticos sobre o código que a
suíte host não consegue instanciar). A verificação VISUAL (screenshots
reais do dispositivo) é do dono — o RELATORIO-1.2.1.md §5 declara o que
está e o que NÃO está verificado.

O CONTRATO (o briefing do dono, item a item):

  A JANELA DO OVERLAY:
    A1. o tema NÃO-flutuante translúcido (styles.xml) — o
        usePlatformDefaultWidth=false da casa Compose;
    A2. decorFitsSystemWindows(false) (API 30+, flags LAYOUT_* pré-30);
    A3. MATCH_PARENT no setLayout + SEM dim-behind;
    A4. cutout shortEdges (values-v27) — sem as faixas pretas laterais;
    A5. os insets aplicados UMA vez (UM windowInsetsPadding(safeDrawing)
        no EditorOverlay.kt — o double-inset da 1.2.0 é o «solto»).

  O MODELO DE MEDIDA (EditorMeasure — os números do briefing):
    B1. Hierarquia ~20% do corpo, piso 160dp;
    B2. Inspector ~24% do corpo, teto 280dp;
    B3. viewport NUNCA < 50% da largura (VIEWPORT_MIN_PCT = 0.50f);
    B4. o fallback em GAVETAS quando o dock não cabe;
    B5. NENHUM scrim por cima da viewport (o token scrim da 1.2.0
        RETIRADO do layout; o toque na zona 3D é da engine).

  A CADEIA DE MEDIDA (a instrumentação de runtime):
    C1. o rect ENVIADO logado (OverlayDiag.viewportSent no publisher);
    C2. o ECO logado (OverlayDiag.viewportEcho);
    C3. o rect USADO pela engine logado («viewport USADO» no main.cpp —
        o pós-clamp da fonte única);
    C4. a janela + insets logados (OverlayDiag no OverlayHost e na raiz).

  O HUB (porta de entrada) — 1.2.10 (FASE 3.2): o hub do mockup do dono —
    barra lateral (Projetos/Instalar/Definições/Ajuda) com a regra de
    largura sideRailW/sideRailWCompact, pesquisa da lista, rodapé de
    versão e o INVERSO do olho: o fundo animado SAI (EyeBackground
    proibido no HubPortal — «Sem fundo animado»).
"""
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
HOST = ROOT / "app/src/main/java/vv/goni/editor/OverlayHost.kt"
DIAG = ROOT / "app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt"
OVER = ROOT / "app/src/main/java/vv/goni/editor/EditorOverlay.kt"
THEME = ROOT / "app/src/main/java/vv/goni/editor/IllusionTheme.kt"
ACT = ROOT / "app/src/main/java/vv/goni/ProjectManagerActivity.kt"
PORTAL = ROOT / "app/src/main/java/vv/goni/hub/HubPortal.kt"
MAIN = ROOT / "app/src/main/cpp/platform/main.cpp"
STYLES = ROOT / "app/src/main/res/values/styles.xml"
STYLES27 = ROOT / "app/src/main/res/values-v27/styles.xml"


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return src


def fail(msg):
    print(f"  FALHOU  {msg}")
    return 1


def main():
    bad = 0
    host = strip_comments(HOST.read_text(encoding="utf-8"))
    over = strip_comments(OVER.read_text(encoding="utf-8"))
    diag = strip_comments(DIAG.read_text(encoding="utf-8"))
    theme = strip_comments(THEME.read_text(encoding="utf-8"))
    act_src = ACT.read_text(encoding="utf-8")
    act = strip_comments(act_src)
    portal = strip_comments(PORTAL.read_text(encoding="utf-8"))
    main_cpp = strip_comments(MAIN.read_text(encoding="utf-8"))
    styles = STYLES.read_text(encoding="utf-8")
    styles27 = STYLES27.read_text(encoding="utf-8")

    # ---- A: a janela do overlay ------------------------------------------
    a = 0
    if "R.style.Illusion_EditorOverlay" not in host:
        a += fail("A1: o Dialog não usa o tema NÃO-flutuante (styles.xml)")
    if "setDecorFitsSystemWindows(false)" not in host:
        a += fail("A2: falta o decorFitsSystemWindows(false) (o decor não consome insets)")
    if "SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN" not in host:
        a += fail("A2: faltam as flags LAYOUT_* do pré-30")
    if host.count("ViewGroup.LayoutParams.MATCH_PARENT") < 2:
        a += fail("A3: o setLayout não é MATCH_PARENT x2")
    if "FLAG_DIM_BEHIND" not in host:
        a += fail("A3: o dim-behind não é limpo")
    if "windowIsFloating\">false" not in styles.replace(" ", "") and \
            "windowIsFloating\">false" not in styles:
        # o XML tem espaços próprios; afere pelo par nome+valor
        if not re.search(r"windowIsFloating['\"]?>\s*false", styles):
            a += fail("A1: styles.xml sem windowIsFloating=false")
    if "windowBackground" not in styles or "transparent" not in styles:
        a += fail("A1: styles.xml sem o fundo transparente")
    if "shortEdges" not in styles27:
        a += fail("A4: values-v27 sem o cutout shortEdges")
    n_insets = len(re.findall(r"windowInsetsPadding\(WindowInsets\.safeDrawing\)", over))
    if n_insets != 1:
        a += fail(f"A5: windowInsetsPadding(safeDrawing) aparece {n_insets}× no "
                  "EditorOverlay.kt — os insets são aplicados UMA vez, na raiz")
    if a == 0:
        print("OK  A janela: tema não-flutuante · decor sem insets · MATCH_PARENT "
              "· cutout shortEdges · insets UMA vez")

    # ---- B: o modelo de medida -------------------------------------------
    b = 0
    for frag, what in [
        ("HIER_PCT = 0.20f", "a Hierarquia ~20% do corpo"),
        ("HIER_MIN = 160f", "o piso 160dp da Hierarquia"),
        ("INSP_PCT = 0.24f", "o Inspector ~24% do corpo"),
        ("INSP_MAX = 280f", "o teto 280dp do Inspector"),
        ("VIEWPORT_MIN_PCT = 0.50f", "a viewport nunca < 50% da largura"),
    ]:
        if frag not in over:
            b += fail(f"B: falta {what} ({frag})")
    if "dockFits" not in over:
        b += fail("B4: falta o teste do dock (dockFits)")
    if "!wide && layout.hierarchyOpen" not in over:
        b += fail("B4: falta o fallback em GAVETAS da Hierarquia")
    if "!wide && layout.inspectorOpen" not in over:
        b += fail("B4: falta o fallback em GAVETAS do Inspector")
    if re.search(r"IllusionTokens\.scrim", over):
        b += fail("B5: o scrim da 1.2.0 continua no EditorOverlay.kt — "
                  "NENHUM scrim por cima da viewport 3D")
    if b == 0:
        print("OK  B o modelo: hier 20%/160dp · insp 24%/280dp · viewport ≥50% "
              "· gavetas quando não cabe · zero scrim na viewport")

    # ---- C: a cadeia de medida -------------------------------------------
    c = 0
    if "OverlayDiag.viewportSent" not in over:
        c += fail("C1: o rect ENVIADO não é logado (viewportSent)")
    if "OverlayDiag.viewportEcho" not in over:
        c += fail("C2: o ECO não é logado (viewportEcho)")
    if "OverlayDiag.viewportOrigin" not in over:
        c += fail("C2: a ORIGEM do rect não é logada (viewportOrigin)")
    if "OverlayDiag.composeInsets" not in over:
        c += fail("C4: os insets da raiz não são logados (composeInsets)")
    if "OverlayDiag.windowFrame" not in host:
        c += fail("C4: a janela REAL não é logada (windowFrame no OverlayHost)")
    if "ILLUSION/OVERLAY" not in diag:
        c += fail("C: o OverlayDiagnostics.kt sem a TAG do logcat")
    if "viewport USADO" not in main_cpp:
        c += fail("C3: o rect USADO (pós-clamp) não é logado no main.cpp")
    if "viewport-enviado" not in diag or "viewport-eco" not in diag:
        c += fail("C: as famílias de log enviada/eco ausentes no OverlayDiagnostics")
    if c == 0:
        print("OK  C a cadeia: janela+insets+origem+enviado+eco+usado — "
              "tudo no logcat (ILLUSION/OVERLAY)")

    # ---- D: o Hub, fora do editor ---------------------------------------
    # 1.2.10 (FASE 3.2): o hub do mockup do dono — a barra lateral com a
    # regra de largura (sideRailW/sideRailWCompact < 640dp compacta), os 4
    # itens (Projetos/Instalar/Definições/Ajuda), a pesquisa da lista e o
    # rodapé de versão; o fundo animado SAI — o EyeBackground é PROIBIDO
    # no HubPortal (um regresso é vermelho: «Sem fundo animado»).
    d = 0
    for frag, label in [
        ("IllusionDims.sideRailW", "a barra lateral larga do hub"),
        ("IllusionDims.sideRailWCompact", "a barra lateral compacta (só ícones)"),
        ("640.dp", "a regra de largura da barra lateral (< 640dp compacta)"),
        ("BoxWithConstraints", "a largura disponível medida (BoxWithConstraints)"),
        ("Pesquisar", "a pesquisa da lista de projetos"),
        ("VERSION_NAME", "o rodapé com a versão da app"),
    ]:
        if frag not in portal:
            d += fail(f"D: falta {label}")
    for item in ("Projetos", "Instalar", "Definições", "Ajuda"):
        if f'"{item}"' not in portal:
            d += fail(f"D: falta o item «{item}» na barra lateral")
    if "EyeBackground(" in portal:
        d += fail("D: o EyeBackground voltou ao HubPortal — o hub 1.2.10 é "
                  "SEM fundo animado (o mockup do dono)")
    if "LazyColumn(Modifier.weight(1f, fill = false)" not in act:
        d += fail("D: falta uma lista com scroll e altura limitada pelo painel")
    for tok in ("hubScrimSolid", "hubScrimFade", "hubScrimClear", "hubEyeBack"):
        if tok not in theme:
            d += fail(f"D: falta o token {tok} no tema")
    if d == 0:
        print("OK  D o hub: barra lateral (Projetos/Instalar/Definições/Ajuda) · "
              "pesquisa · rodapé de versão · SEM fundo animado · lista com scroll próprio")

    total = a + b + c + d
    if total:
        print(f"overlay_layout_check: {total} problema(s) — o layout divergiu do contrato")
        sys.exit(1)
    print("overlay_layout_check: OK — contrato estrutural do overlay e Hub")


if __name__ == "__main__":
    main()
