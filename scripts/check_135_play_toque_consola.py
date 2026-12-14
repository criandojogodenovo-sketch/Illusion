#!/usr/bin/env python3
"""1.3.5 — GATE ESTRUTURAL do Play isolado + toque + Consola (o print do
dono 1.3.4: o jogo com a grelha à volta; o toque só à 2.ª/3.ª vez; «215
erro(s)» sem explicação; o ponto vermelho eterno).

O CI não tem ecrã nem Compose: esta prova afere a ESTRUTURA que garante o
comportamento (o molde dos gates overlay_layout_check/hierarchy_check —
a verificação VISUAL é do dono no C33, a lista §5 do RELATORIO-1.3.5.md).

Aferido (fonte = verdade):
  1. o SCRIM da janela de Play é OPACO (as faixas 0.80 deixavam a
     Hierarquia/o Inspector/a grelha VISÍVEIS por baixo — EditorOverlay.kt);
  2. a grelha da engine MORRE em Play salvo g_playGridOn (main.cpp — o
     toggle explícito da camada playGrid);
  3. o OLHO/⋮ da linha da Hierarquia só existem na SELECIONADA (o
     contrato FASE UI C do C++ · EditorUi.cpp:1286 — a causa provável do
     «o toque só selecciona à 2.ª vez»);
  4. o NOME da linha e o título do painel têm RETICÊNCIAS (o print: nomes
     a UMA letra; «HIERARQU/IA» com o chip);
  5. a Consola tem o DEDUP «×N» e o CHIP do contador FILTRA (só erros);
  6. o PONTO da barra de topo compara com o ACK (consoleErrors > ack — o
     vermelho deixa de ser eterno) e a Consola VISTA come o ack.
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
CPP = ROOT / 'app/src/main/cpp'
erros = []


def exige(cond, msg):
    if not cond:
        erros.append(msg)


# 1 — o SCRIM opaco do Play (as faixas + o cheio de sempre)
overlay = (KT / 'EditorOverlay.kt').read_text()
exige('drawRect(IllusionTokens.bg.copy(alpha = 0.80f))' not in overlay,
      '1.3.5-A1: o scrim do Play ainda tem a faixa translúcida 0.80 (o '
      'editor via-se por baixo — «não é uma janela só do jogo»)')
exige('drawRect(IllusionTokens.bg)\n' in overlay or
      'drawRect(IllusionTokens.bg)' in overlay,
      '1.3.5-A1: o scrim opaco do Play não desenha o bg sólido')
# o AVISO da câmara e o TOGGLE da grelha no chrome
exige('sem câmara de jogo' in overlay,
      '1.3.5-A1: o aviso «sem câmara de jogo» não vive no chrome do Play')
exige('"playGrid"' in overlay,
      '1.3.5-A1: o toggle da camada playGrid não está no chrome do Play')

# 2 — a grelha MORRE em Play na ENGINE (main.cpp)
main = (CPP / 'platform/main.cpp').read_text()
exige('(!g_editor.playMode || g_playGridOn)' in main,
      '1.3.5-A1: a grelha não está gatingada pelo Play (g_playGridOn '
      'ausente do showGrid — o print «a grelha à volta do jogo»)')
exige('std::strcmp(layer, "playGrid") == 0' in main,
      '1.3.5-A1: a camada playGrid não está na tabela do setViewportLayer')
exige('bh.playHasCamera = ' in main,
      '1.3.5-A1: o hook playHasCamera não está instalado no host')

# 3 — o contrato FASE UI C na HierarchyPanel (o 1.º toque selecciona)
hier = (KT / 'HierarchyPanel.kt').read_text()
exige('val controlsRow = selected' in hier,
      '1.3.5-A2: o OLHO/⋮ não está gatingado pela linha SELECIONADA '
      '(controlsRow — o contrato FASE UI C do EditorUi.cpp:1286)')
exige('if (controlsRow) {' in hier,
      '1.3.5-A2: os controlos de linha não estão no ramo da seleccionada')
# o reparent por arrasto SOBREVIVE (a 1.3.2 não se perde)
exige('detectDragGesturesAfterLongPress' in hier,
      '1.3.5-A2: o reparent por longa-prensa da 1.3.2 SUMIU (regressão)')
exige('reparentTic' in hier,
      '1.3.5-A2: o comando reparentTic sumiu da Hierarquia')

# 4 — as reticências
exige('overflow = TextOverflow.Ellipsis,\n            modifier = Modifier\n                .weight(1f)\n                .semantics { contentDescription = tic.name }' in hier,
      '1.3.5-A3: o NOME da linha não tem reticências ANTES do weight (o '
      'print: nomes a uma letra no painel de 160dp)')
exige('maxLines = 1,\n                    overflow = TextOverflow.Ellipsis,' in hier,
      '1.3.5-A3: o título HIERARQUIA não tem maxLines=1+Ellipsis (o '
      'print: «HIERARQU / IA» com o chip «1 ×»)')

# 5 — a Consola: dedup + o chip do contador filtra
consola = (KT / 'ConsolePanel.kt').read_text()
exige('fun dedupConsole(' in consola and
      'out[out.size - 1] = last.copy(count = last.count + 1)' in consola,
      '1.3.5-A4: o DEDUP «×N» não existe na Consola (o spam do dono não '
      'colapsa)')
exige('×${d.count}' in consola,
      '1.3.5-A4: o «×N» não desenha na linha dedupada')
exige('onlyErrors = !onlyErrors' in consola,
      '1.3.5-A4: o CHIP do contador não filtra os erros (o pedido do dono)')

# 6 — o ponto da barra de topo com o ACK (o vermelho honesto)
topbar = (KT / 'EditorTopBar.kt').read_text()
client = (KT / 'EditorClient.kt').read_text()
exige('snap.consoleErrors > consoleAck -> IllusionTokens.danger' in topbar,
      '1.3.5-A4: o ponto da barra de topo ainda compara com 0 (o '
      'vermelho eterno do print «sem explicação»)')
exige('val consoleAck by EditorClient.consoleAck.collectAsState()' in topbar,
      '1.3.5-A4: a barra de topo não lê o ACK do EditorClient')
exige('fun ackConsoleErrors(' in client,
      '1.3.5-A4: o ACK dos erros não existe no EditorClient')
exige('EditorClient.ackConsoleErrors(' in consola,
      '1.3.5-A4: a Consola VISTA não come o ack (o ponto nunca apaga)')

if erros:
    for e in erros:
        print(f'  FALHOU: {e}')
    print(f'== GATE 1.3.5 VERMELHO ({len(erros)} falha(s)) — release BLOQUEADA ==')
    sys.exit(1)
print('== GATE 1.3.5 VERDE: o Play isolado + o toque + a Consola honesta ==')
