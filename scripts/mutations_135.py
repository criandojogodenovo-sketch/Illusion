#!/usr/bin/env python3
"""scripts/mutations_135.py — 1.3.5: as PROVAS DE MUTAÇÃO da bateria
M-1..M-8 do RELATORIO-1.3.5.md §3 (o molde do mutations_m79.sh: a árvore
NUNCA se toca com git — patch em memória → pin → reposição → veredicto).

CADA mutação simula a REGRESSÃO do print do dono e o PIN (FASE 1.3.5 do
c33_virtual ou o gate check_135) tem de FICAR VERMELHO:

  M-1 a grelha volta a desenhar em Play        → FASE 35.2 (rebuild+run)
  M-2 o aviso «sem câmara» mente sempre-true   → FASE 35.2 (rebuild+run)
  M-3 o toggle engole o valor (nunca desliga)   → FASE 35.3 (rebuild+run)
  M-4 o scrim volta translúcido (0.80)         → gate check_135
  M-5 o OLHO/⋮ volta a TODAS as linhas         → gate check_135
  M-6 o nome perde as reticências               → gate check_135
  M-7 o dedup «×N» morre                       → gate check_135
  M-8 o ponto volta ao vermelho eterno         → gate check_135

O veredicto (vermelho→repôr→verde) sai no stdout e em
/tmp/mut/mutations_135-veredicto.txt. O repôr é verificado por conteúdo
(backup byte-a-byte) e o verde final é o harness RECONSTRUÍDO com a
árvore reposta (a sequência M-2 prova o M-1 reposto verde, etc.).
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
CPP = ROOT / 'app/src/main/cpp'
GATE = ROOT / 'scripts/check_135_play_toque_consola.py'
VERDICTO = pathlib.Path('/tmp/mut/mutations_135-veredicto.txt')


def build() -> None:
    r = subprocess.run(['sh', str(ROOT / 'scripts/build_c33_virtual.sh')],
                       cwd=ROOT, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f'ERRO: o build falhou na mutação:\n{r.stdout[-2000:]}')


def run_harness() -> str:
    r = subprocess.run([str(ROOT / 'build-c33/c33_virtual')], cwd=ROOT,
                       capture_output=True, text=True)
    return r.stdout


def run_gate() -> str:
    r = subprocess.run(['python3', str(GATE)], cwd=ROOT,
                       capture_output=True, text=True)
    return r.stdout


class Mut:
    def __init__(self, nome, ficheiro, old, new, pin, grepa):
        self.nome, self.f, self.old, self.new = nome, ficheiro, old, new
        self.pin, self.grepa = pin, grepa
        self.backup = None

    def patch(self):
        src = self.f.read_text()
        assert self.old in src, f'{self.nome}: o alvo não está no fonte'
        self.backup = src
        self.f.write_text(src.replace(self.old, self.new, 1))

    def restore(self):
        if self.backup is not None:
            self.f.write_text(self.backup)
            self.backup = None


def main() -> int:
    VERDICTO.parent.mkdir(parents=True, exist_ok=True)
    muts = [
        Mut('M-1 a grelha volta a desenhar em Play',
            CPP / 'platform/main.cpp',
            '(!g_editor.playMode || g_playGridOn)', '(true)',
            'FASE 35.2', '35.2 a GRELHA MORRE em Play'),
        Mut('M-2 o aviso mente sempre-true',
            CPP / 'platform/main.cpp',
            'return g_editor.playMode\n'
            '            ? findActiveCameraTic(g_scene) != nullptr\n'
            '            : false;   // fora do Play o campo é false '
            '(não é da UI)',
            'return true;',
            'FASE 35.2', '35.2 o snapshot publica play.camera=FALSE'),
        Mut('M-3 o toggle engole o valor',
            CPP / 'platform/main.cpp',
            'g_playGridOn = on;', 'g_playGridOn = true;',
            'FASE 35.3', '35.3 e o toggle DESLIGA de volta'),
        Mut('M-4 o scrim volta translúcido',
            KT / 'EditorOverlay.kt',
            'drawRect(IllusionTokens.bg)',
            'drawRect(IllusionTokens.bg.copy(alpha = 0.80f))',
            'gate 135', 'o scrim do Play ainda tem a faixa translúcida'),
        Mut('M-5 o OLHO/⋮ volta a todas as linhas',
            KT / 'HierarchyPanel.kt',
            'val controlsRow = selected', 'val controlsRow = true',
            'gate 135', 'o OLHO/⋮ não está gatingado pela linha'),
        Mut('M-6 o nome perde as reticências',
            KT / 'HierarchyPanel.kt',
            'overflow = TextOverflow.Ellipsis,\n            modifier '
            '= Modifier\n                .weight(1f)',
            'modifier = Modifier\n                .weight(1f)',
            'gate 135', 'o NOME da linha não tem reticências'),
        Mut('M-7 o dedup morre',
            KT / 'ConsolePanel.kt',
            'out[out.size - 1] = last.copy(count = last.count + 1)',
            'out.add(DedupLine(l, 1))',
            'gate 135', 'o DEDUP «×N» não existe na Consola'),
        Mut('M-8 o ponto volta ao vermelho eterno',
            KT / 'EditorTopBar.kt',
            'snap.consoleErrors > consoleAck -> IllusionTokens.danger',
            'snap.consoleErrors > 0 -> IllusionTokens.danger',
            'gate 135', 'o ponto da barra de topo ainda compara com 0'),
    ]
    linhas = []
    ok = 0
    for m in muts:
        try:
            m.patch()
        except AssertionError as e:
            linhas.append(f'RED-ALVO  {m.nome}: {e}')
            continue
        try:
            if m.pin.startswith('FASE'):
                build()
                out = run_harness()
            else:
                out = run_gate()
            apanhado = (m.grepa in out) and (
                'VERMELHO' in out if m.pin.startswith('gate') else
                'FALHOU' in out)
            if apanhado:
                ok += 1
                linhas.append(f'VERMELHO  {m.nome} — o pin {m.pin} APANHOU')
            else:
                linhas.append(f'FURADO    {m.nome} — o pin {m.pin} '
                              f'NÃO apanhou (a mutação escapou!)')
        finally:
            m.restore()
        # o repôr: o gate volta ao verde logo após a reposição
        if not m.pin.startswith('FASE'):
            verde = 'GATE 1.3.5 VERDE' in run_gate()
            linhas.append(f'REPOSTO   {m.nome} — '
                          + ('gate VERDE de novo' if verde else
                             'gate AINDA VERMELHO (reposição falhou!)'))
            if not verde:
                ok -= 1
    # o verde FINAL: a árvore toda reposta → o harness recompilado verde
    build()
    out = run_harness()
    finais = [l for l in out.splitlines() if 'C33 VIRTUAL:' in l]
    verdeFinal = '0 falha(s)' in (finais[0] if finais else '')
    linhas.append(('VERDE     o harness final com a árvore reposta: '
                   + (finais[0].strip() if finais else 'SEM LINHA FINAL'))
                  + ('' if verdeFinal else ' — VERMELHO!'))
    rel = '\n'.join(linhas) + f'\n\n== MUTAÇÕES 1.3.5: {ok}/{len(muts)} ' \
        'apanhadas · verde final: ' + ('SIM' if verdeFinal else 'NÃO') \
        + ' ==\n'
    VERDICTO.write_text(rel)
    print(rel)
    return 0 if ok == len(muts) and verdeFinal else 1


if __name__ == '__main__':
    sys.exit(main())
