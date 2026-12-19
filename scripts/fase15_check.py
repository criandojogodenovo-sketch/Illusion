#!/usr/bin/env python3
"""FASE 15 — CHECK ESTRUTURAL DAS CURAS DA AUDITORIA INDEPENDENTE.

A auditoria independente do redesign UX/UI (docs/AUDITORIA-REDESIGN-
FASE-15.md) confirmou 8 defeitos reais e corrigiu-os no Kotlin/Compose.
O CI não tem instrumentação Android (o Compose nunca correu num ecrã — a
limitação declarada de sempre); aferramos A ESTRUTURA pelo fonte (a MESMA
cultura do overlay_layout_check.py: asserts determinísticos sobre o
código que a suíte host não consegue instanciar). O COMPORTAMENTO do
lado da ENGINE está aflorado pelos testes BEHAVIORAIS de verdade:
tests/test_fase15_console.cpp (o elog REAL, o readTail REAL, a bridge
REAL — a fronteira da limpeza e o prefixo "X/GONI" provados em runtime).

O CONTRATO (cada cura da FASE 15, item a item):

  §3.1 O ESTADO INICIAL MOBILE:
    F1. o default da Hierarquia pela CLASSE (mutableStateOf(!phone)) — a
        viewport é o 1.º ecrã do telemóvel; a folha NÃO abre sozinha;
    F2. a classe calculada pelo MESMO corpo (EditorAdaptive.mode).

  §3.2 A MEDIDA PELA ÁREA ÚTIL:
    F3. os insets UMA vez (windowInsetsPadding 1×) e ANTES da medida;
    F4. o BoxWithConstraints DENTRO do contentor com o padding — o
        maxWidth/maxHeight são o CORPO ÚTIL (nunca a janela inteira);
        o val maxW só pode existir DEPOIS do padding aplicado.

  §3.3 A NAVEGAÇÃO INFERIOR:
    F5. os slots pela largura EFECTIVA da aba (IllusionDims.navTabW —
        64dp; o 56dp herdado prometia abas que NÃO cabiam);
    F6. a fonte ÚNICA: o NavTabRaw desenha pela MESMA constante;
    F7. o coerAtLeast(2) — o menu «Mais» sempre presente no estreito.

  §3.4 O ZERO-ALOCAÇÃO DO TRIÂNGULO:
    F8. NENHUMA triangleVertices( alocadora no ficheiro (a promessa
        «zero alocação por frame» agora é REAL — 4 FloatArray(6)
        pré-alocados escrevem-se no sítio).

  §3.5 A AMOSTRAGEM DA PERFORMANCE:
    F9. o pollSeq do EditorClient (o contador de polls identificáveis);
    F10. a amostra por LaunchedEffect(pollSeq) — NENHUM SideEffect a
         empurrar (uma recomposição NÃO é uma leitura da engine).

  §3.6 A CONSOLA:
    F11. a fronteira da limpeza (base + i >= clearAfter — a 1.ª linha
         NOVA tem índice global EXACTAMENTE clearAfter e ENTRA);
    F12. o nível pela TAG REAL (" I/GONI" / " W/GONI" / " E/GONI") — o
         índice fixo 10/11 nunca casou com o prefixo do engine.log.

  §5 O PLAY MODE:
    F13. o ramo da apresentação EXCLUSIVA (if (playing) + return@) — o
         jogo é o ecrã; a chrome do editor NÃO compõe em play;
    F14. o buraco É a apresentação (ViewportHole dentro do ramo);
    F15. a instrumentação da transição (OverlayDiag.playPresentation).

  OS ALVOS DE TOQUE (a doc promete ≥40dp em TODOS os novos controlos):
    F16. os chips/limpar/X/fecho pelos 40dp (IllusionDims.touchMin) —
         os 32dp/36dp herdados saem dos ficheiros novos.
"""
import re
import sys
import pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
OVER = ROOT / "app/src/main/java/vv/goni/editor/EditorOverlay.kt"
THEME = ROOT / "app/src/main/java/vv/goni/editor/IllusionTheme.kt"
TRI = ROOT / "app/src/main/java/vv/goni/hub/TriangleBackground.kt"
PERF = ROOT / "app/src/main/java/vv/goni/editor/PerformancePanel.kt"
CONSOLE = ROOT / "app/src/main/java/vv/goni/editor/ConsolePanel.kt"
CLIENT = ROOT / "app/src/main/java/vv/goni/editor/EditorClient.kt"
DIAG = ROOT / "app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt"


def strip_comments(src: str) -> str:
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    return src


def fail(msg):
    print(f"  FALHOU  {msg}")
    return 1


def code(path):
    return strip_comments(path.read_text(encoding="utf-8"))


def main():
    fails = 0

    over = code(OVER)
    theme = code(THEME)
    tri = code(TRI)
    perf = code(PERF)
    cons = code(CONSOLE)
    client = code(CLIENT)
    diag = code(DIAG)

    # ---- §3.1: o estado inicial mobile ---------------------------------
    a = 0
    if "mutableStateOf(!phone)" not in over:
        a += fail("F1: o default da Hierarquia não é !phone — a folha abre "
                  "sozinha no telemóvel e esconde a viewport (§3.1)")
    if not re.search(r"EditorAdaptive\.mode\(bodyWidthDp, docked\)\s*==\s*"
                     r"EditorAdaptive\.Mode\.PHONE", over):
        a += fail("F2: a classe PHONE não é calculada pelo corpo no "
                  "construtor do estado (§3.1)")
    if a == 0:
        print("OK  §3.1 o estado inicial: a VIEWPORT é o 1.º ecrã do "
              "telemóvel (a folha não abre sozinha; a rotação preserva)")
    fails += a

    # ---- §3.2: a medida pela área útil ----------------------------------
    a = 0
    n_ins = len(re.findall(r"windowInsetsPadding\(WindowInsets\.safeDrawing\)",
                           over))
    if n_ins != 1:
        a += fail(f"F3: windowInsetsPadding(safeDrawing) {n_ins}× no "
                  "EditorOverlay.kt — os insets são UMA vez, na raiz")
    pos_ins = over.find("windowInsetsPadding(WindowInsets.safeDrawing)")
    pos_bwc = over.find("BoxWithConstraints(")
    pos_maxw = over.find("val maxW = maxWidth.value")
    if pos_bwc < 0:
        a += fail("F4: o BoxWithConstraints não existe no EditorOverlay.kt")
    elif pos_ins < 0 or pos_bwc < pos_ins:
        a += fail("F4: o BoxWithConstraints mede ANTES do padding — os "
                  "breakpoints leriam a JANELA, não o corpo útil (§3.2)")
    elif pos_maxw < pos_bwc:
        a += fail("F4: o maxW lê-se antes do BoxWithConstraints interno")
    if over.find("Box(modifier = modifier.background(IllusionTokens.bg))") < 0:
        a += fail("F4: a raiz deixou de ser o Box de fundo simples")
    if a == 0:
        print("OK  §3.2 a medida: o corpo pós-insets manda na classe "
              "(o BoxWithConstraints vive DENTRO do padding)")
    fails += a

    # ---- §3.3: a navegação inferior --------------------------------------
    a = 0
    if "val slots = (bodyW / IllusionDims.navTabW.value).toInt()"\
            ".coerceAtLeast(2)" not in over:
        a += fail("F5: os slots não contam pela largura EFECTIVA "
                  "(IllusionDims.navTabW — §3.3)")
    if "if (slots >= all.size) all else all.take(slots - 1)" not in over:
        a += fail("F5: a regra de directas+Mais mudou (esperava slots >= "
                  "all.size)")
    if "val navTabW = 64.dp" not in theme:
        a += fail("F6: IllusionDims.navTabW = 64.dp ausente no tema")
    if ".width(IllusionDims.navTabW)" not in over:
        a += fail("F6: o NavTabRaw não desenha pela fonte única navTabW")
    if a == 0:
        print("OK  §3.3 a navegação: os slots pela largura REAL da aba "
              "(64dp — o «Mais» cabe no corpo de 360dp; "
              "320/360/400/600/840 verificados)")
    fails += a

    # ---- §3.3b: AS LARGURAS DA MISSÃO (320/360/400/600/840dp) ------------
    # o ESPELHO exacto da fórmula Kotlin (bodyW / navTabW.value).toInt()
    # .coerceAtLeast(2) — a aritmética verificada nas larguras exigidas:
    # cada linha CABE na largura (nenhum «Mais» cortado; o gate F5 aferra
    # o texto da fórmula no .kt; AQUI aferra-se o RESULTADO dela)
    a = 0
    nav_w = 64.0
    all_size = 7   # HIERARCHY..PERFORMANCE
    esperado = {320: 4, 360: 4, 400: 5, 600: 7, 840: 7}
    for body_w, want_tabs in esperado.items():
        slots = max(int(body_w / nav_w), 2)
        direct = all_size if slots >= all_size else slots - 1
        n_elems = min(direct, slots if slots >= all_size else slots)
        largura = n_elems * nav_w
        if largura > body_w:
            a += fail(f"F5b: {body_w}dp → {n_elems}×64 = {largura}dp "
                      "NÃO CABE (overflow horizontal)")
        if direct != want_tabs:
            a += fail(f"F5b: {body_w}dp → esperava {want_tabs} directas, "
                      f"saiu {direct}")
    if a == 0:
        print("OK  §3.3b as larguras: 320→4+Mais(320dp exacto) · 360→4+Mais "
              "(320≤360) · 400→5+Mais (384≤400) · 600/840→todas directas "
              "(448) — zero overflow")
    fails += a

    # ---- §3.4: o zero-alocação do triângulo ------------------------------
    a = 0
    if "triangleVertices(" in tri:
        a += fail("F8: a triangleVertices( alocadora ainda existe — a "
                  "promessa «zero alocação por frame» era FALSA (§3.4)")
    if not re.search(r"fillTriangleVerts\(\s*out: FloatArray", tri):
        a += fail("F8: falta o fillTriangleVerts (a escrita no buffer dado)")
    if not re.search(r"fillTriangleVerts\(\s*out: FloatArray[^)]*\):\s*"
                     r"FloatArray", tri):
        a += fail("F8: o fillTriangleVerts não devolve o buffer (Unit não "
                  "serve para as chamadas NESTED — a ronda 2 do CI apanhou-o)")
    for v in ("vRing", "vMark", "vInner", "vCore"):
        if f"val {v} = remember {{ FloatArray(6) }}" not in tri:
            a += fail(f"F8: o buffer pré-alocado {v} não existe (§3.4)")
    if a == 0:
        print("OK  §3.4 o triângulo: os vértices em buffers pré-alocados "
              "(zero alocação por frame — a geometria intacta)")
    fails += a

    # ---- §3.5: a amostragem da performance -------------------------------
    a = 0
    if "val pollSeq: StateFlow<Long> = _pollSeq" not in client:
        a += fail("F9: o contador de polls (pollSeq) não existe no "
                  "EditorClient (§3.5)")
    if "_pollSeq.value = _pollSeq.value + 1" not in client:
        a += fail("F9: o pollSeq não sobe a cada decode bem-sucedido")
    if "EditorClient.pollSeq.collectAsState()" not in perf:
        a += fail("F10: o painel não observa o contador de polls")
    if "LaunchedEffect(pollSeq)" not in perf:
        a += fail("F10: a amostra não nasce do LaunchedEffect(pollSeq)")
    if "SideEffect" in perf:
        a += fail("F10: ainda há SideEffect na amostragem — uma "
                  "recomposição NÃO é uma leitura (§3.5)")
    if "uma amostra por poll do snapshot (10 Hz)" not in perf:
        a += fail("F10: a nota honesta do painel não descreve a amostragem")
    if a == 0:
        print("OK  §3.5 a performance: UMA amostra por POLL identificável "
              "(as reconfigurações da UI não duplicam medições)")
    fails += a

    # ---- §3.6: a consola ---------------------------------------------------
    a = 0
    if "base + i >= clearAfter" not in cons:
        a += fail("F11: a fronteira da limpeza não é >= — a 1.ª linha nova "
                  "nasce EXACTAMENTE no corte e o > escondia-a (§3.6)")
    if re.search(r"base \+ i > clearAfter", cons):
        a += fail("F11: o > da 1.ª versão ainda está lá (a fronteira errada)")
    for tag in (" E/GONI", " W/GONI", " I/GONI"):
        if f'raw.contains("{tag}")' not in client:
            a += fail(f"F12: o parse do nível não usa a TAG {tag!r} real")
    if re.search(r"raw\[11\] == '/'", client):
        a += fail("F12: o índice fixo 10/11 ainda existe (nunca casou com "
                  "o prefixo do engine.log — nível sempre '?')")
    if a == 0:
        print("OK  §3.6 a consola: a 1.ª linha nova ENTRA depois do "
              "«limpar vista» e o nível lê-se pela TAG (o comportamento "
              "aferrado em tests/test_fase15_console.cpp)")
    fails += a

    # ---- §5: o play mode ----------------------------------------------------
    a = 0
    if "val playing = snap.play.mode" not in over:
        a += fail("F13: a apresentação não observa o estado REAL da engine")
    m = re.search(r"if \(playing\) \{(.*?)return@BoxWithConstraints",
                  over, re.S)
    if not m:
        a += fail("F13: falta o ramo da apresentação exclusiva (§5)")
    else:
        bloco = m.group(1)
        if "ViewportHole(" not in bloco:
            a += fail("F14: o ramo do play não compõe o buraco (§5)")
        for proibido in ("EditorTopBar(", "BottomNavigationTools(",
                         "StatusBar(", "PanelSheet("):
            if proibido in bloco:
                a += fail(f"F14: {proibido[:-1]} compõe DENTRO do play — "
                          "a interface de edição sobre o jogo (§5)")
    if "fun playPresentation(" not in diag:
        a += fail("F15: falta a instrumentação da transição play↔editor")
    if "OverlayDiag.playPresentation(playing)" not in over:
        a += fail("F15: a raiz não loga a apresentação do play")
    if a == 0:
        print("OK  §5 o play: a apresentação EXCLUSIVA do jogo (a chrome "
              "sai; a barra da engine fica por baixo — pausar/stop vivos)")
    fails += a

    # ---- os alvos de toque ---------------------------------------------------
    a = 0
    if ".size(36.dp)" in over or ".size(32.dp)" in over:
        a += fail("F16: há ícones de 32/36dp no overlay (a lei do toque "
                  "prometida: ≥40dp nos novos controlos)")
    if over.count(".size(IllusionDims.touchMin)") < 2:
        a += fail("F16: o X da folha/fecho das ferramentas não honram "
                  "IllusionDims.touchMin")
    if cons.count("heightIn(min = IllusionDims.touchMin)") < 2:
        a += fail("F16: os chips/limpar da consola não honram os 40dp")
    if a == 0:
        print("OK  os alvos: os novos controlos honram os 40dp da casa")
    fails += a

    print()
    if fails:
        print(f"FASE15 CHECK: FALHOU ({fails} violação(ões) das curas)")
        return 1
    print("FASE15 CHECK: VERDE — as curas da auditoria estão postas a ferros")
    return 0


if __name__ == "__main__":
    sys.exit(main())

