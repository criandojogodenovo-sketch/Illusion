#!/usr/bin/env python3
"""1.3.6 — GATE ESTRUTURAL da densidade e do layout do editor (o print do
dono 1.3.4: «botões/campos demasiado grandes», os rótulos do dock a
«Á…», o «Definições» comia o dock inteiro).

O CI não tem ecrã nem Compose: esta prova afere a ESTRUTURA que garante o
comportamento (o molde dos gates overlay_layout_check/check_135 — a
verificação VISUAL é do dono no C33, a lista §5 do RELATORIO-1.3.6.md).

Aferido (fonte = verdade):
  1. a ESCALA ÚNICA de densidade existe no Kotlin (IllusionDims: 4/8/12 ·
     linhas 32/34 · toque 40 · ícones 20/24) e o ESPELHO C++ vive no
     ui/ChromeDims.h (os pins numéricos são da FASE 1.3.6 do c33_virtual);
  2. a fila do dock é GLIFO + RÓTULO CURTO + SCROLL horizontal +
     INDICADOR (a MiniTab — o «Á…» truncado morre);
  3. o «Definições do Projeto» SAIU da fila — vive na ENGRENAGEM que abre
     o PAINEL flutuante (o cabeçalho titleLarge que comia o dock morre);
  4. o INSPECTOR compacto (o contentPadding + o defaultMinSize de 32dp —
     o campo de ~56dp do M3 morre) e o FILTRO da Consola idem;
  5. o dock segue o orçamento da casa (o clamp do EditorHeightBudget:
     teto corpo−160 e default 38% — intocados pela 1.3.6).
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


# 1 — a ESCALA ÚNICA no Kotlin (a fonte viva) e o ESPELHO C++
theme = (KT / 'IllusionTheme.kt').read_text()
for tok, val in (('spaceXs', '4.dp'), ('spaceSm', '8.dp'),
                 ('spaceMd', '12.dp'), ('rowCompact', '32.dp'),
                 ('rowStd', '34.dp'), ('touchMin', '40.dp'),
                 ('iconSm', '20.dp'), ('iconMd', '24.dp')):
    exige(f'val {tok} = {val}' in theme,
          f'1.3.6-B1: o token {tok} = {val} não vive no IllusionDims '
          '(a escala de densidade da ordem do dono)')
chrome = (CPP / 'ui/ChromeDims.h').read_text()
for konst, val in (('SPACE_XS_DP', '4.0f'), ('SPACE_SM_DP', '8.0f'),
                   ('SPACE_MD_DP', '12.0f'), ('ROW_COMPACT_DP', '32.0f'),
                   ('ROW_STD_DP', '34.0f'), ('TOUCH_MIN_DP', '40.0f'),
                   ('ICON_SM_DP', '20.0f'), ('ICON_MD_DP', '24.0f')):
    exige(f'{konst} = {val}' in chrome,
          f'1.3.6-B1: o espelho C++ ChromeDims.h não declara {konst} = {val}')

# 2 — a fila do dock: GLIFO + RÓTULO CURTO + SCROLL + INDICADOR
panels = (KT / 'IllusionPanels.kt').read_text()
exige('data class MiniTab(' in panels,
      '1.3.6-B2: o separador do dock não é MiniTab (glifo+rótulo curto — '
      'o «Á…» do print vive)')
exige('horizontalScroll(rememberScrollState())' in panels,
      '1.3.6-B2: a fila do dock não faz scroll horizontal')
exige('IllusionDims.iconSm' in panels and 'IllusionDims.touchMin' in panels,
      '1.3.6-B2: a fila não usa os tokens iconSm/touchMin')
exige('.height(2.dp)' in panels and 'electricAccent' in panels,
      '1.3.6-B2: o INDICADOR (traço 2dp elétrico) não vive na fila')

# 3 — o «Definições do Projeto» SAIU; a ENGRENAGEM abre o painel
overlay = (KT / 'EditorOverlay.kt').read_text()
tabsIni = overlay.find('private val DockTabs')
tabsFim = overlay.find(')\n', tabsIni)
dockTabs = overlay[tabsIni:tabsFim]
exige('Definições' not in dockTabs,
      '1.3.6-B3: o «Definições do Projeto» ainda vive na fila do dock '
      '(a ordem: sai — vive na engrenagem)')
exige(dockTabs.count('MiniTab(') == 6,
      '1.3.6-B3: o dock não tem 6 separadores (Consola·Desempenho·'
      'Animação·Áudio·Diálogos·Assets)')
exige('DockGearButton' in overlay and 'fun DockGearButton' in overlay,
      '1.3.6-B3: a ENGRENAGEM (DockGearButton) não vive no dock')
# a engrenagem do DOCK abre o painel (o onSettings da BARRA DE TOPO é
# OUTRA linha — o pin afere a CHAMADA do EditorBottomDock pela vizinhança
# do onAudioWindow, o último parâmetro antes do novo)
dockCall = overlay.find(
    'onAudioWindow = { layout.window = WorkspaceWindow.AUDIO },')
exige(dockCall >= 0 and
      'onSettings = { settingsOpen = true }' in
      overlay[dockCall:dockCall + 420],
      '1.3.6-B3: a engrenagem do DOCK não abre o painel flutuante '
      '(o onSettings da barra de topo não conta — a fila precisa do seu)')
exige('ProjectSettingsBody(' not in overlay,
      '1.3.6-B3: o corpo das Definições ainda vive no dock (o cabeçalho '
      'que comia o dock)')

# 4 — o INSPECTOR compacto e o FILTRO da Consola compactos
insp = (KT / 'InspectorPanel.kt').read_text()
fIni = insp.find('private fun InspectorField')
campo = insp[fIni:insp.find('private fun ApplyInspectorField', fIni)]
exige('contentPadding = PaddingValues' in campo,
      '1.3.6-B4: o campo do Inspector não tem o contentPadding compacto '
      '(o M3 de ~56dp vive — «campos demasiado grandes»)')
exige('defaultMinSize(minHeight = IllusionDims.rowCompact)' in campo,
      '1.3.6-B4: o campo do Inspector não vive na banda 32dp')
consola = (KT / 'ConsolePanel.kt').read_text()
exige('placeholder = { Text("filtrar") }' in consola,
      '1.3.6-B4: o filtro da Consola ainda usa label (engorda o campo)')
exige('contentPadding = PaddingValues' in consola,
      '1.3.6-B4: o filtro da Consola não tem o contentPadding compacto')

# 5 — o orçamento do dock INTACTO (a 1.3.6 não o mexe — o R-088 segue)
budget = (KT / 'EditorHeightBudget.kt').read_text()
exige('VIEWPORT_MIN_DP = 160f' in budget and 'DOCK_DEFAULT_PCT = 0.38f' in budget,
      '1.3.6-B5: o orçamento do dock mudou (o clamp R-088 tem de seguir: '
      'viewport mínima 160 e default 38%)')

if erros:
    for e in erros:
        print(f'  FALHOU: {e}')
    print(f'== GATE 1.3.6 VERMELHO ({len(erros)} falha(s)) — release BLOQUEADA ==')
    sys.exit(1)
print('== GATE 1.3.6 VERDE: a densidade e o layout (a escala única + o dock com glifos + a engrenagem + o inspector compacto) ==')
