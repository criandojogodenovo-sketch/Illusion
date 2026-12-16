#!/usr/bin/env python3
"""scripts/mutations_138.py — 1.3.8: as PROVAS DE MUTAÇÃO dos ajustes
F1-F5 do RELATORIO-1.3.8.md §4 (o molde do mutations_135/136/137: a
árvore NUNCA se toca com git — patch em memória → pin → reposição →
veredicto).

CADA mutação simula a REGRESSÃO do print do dono («2.º elemento em
conflito», «0 erro(s) novo(s)» vermelho, o nível '?' na Consola, o
«há 1 d» na lista, o diag sem números) e o PIN tem de FICAR VERMELHO:

  M-1 o jnum volta ao ROOT do uiTree          → gate 1.3.8
  M-2 o optLong volta aos items do uiTree     → gate 1.3.8
  M-3 o guard larga o duplicado               → harness Kotlin
  M-4 o baseline do ack morre                  → gate 1.3.8
  M-5 o índice fixo do nível volta            → gate 1.3.8
  M-6 o parse do nível volta ao índice fixo    → harness Kotlin
  M-7 o onResume morre                         → gate 1.3.8
  M-8 as linhas «diag» saem do Desempenho     → gate 1.3.8

O veredicto sai no stdout e em /tmp/mut/mutations_138-veredicto.txt.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KT = ROOT / 'app/src/main/java/vv/goni/editor'
JAVA = ROOT / 'app/src/main/java/vv/goni'
CPP = ROOT / 'app/src/main/cpp'
GATE = ROOT / 'scripts/check_138_fixes_c33.py'
VERDICTO = pathlib.Path('/tmp/mut/mutations_138-veredicto.txt')


def run_gate() -> subprocess.CompletedProcess:
    return subprocess.run(['python3', str(GATE)], cwd=ROOT,
                          capture_output=True, text=True)


def run_kotlin() -> subprocess.CompletedProcess:
    return subprocess.run(['bash', str(ROOT / 'scripts/test_overlay_diag.sh')],
                          cwd=ROOT, capture_output=True, text=True)


class Mut:
    def __init__(self, nome, ficheiro, old, new, pin):
        self.nome, self.f, self.old, self.new = nome, ficheiro, old, new
        self.pin = pin   # 'gate' ou 'kt'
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
        # F1 — a bridge volta ao número (o %.9g colide os slots vizinhos)
        Mut('M-1 o jnum volta ao ROOT do uiTree',
            CPP / 'editor-bridge/EditorBridge.cpp',
            'put(uiT, "root", handleJson(tv.root));',
            'put(uiT, "root", jnum(4294967300.0));   // mut: colide',
            'gate'),
        # F1 — o Kotlin volta ao optLong (o handle arredondado)
        Mut('M-2 o optLong volta aos items do uiTree',
            KT / 'EditorClient.kt',
            'val handle = guard.accept(it.opt("h"))\n'
            '                                ?: return@mapNotNull null',
            'val handle = it.optLong("h", 0L)',
            'gate'),
        # F1 — o guard larga o duplicado (dois acesos «em conflito»)
        Mut('M-3 o guard larga o duplicado',
            KT / 'EditorListIdentity.kt',
            'if (!seen.add(handle)) return null',
            'seen.add(handle)   // mut: o duplicado passa',
            'kt'),
        # F2 — o baseline morre (o «0 erro(s)» vermelho volta)
        Mut('M-4 o baseline do ack morre',
            KT / 'EditorClient.kt',
            'if (_consoleAck.value == -1L) {\n'
            '                                _consoleAck.value = next.consoleErrors\n'
            '                            }',
            '// mut: sem o baseline do 1.º snapshot',
            'gate'),
        # F3 — o índice fixo do nível volta ao ConsoleLine
        Mut('M-5 o índice fixo do nível volta',
            KT / 'EditorClient.kt',
            'val level: Char get() = parseConsoleLevel(raw)',
            "val level: Char get() = if (raw.length > 11 && raw[11] == '/') "
            "raw[10] else '?'",
            'gate'),
        # F3 — o parse volta ao índice fixo (o '?' de sempre)
        Mut('M-6 o parse do nível volta ao índice fixo',
            KT / 'ConsoleWire.kt',
            "var slash = raw.indexOf('/', 6)   // 6 = a data «MM-DD » já passou",
            'var slash = 19   // mut: índice fixo de novo',
            'kt'),
        # F4 — o onResume morre (o «há 1 d» fica)
        Mut('M-7 o onResume morre',
            JAVA / 'ProjectManagerActivity.kt',
            'override fun onResume() {',
            'private fun onResumeMorto() {   // mut: nunca chamado',
            'gate'),
        # F5 — as linhas «diag» saem do Desempenho
        Mut('M-8 as linhas «diag» saem do Desempenho',
            KT / 'EditorOverlay.kt',
            '"diag útil" to "${EditorDiag.usefulW.roundToInt()}'
            '×${EditorDiag.usefulH.roundToInt()} dp",',
            '// mut: sem o diag do orçamento',
            'gate'),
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
            if m.pin == 'gate':
                r = run_gate()
                apanhado = r.returncode != 0 and 'VERMELHO' in r.stdout
            else:
                r = run_kotlin()
                apanhado = r.returncode != 0
        finally:
            m.restore()
        # a reposição verifica-se com a árvore JÁ reposta
        if m.pin == 'gate':
            verde = 'GATE 1.3.8 VERDE' in run_gate().stdout
        else:
            verde = run_kotlin().returncode == 0
        if apanhado:
            ok += 1
            linhas.append(f'VERMELHO  {m.nome} — o pin {m.pin} APANHOU')
        else:
            linhas.append(f'FURADO    {m.nome} — o pin {m.pin} '
                         f'NÃO apanhou (a mutação escapou!)')
        if not verde:
            ok -= 1
            linhas.append(f'REPOSTO   {m.nome} — AINDA VERMELHO '
                          '(reposição falhou!)')
    # o verde final: os DOIS pins com a árvore reposta
    g = run_gate()
    k = run_kotlin()
    verde_final = ('GATE 1.3.8 VERDE' in g.stdout) and (k.returncode == 0)
    linhas.append(('VERDE     os dois pins finais com a árvore reposta: '
                   + ('GATE VERDE · harness Kotlin VERDE' if verde_final
                      else 'ALGO VERMELHO!')))
    rel = '\n'.join(linhas) + f'\n\n== MUTAÇÕES 1.3.8: {ok}/{len(muts)} ' \
        'apanhadas · verde final: ' + ('SIM' if verde_final else 'NÃO') \
        + ' ==\n'
    VERDICTO.write_text(rel)
    print(rel)
    return 0 if ok == len(muts) and verde_final else 1
if __name__ == '__main__':
    sys.exit(main())
