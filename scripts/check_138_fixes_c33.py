#!/usr/bin/env python3
"""1.3.8 — GATE ESTRUTURAL dos AJUSTES F1-F5 do C33 (ESTUDO-UI-EDITOR/
CANVA: os defeitos do print com causa ficheiro:linha — a auditoria
só-de-leitura da 1.3.7 virou a lista cirúrgica desta release):

  F1 os handles do uiTree como STRING exacta (a colisão %.9g do jnum:
     a geração 1, slots 0..5, viravam TODOS 4294967300 ⇒ dois elementos
     acesos «em conflito» e o campo «nome» vazio — ESTUDO-UI-CANVA §3.1-13);
  F2 o ack do contador de erros parte do PRIMEIRO snapshot da sessão (o -1
     fazia o «0 erro(s) novo(s)» vermelho com 0 erros — §1.1-6);
  F3 o nível do log lido DEPOIS da hora (o índice fixo raw[10]/raw[11] caía
     no «:» do HH:MM — §1.5);
  F4 a lista de projectos refresca ao VOLTAR do editor (o «há 1 d» — §1.6);
  F5 os diagnósticos «diag» no painel Desempenho (o orçamento do layout +
     os rects da janela de Play — §1.2/§1.4; A REMOVER quando o dono
     decidir as hipóteses do §1.4).

O CI não tem ecrã nem Compose: este gate afere a ESTRUTURA que garante o
comportamento (o molde dos gates check_135/136/137 — a verificação VISUAL
e o PIXEL no C33 são do dono, a lista §6 do RELATORIO-1.3.8.md).
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
JAVA = ROOT / 'app/src/main/java/vv/goni'
CPP = ROOT / 'app/src/main/cpp'
erros = []


def exige(cond, msg):
    if not cond:
        erros.append(msg)


# ---- F1: os handles do uiTree como STRING exacta --------------------------
bridge = (CPP / 'editor-bridge/EditorBridge.cpp').read_text()
exige('put(uiT, "root", handleJson(tv.root));' in bridge,
      '1.3.8-F1: o root do uiTree não viaja como string exacta (handleJson)')
exige(bridge.count('put(it, "h", handleJson(t->handle));') == 2,
      '1.3.8-F1: os items + os TouchControls do uiTree têm de publicar o '
      'handle como string exacta (os DOIS sítios — o item E o dono)')
exige('static_cast<u64>(t->handle.generation) << 32' not in bridge and
      'static_cast<u64>(tv.root.generation) << 32' not in bridge,
      '1.3.8-F1: o empacotamento numérico antigo (jnum %.9g — a colisão '
      '4294967300) ainda vive no uiTree da bridge')
client = (KT / 'EditorClient.kt').read_text()
exige('root = TicHandleWire.decode(t.opt("root")) ?: 0L,' in client,
      '1.3.8-F1: o Kotlin não lê o root do uiTree pelo TicHandleWire')
exige('val handle = guard.accept(it.opt("h"))' in client,
      '1.3.8-F1: os items do uiTree não passam pelo guard no decode '
      '(o duplicado colidido voltava a acender dois)')
exige('it.optLong("h", 0L)' not in client,
      '1.3.8-F1: o optLong do uiTree voltou (o %.9g colidia os slots)')

# ---- F2: o ack parte do PRIMEIRO snapshot da sessão -----------------------
exige('if (_consoleAck.value == -1L) {' in client and
      '_consoleAck.value = next.consoleErrors' in client,
      '1.3.8-F2: o baseline do ack no 1.º snapshot não existe (o «0 erro(s) '
      'novo(s)» vermelho com 0 erros volta)')
exige('MutableStateFlow(-1L)' in client and
      client.count('_consoleAck.value = -1L') == 1,
      '1.3.8-F2: o -1 tem de viver SÓ na declaração e no stop() da sessão '
      'nova (o arranque e o reset da sessão)')

# ---- F3: o nível do log DEPOIS da hora ------------------------------------
exige('val level: Char get() = parseConsoleLevel(raw)' in client,
      '1.3.8-F3: o ConsoleLine não lê o nível pelo parse robusto')
exige('raw[11] == \'/\'' not in client,
      '1.3.8-F3: o índice fixo raw[10]/raw[11] voltou (o nível caía no '
      '«:» da hora e devia \'?\' em TODAS as linhas reais)')
wire = (KT / 'ConsoleWire.kt').read_text()
exige('internal fun parseConsoleLevel(raw: String): Char' in wire,
      '1.3.8-F3: o parseConsoleLevel puro não vive no ConsoleWire.kt')
exige('indexOf(\'/\', 6)' in wire,
      '1.3.8-F3: o parse não procura o «L/GONI» DEPOIS da data (sem '
      'índice fixo)')

# ---- F4: a lista refresca ao VOLTAR ---------------------------------------
projects = (JAVA / 'ProjectManagerActivity.kt').read_text()
exige('override fun onResume()' in projects,
      '1.3.8-F4: não há onResume — a lista não refresca ao voltar do editor')
exige('refrescar lista ao voltar' in projects and
      'entriesSignal.value = fresh' in projects,
      '1.3.8-F4: o onResume não relê o projects.json pelo sinal da lista')
exige('resumedOnce' in projects,
      '1.3.8-F4: o 1.º onResume do arranque não salta (o load duplo de nada)')

# ---- F5: os «diag» no painel Desempenho (A REMOVER) -----------------------
overlay = (KT / 'EditorOverlay.kt').read_text()
exige('internal object EditorDiag' in overlay and
      'var dockDp by mutableStateOf(0f)' in overlay,
      '1.3.8-F5: o EditorDiag do orçamento não vive no overlay')
exige('internal object PlayWindowDiag' in overlay and
      'PlayWindowDiag.mounted = true' in overlay,
      '1.3.8-F5: o diag da janela de Play não regista a montagem')
exige('PlayWindowDiag.hole' in overlay and 'PlayWindowDiag.frame' in overlay
      and 'PlayWindowDiag.scrim' in overlay,
      '1.3.8-F5: os rects do buraco/moldura/scrim não viajam ao diag')
for row in ('diag útil', 'diag corpo', 'diag dock', 'diag viewport',
            'diag play', 'diag buraco', 'diag moldura', 'diag scrim'):
    exige(f'"{row}" to' in overlay,
          f'1.3.8-F5: a linha «{row}» não está no painel Desempenho')

if erros:
    for e in erros:
        print(f'  FALHOU: {e}')
    print(f'== GATE 1.3.8 VERMELHO ({len(erros)} falha(s)) — release BLOQUEADA ==')
    sys.exit(1)
print('== GATE 1.3.8 VERDE: os ajustes F1-F5 do C33 (handles exactos · ack '
      'baseline · nível do log · lista ao voltar · os diag) ==')
