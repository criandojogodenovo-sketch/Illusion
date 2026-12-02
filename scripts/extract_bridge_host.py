#!/usr/bin/env python3
"""1.2.4.4 — extrai a fiação da Host da bridge do android_main para uma
função própria (installEditorBridgeHost): o android_main E o harness do
stress do c33_virtual chamam a MESMA instalação — zero duplicação de
fiação (a fonte única é a regra da casa)."""
import sys

PATH = 'app/src/main/cpp/platform/main.cpp'
src = open(PATH, encoding='utf-8').read().split('\n')

i_host = next(i for i, l in enumerate(src) if l == '        bridge::Host bh;')
i_open = i_host - 1
assert src[i_open] == '    {', src[i_open]
i_install = next(i for i, l in enumerate(src) if l == '        bridge::install(bh);')
i_close = i_install + 1
assert src[i_close] == '    }', src[i_close]
# o comentário que abre o bloco (as linhas '    // ILLUSION 1.0.0 (STAGE 1)…')
i_com = i_open
while src[i_com - 1].startswith('    //'):
    i_com -= 1
comment = src[i_com:i_open]
block = src[i_open + 1:i_close]          # sem as chavetas do bloco
assert 'bridge::Host bh;' in block[0] or 'Host bh;' in block[0]


def dedent4(lines):
    out = []
    for l in lines:
        if l.startswith('    '):
            out.append(l[4:])
        else:
            out.append(l)
    return out


i_am = next(i for i, l in enumerate(src) if l.startswith('void android_main('))
func = ['// ---------------------------------------------------------------------------',
        '// 1.2.4.4 — A INSTALAÇÃO DA PONTE EDITOR↔ENGINE (extraída do android_main):',
        '// o c33_virtual do STRESS de 200 precisa da MESMA fiação SEM duplicar —',
        '// android_main e o harness chamam ESTA função (a única fonte da Host).',
        '// ---------------------------------------------------------------------------',
        'static void installEditorBridgeHost() {']
func += dedent4(comment)
func += dedent4(block)
func += '}'
func += ''

call = ['    // ILLUSION 1.0.0 (STAGE 1) — a ponte editor↔engine: a MESMA instalação',
        '    // do device (installEditorBridgeHost — extraída na 1.2.4.4 para o',
        '    // stress do c33_virtual usar a fiação REAL sem duplicar nada)',
        '    installEditorBridgeHost();']

out = src[:i_com] + call + src[i_close + 1:]
out = out[:i_am] + func + out[i_am:]
open(PATH, 'w', encoding='utf-8').write('\n'.join(out))
print('extraído: comentário %d linhas + bloco %d linhas → função antes do android_main'
      % (len(comment), len(block)))
