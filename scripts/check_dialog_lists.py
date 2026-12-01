#!/usr/bin/env python3
"""R-077 (docs/REGRESSOES.md) — a lista de um diálogo NUNCA colapsa a 0px.

A lição da 1.2.4.1: o slot `text` do AlertDialog do material3 pesa
weight(1f, fill=false) — o conteúdo wrap-content dentro dele media a
LazyColumn do «Criar TIC» a 0dp no C33 paisagem (800x360dp) quando a
sobra depois do chrome e do campo era ≤ 0 (o heightIn(max=420) da
1.2.3 e o weight(fill=false) da 1.2.4.1 eram ESTRUTURALMENTE INERTES:
um último filho com weight(fill=false) mede o mesmo que sem weight).
Este gate afere a ESTRUTURA que garante a altura — altura de lista
não se promete em runtime, garante-se por construção:

  (1) um diálogo com lista NÃO vive no host M3 (material3.AlertDialog
      ou EditorAlertDialog) — vive no Dialog próprio com Surface de
      altura definida (o padrão do AddComponentDialog);
  (2) cada LazyColumn desses diálogos leva weight(1f[, fill = true]) —
      a fatia garantida da altura definida, nunca um wrap-content;
  (3) no CreateTicDialog (a reparação 1.2.4.2): o chão
      heightIn(min >= 140.dp) na lista e imePadding() no corpo (o
      teclado nunca cobre o diálogo).

Âmbito: os diálogos-com-lista vivem em ficheiros *Dialog.kt; as listas
dos painéis (hierarquia/assets) vivem nos painéis com weight próprio e
não passam por aqui. Aceita uma raiz opcional (argv[1]) para as provas
de mutação (M-77A/M-77B no RELATORIO-1.2.4.2.md §6).
"""
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '.'
DIALOG_DIR = os.path.join(ROOT, 'app', 'src', 'main', 'java', 'vv', 'goni', 'editor')

# a janela de código depois de «LazyColumn(» onde o modificador da
# lista tem de viver (as cadeias atuais medem ~150 chars; 400 dá folga)
WINDOW = 400


def dialog_files():
    for name in sorted(os.listdir(DIALOG_DIR)):
        if not name.endswith('Dialog.kt') or name == 'EditorAlertDialog.kt':
            continue
        path = os.path.join(DIALOG_DIR, name)
        with open(path, encoding='utf-8') as fh:
            src = fh.read()
        if 'LazyColumn(' in src:
            yield name, src


def main():
    violations = []
    checked = 0
    for name, src in dialog_files():
        checked += 1
        # (1) o host que estrangula: o slot text do M3 pesa weight(fill=false)
        if re.search(r'\bEditorAlertDialog\(', src) or 'material3.AlertDialog' in src:
            violations.append(
                f'{name}: a lista vive no host M3 (EditorAlertDialog/AlertDialog) — '
                'o slot text pesa weight(1f, fill=false) e o wrap-content dentro '
                'dele mediu 0dp no C33 paisagem (a causa da 1.2.4.1)'
            )
        # (2)+(3): cada lista — a fatia garantida; no CreateTic o chão e o ime
        for m in re.finditer(r'LazyColumn\(', src):
            window = src[m.end():m.end() + WINDOW]
            tag = f'{name} (LazyColumn a +{m.start()})'
            if not re.search(r'\.weight\(1f(?:, fill = true)?\)', window):
                violations.append(
                    f'{tag}: SEM weight(1f, fill = true) — a fatia garantida da '
                    'altura definida é o que impede a lista de medir 0dp'
                )
            if name == 'CreateTicDialog.kt':
                hm = re.search(r'\.heightIn\(min = (\d+)\.dp', window)
                if not hm or int(hm.group(1)) < 140:
                    violations.append(
                        f'{tag}: SEM o chão heightIn(min = 140.dp) — com N itens '
                        'a lista tem de EXIGIR pelo menos 140dp'
                    )
        if name == 'CreateTicDialog.kt' and '.imePadding()' not in src:
            violations.append(
                f'{name}: SEM imePadding() — o teclado pode cobrir o diálogo'
            )
    if violations:
        print('dialog-lists: VERMELHO — a altura das listas de diálogo não está garantida:')
        for v in violations:
            print('  - ' + v)
        return 1
    print(
        f'dialog-lists: VERDE — {checked} diálogo(s) com lista, altura garantida '
        'por estrutura (host próprio + weight(fill=true) + chão/ime)'
    )
    return 0


if __name__ == '__main__':
    sys.exit(main())
