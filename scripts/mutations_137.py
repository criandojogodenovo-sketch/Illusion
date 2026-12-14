#!/usr/bin/env python3
"""scripts/mutations_137.py — 1.3.7: as PROVAS DE MUTAÇÃO da bateria
M-1..M-8 do RELATORIO-1.3.7.md §3 (o molde do mutations_135/136: a árvore
NUNCA se toca com git — patch em memória → pin → reposição → veredicto).

CADA mutação simula a REGRESSÃO do print do dono («rectângulos VAZIOS»,
«os novos EMPILHAM») e o PIN (FASE 1.3.7 do c33_virtual ou o gate
check_137) tem de FICAR VERMELHO:

  M-1 o elemento novo nasce QUADRADO (sem raio)  → FASE 37.1 (rebuild+run)
  M-2 a cascata morre (o empilhar volta)         → FASE 37.2 (rebuild+run)
  M-3 o PNG do preview não viaja no snapshot     → FASE 37.1 (rebuild+run)
  M-4 o preview desenha NADA (árvore vazia)      → FASE 37.1 (rebuild+run)
  M-5 o raio não desenha (quadrado de novo)      → FASE 37.1 (rebuild+run)
  M-6 o blit do bitmap morre no Canva            → gate check_137
  M-7 o snap de 15° morre                        → gate check_137
  M-8 a âncora não publica (ax/ay)               → gate check_137

O veredicto sai no stdout e em /tmp/mut/mutations_137-veredicto.txt.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
CPP = ROOT / 'app/src/main/cpp'
GATE = ROOT / 'scripts/check_137_canva_estilos.py'
VERDICTO = pathlib.Path('/tmp/mut/mutations_137-veredicto.txt')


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
        Mut('M-1 o novo nasce QUADRADO',
            CPP / 'ui/UiEditor.cpp',
            'UiCanvas::elementDefaultStyles(k, ctl->elem.radius, '
            'ctl->elem.inset);',
            '// mut: nasce sem cara',
            'FASE 37.1', '37.1 o botão NOVO nasce com o RAIO'),
        Mut('M-2 a cascata morre',
            CPP / 'ui/UiEditor.cpp',
            'cascadePosFromSiblings(scene, root, h, ctl->elem);',
            '// mut: empilha de novo',
            'FASE 37.2', '37.2 SEM seleção a CASCATA desloca'),
        Mut('M-3 o PNG não viaja',
            CPP / 'editor-bridge/EditorBridge.cpp',
            'put(pv, "png", jstr(S.uiPreviewB64));',
            '// mut: o png nunca viaja',
            'FASE 37.1', '37.1 o PNG base64 VIAJA'),
        Mut('M-4 o preview desenha nada',
            CPP / 'ui/UiRuntime.cpp',
            'u32 drawUiTreePreview(UiContext& uictx, const Scene& scene,'
            ' f32 sw, f32 sh,\n'
            '                      const safe::Insets& ins, f32 targetW) {',
            'u32 drawUiTreePreview(UiContext& uictx, const Scene& scene,'
            ' f32 sw, f32 sh,\n'
            '                      const safe::Insets& ins, f32 targetW) {\n'
            '    return 0;   // mut: nada desenhado',
            'FASE 37.1', '37.1 o CENTRO do botão é o FILL'),
        Mut('M-5 o raio não desenha',
            CPP / 'ui/UiRuntime.cpp',
            'const bool rounded = e.radius > 0.0f;',
            'const bool rounded = false;   // mut: quadrado de novo',
            'FASE 37.1', '37.1 o CANTO (1,1) é o BG'),
        Mut('M-6 o blit do bitmap morre',
            KT / 'UiWorkspace.kt',
            'preview.asImageBitmap(),',
            'null,   // mut: sem blit',
            'gate 137', 'o Canva não BLITA o bitmap'),
        Mut('M-7 o snap de 15° morre',
            KT / 'UiWorkspace.kt',
            'kotlin.math.round(rot / 15f) * 15f',
            'rot',
            'gate 137', 'a rotação do Canva não SNAPA'),
        Mut('M-8 a âncora não publica',
            CPP / 'editor-bridge/EditorBridge.cpp',
            'put(it, "ax", jnum(ax));\n'
            '                        put(it, "ay", jnum(ay));',
            '// mut: sem âncora',
            'gate 137', 'a bridge não publica o PONTO de âncora'),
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
            verde = 'GATE 1.3.7 VERDE' in run_gate()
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
    rel = '\n'.join(linhas) + f'\n\n== MUTAÇÕES 1.3.7: {ok}/{len(muts)} ' \
        'apanhadas · verde final: ' + ('SIM' if verdeFinal else 'NÃO') \
        + ' ==\n'
    VERDICTO.write_text(rel)
    print(rel)
    return 0 if ok == len(muts) and verdeFinal else 1


if __name__ == '__main__':
    sys.exit(main())
