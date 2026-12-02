#!/usr/bin/env python3
"""A CURVA do stress de 200 (docs/RELATORIO-1.2.4.4.md §2): o CSV que o
c33_virtual escreveu vira a figura do relatório — 4 métricas + a nota das
constantes (fila=1, threads=1). Fonte ÚNICA: stress-curve.csv."""
import matplotlib.font_manager as fm
fm.fontManager.addfont('/usr/share/fonts/truetype/chinese/NotoSansSC-Regular.ttf')
fm.fontManager.addfont('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')
import matplotlib.pyplot as plt
plt.rcParams['font.sans-serif'] = ['Noto Sans SC', 'DejaVu Sans']
plt.rcParams['axes.unicode_minus'] = False

import csv

rows = []
with open('stress-curve.csv') as fh:
    for r in csv.DictReader(fh):
        rows.append({k: float(v) for k, v in r.items()})

passos = [int(r['passo']) for r in rows]
fig, axs = plt.subplots(2, 2, figsize=(10, 6.4), constrained_layout=True)

a = axs[0][0]
a.plot(passos, [r['frame_ms_avg'] for r in rows], 'o-', color='#2b6cb0',
       label='média')
a.plot(passos, [r['frame_ms_max'] for r in rows], 's--', color='#c05621',
       label='máx', alpha=.75)
a.set_title('Tempo do frame da engine (ms)')
a.set_xlabel('passo (200 no total)')
a.legend(loc='lower right', fontsize=8)
a.grid(alpha=.3)

b = axs[0][1]
b.plot(passos, [r['toque_ms_avg'] for r in rows], 'o-', color='#2f855a',
       label='média')
b.plot(passos, [r['toque_ms_max'] for r in rows], 's--', color='#9b2c2c',
       label='máx', alpha=.75)
b.set_title('Latência do «toque aceite» (ms)\n(comando → o snapshot reflete)')
b.set_xlabel('passo')
b.legend(loc='lower right', fontsize=8)
b.grid(alpha=.3)

c = axs[1][0]
c.plot(passos, [r['undo'] for r in rows], 'o-', color='#6b46c1')
c.set_title('Entradas retidas no undo (os 2 stacks)')
c.set_xlabel('passo')
c.set_ylim(0, 140)
c.axhline(128, color='#9b2c2c', ls=':', lw=1)
c.text(20, 132, 'teto de desenho 2×64 — satura, não cresce', fontsize=8,
       color='#9b2c2c')
c.grid(alpha=.3)

d = axs[1][1]
d.plot(passos, [r['vmrss_kb'] / 1024.0 for r in rows], 'o-', color='#2c7a7b')
d.set_title('Memória do processo (VmRSS, MB)')
d.set_xlabel('passo')
d.grid(alpha=.3)

fig.suptitle('Stress de 200 na bridge (criar/apagar/desfazer/refazer/'
             'selecionar × Player+luz+WorldEnvironment) — c33_virtual\n'
             'constantes em TODO o stress: pico da fila = 1 · threads = 1 '
             '(o hospedeiro) · 1128 checks verdes', fontsize=10)
out = '/home/z/my-project/download/stress-1.2.4.4-curva.png'
fig.savefig(out, dpi=130)
print('figura:', out)

# a verificação da figura (não-branca)
from PIL import Image
im = Image.open(out).convert('L')
h = im.histogram()
print(im.size, 'não-branco:', round(1 - h[255] / sum(h), 4))
