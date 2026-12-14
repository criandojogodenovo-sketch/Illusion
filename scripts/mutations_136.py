#!/usr/bin/env python3
"""scripts/mutations_136.py — 1.3.6: as PROVAS DE MUTAÇÃO da bateria
M-1..M-8 do RELATORIO-1.3.6.md §3 (o molde do mutations_135.py: a árvore
NUNCA se toca com git — patch em memória → pin → reposição → veredicto).

CADA mutação simula a REGRESSÃO do print do dono («botões/campos demais
grandes», «Á…», o «Definições» comendo o dock) e o PIN (FASE 1.3.6 do
c33_virtual ou o gate check_136) tem de FICAR VERMELHO:

  M-1 a linha compacta volta a 54dp               → gate check_136
  M-2 o alvo de toque cai a 24dp                  → gate check_136
  M-3 a viewport mínima cai a 60dp (o dock come)   → FASE 36.2 (rebuild+run)
  M-4 o rowStd do Kotlin volta a 54dp              → gate check_136
  M-5 o glifo perde o token (14dp duro)            → gate check_136
  M-6 o «Definições do Projeto» volta à fila       → gate check_136
  M-7 a engrenagem abre nada                       → gate check_136
  M-8 o campo perde o contentPadding               → gate check_136

O veredicto (vermelho→repôr→verde) sai no stdout e em
/tmp/mut/mutations_136-veredicto.txt.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
CPP = ROOT / 'app/src/main/cpp'
GATE = ROOT / 'scripts/check_136_densidade_layout.py'
VERDICTO = pathlib.Path('/tmp/mut/mutations_136-veredicto.txt')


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


def dock_gear_old(overlay: str) -> str:
    """M-7: a engrenagem do DOCK abre nada — o onSettings da CHAMADA do
    EditorBottomDock (DEPOIS do onAudioWindow) vaza; o da barra de topo
    (outra chamada, antes) fica — o gate afera a do DOCK. O ALVO devolve o
    trecho DESDE a âncora onAudioWindow ATÉ ao onSettings do dock (único
    no ficheiro — o replace(1) do patch não pode trocar o da barra de
    topo, que vive ANTES da âncora)."""
    ini = overlay.find(
        'onAudioWindow = { layout.window = WorkspaceWindow.AUDIO },')
    pos = overlay.find('onSettings = { settingsOpen = true }', ini)
    assert ini >= 0 and pos >= 0, 'M-7: a chamada do dock não está no fonte'
    return overlay[ini:pos + len('onSettings = { settingsOpen = true }')]


def dock_gear_new(overlay: str) -> str:
    """a cura M-7: o trecho com o onSettings do dock VAZIO."""
    return dock_gear_old(overlay).replace(
        'onSettings = { settingsOpen = true }', 'onSettings = { }')


def main() -> int:
    VERDICTO.parent.mkdir(parents=True, exist_ok=True)
    overlay_path = KT / 'EditorOverlay.kt'
    overlay_src = overlay_path.read_text()
    muts = [
        Mut('M-1 a linha compacta volta a 54dp',
            KT / 'IllusionTheme.kt',
            'val rowCompact = 32.dp', 'val rowCompact = 54.dp',
            'gate 136', 'o token rowCompact = 32.dp'),
        Mut('M-2 o alvo de toque cai a 24dp',
            KT / 'IllusionTheme.kt',
            'val touchMin = 40.dp', 'val touchMin = 24.dp',
            'gate 136', 'o token touchMin = 40.dp'),
        Mut('M-3 a viewport mínima cai a 60dp',
            CPP / 'ui/DockBudget.h',
            'constexpr f32 VIEWPORT_MIN_DP = 160.0f;',
            'constexpr f32 VIEWPORT_MIN_DP = 60.0f;',
            'FASE 36.2', 'o TETO do dock é corpo − 160'),
        Mut('M-4 o rowStd volta a 54dp',
            KT / 'IllusionTheme.kt',
            'val rowStd = 34.dp', 'val rowStd = 54.dp',
            'gate 136', 'o token rowStd = 34.dp'),
        Mut('M-5 o glifo perde o token',
            KT / 'IllusionPanels.kt',
            'modifier = Modifier.size(IllusionDims.iconSm),',
            'modifier = Modifier.size(14.dp),',
            'gate 136', 'a fila não usa os tokens iconSm/touchMin'),
        Mut('M-6 o «Definições do Projeto» volta à fila',
            overlay_path,
            'MiniTab(IllusionIcons.assets, "Assets"),',
            'MiniTab(IllusionIcons.assets, "Assets"),\n'
            '    MiniTab(IllusionIcons.settings, "Definições", '
            '"Definições do Projeto"),',
            'gate 136', '«Definições do Projeto» ainda vive na fila'),
        Mut('M-7 a engrenagem abre nada',
            overlay_path,
            dock_gear_old(overlay_src), dock_gear_new(overlay_src),
            'gate 136', 'a engrenagem do DOCK não abre o painel'),
        Mut('M-8 o campo perde o contentPadding',
            KT / 'InspectorPanel.kt',
            'contentPadding = PaddingValues(\n'
            '            horizontal = IllusionDims.spaceSm,\n'
            '            vertical = IllusionDims.spaceXs + 2.dp,\n'
            '        ),\n',
            '',
            'gate 136', 'o campo do Inspector não tem o contentPadding'),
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
        if not m.pin.startswith('FASE'):
            verde = 'GATE 1.3.6 VERDE' in run_gate()
            linhas.append(f'REPOSTO   {m.nome} — '
                          + ('gate VERDE de novo' if verde else
                             'gate AINDA VERMELHO (reposição falhou!)'))
            if not verde:
                ok -= 1
    build()
    out = run_harness()
    finais = [l for l in out.splitlines() if 'C33 VIRTUAL:' in l]
    verdeFinal = '0 falha(s)' in (finais[0] if finais else '')
    linhas.append(('VERDE     o harness final com a árvore reposta: '
                   + (finais[0].strip() if finais else 'SEM LINHA FINAL'))
                  + ('' if verdeFinal else ' — VERMELHO!'))
    rel = '\n'.join(linhas) + f'\n\n== MUTAÇÕES 1.3.6: {ok}/{len(muts)} ' \
        'apanhadas · verde final: ' + ('SIM' if verdeFinal else 'NÃO') \
        + ' ==\n'
    VERDICTO.write_text(rel)
    print(rel)
    return 0 if ok == len(muts) and verdeFinal else 1


if __name__ == '__main__':
    sys.exit(main())
