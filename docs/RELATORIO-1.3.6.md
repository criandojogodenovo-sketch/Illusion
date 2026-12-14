# RELATORIO-1.3.6.md — A DENSIDADE E O LAYOUT DO EDITOR

**versionCode 201 · versionName '1.3.6'** (o gate R-015 afere o par
build.gradle ↔ relatório). A PARTE B do prompt dos três releases: o
**audit dp em 800×360 dp**, a **escala única de design tokens**, a **fila
do dock com glifo + rótulo curto**, o **«Definições» que vira engrenagem
de painel**, o **dock no orçamento 38%/160dp** e o **Inspector compacto**
— tudo SEM tocar no boot e na janela de Play; água, vegetação e corda
seguem estacionadas.

- **(B1) a ESCALA ÚNICA** — os tokens de densidade vivem no
  `IllusionDims` (4/8/12 · linhas 32/34 · toque 40 · ícones 20/24) e o
  ESPELHO C++ `ui/ChromeDims.h` (GL-free) é pinado pela FASE 1.3.6 do
  c33_virtual;
- **(B2) a fila do dock** — GLIFO + RÓTULO CURTO + rolagem horizontal +
  indicador de 2dp (o «Á…» truncado do print morre: o glifo diz o que as
  letras não alcançam no 800×360dp);
- **(B3) o «Definições» vira ENGRENAGEM** — o separador «Definições do
  Projeto» SAIU da fila (6 separadores ficam); a engrenagem no FIM da fila
  abre o PAINEL flutuante de definições (o cabeçalho titleLarge que comia o
  dock inteiro do print morre);
- **(B4) o Inspector e a Consola compactos** — o campo M3 de ~56dp desce
  à banda 32dp (contentPadding + defaultMinSize), o filtro da Consola
  perde o label que engordava;
- **(B5) o orçamento do dock INTACTO** — o clamp R-088 segue (teto
  corpo−160dp, default 38%): a 1.3.6 não mexe no invariante, AFIRMA-o
  com pins no 800×360dp e no 1600×720 px.

## §1 O AUDIT dp no 800×360dp (ficheiro:linha — a régua do dono)

O ecrã do dono é **800×360 dp** (o print 1.3.4 é 1600×720 px a 2x — a
FASE 1.3.6 afere os DOIS). O ORÇAMENTO vertical:

| Elemento | Medida | Ficheiro:linha |
|---|---|---|
| a barra de TOPO | 46dp | `IllusionTheme.kt:190` (topBarH) · o botão 40dp `EditorTopBar.kt:62` |
| a barra de ESTADO | 22dp | `IllusionTheme.kt:191` (statusH) |
| O CORPO | **292dp** | 360 − 46 − 22 (o `auditBodyDp` do `ChromeDims.h`) |
| a pega do dock | 12dp | `EditorOverlay.kt:1344` (HDragHandle) · `DockBudget.h` (CHROME 42) |
| a FILA do dock | 30dp | `IllusionTheme.kt:201` · `EditorOverlay.kt:1186` |
| o dock ABERTO | default **110,96dp** (38% do corpo) | `EditorHeightBudget.kt:25,29` · `DockBudget.h` |
| o TETO do dock | corpo−160 = **132dp** | `EditorHeightBudget.kt:20,59` · `DockBudget.h` |
| a VIEWPORT mínima | **≥160dp** (fica ≈181dp com o dock no default) | `EditorHeightBudget.kt:20` |

As LARGURAS no 800dp (`EditorMeasure` · o espelho `ChromeDims.h`):

| Elemento | Medida no 800dp | Ficheiro:linha |
|---|---|---|
| a HIERARQUIA | 20% coerce ao piso **160dp** | `EditorOverlay.kt:106-108` (HIER_PCT/MIN/MAX) |
| o INSPECTOR | 24% = **192dp** | `EditorOverlay.kt:112-114` (INSP_PCT/MIN/MAX) |
| a VIEWPORT do meio | **428dp ≥ 50%** do 800 | `EditorOverlay.kt:116` (VIEWPORT_MIN_PCT) |

A ESCALA ÚNICA de densidade (o B1 — a tabela de tokens):

| Token | Valor | Ficheiro:linha | Onde se aplica |
|---|---|---|---|
| espaço de ZONA | **4dp** | `IllusionTheme.kt:215` | glifo↔rótulo da fila do dock (`IllusionPanels.kt:225`) |
| espaço entre irmãos | **8dp** | `IllusionTheme.kt:217` | o padding horizontal do campo (`InspectorPanel.kt:643`) |
| espaço de secção | **12dp** | `IllusionTheme.kt:219` | a margem dos painéis (`InspectorPanel.kt:949`) |
| linha COMPACTA | **32dp** | `IllusionTheme.kt:221` | secção colapsável (`IllusionPanels.kt:127`), cabeçalho de componente (`InspectorPanel.kt:339`), campo (`InspectorPanel.kt:648`) |
| linha PADRÃO | **34dp** | `IllusionTheme.kt:223` | cabeçalho dos painéis (`InspectorPanel.kt:948`), filtro da Consola (`ConsolePanel.kt:195`) |
| alvo de TOQUE | **≥40dp** | `IllusionTheme.kt:225` | botão da barra (`EditorTopBar.kt:62`), largura do separador (`IllusionPanels.kt:207`) |
| ícone em FILA | **20dp** | `IllusionTheme.kt:227` | glifo do separador (`IllusionPanels.kt:232`), a lupa do filtro (`ConsolePanel.kt:186`) |
| ícone de BOTÃO | **24dp** | `IllusionTheme.kt:229` | a engrenagem do dock (`EditorOverlay.kt:1321`) |
| 3 níveis de TEXTO | **11/13/20sp** | `IllusionTheme.kt:172,152,141` | label/body/title — o `ChromeDims.h` espelha |

## §2 O que foi implementado

### B1 — A ESCALA ÚNICA (os design tokens de densidade)

Os tokens nascem no `IllusionDims` (`IllusionTheme.kt:207-229`) e o
ESPELHO C++ `ui/ChromeDims.h` (o molde do `DockBudget.h`: GL-free, só
constantes) vive para o CI afiar — a FASE 1.3.6 do c33_virtual pina os
DOIS lados (a bijeção: SPACE_XS/SM/MD, ROW_COMPACT/STD, TOUCH_MIN,
ICON_SM/MD, TOPBAR/STATUS, DOCK_PEEK/HANDLE, os 3 níveis de texto).

### B2 — A FILA DO DOCK: glifo + rótulo curto + rolagem + indicador

A `MiniTab` (`IllusionPanels.kt:170-174`) carrega o GLIFO (20dp), o
RÓTULO CURTO e o `fullName` (contentDescription — o nome inteiro para a
acessibilidade): «Consola · Desemp. · Anim. · Áudio · Diál. · Assets»
com os glifos `console/speed/timeline/audio/chat/assets` (`IllusionIcons.kt` —
o `speed` mostrador e o `chat` balão são NOVOS). A fila mantém o SCROLL
horizontal e o INDICADOR de 2dp elétrico sob o ativo; cada separador
honra os 40dp de largura de toque (`IllusionPanels.kt:207`). O «Á…»
truncado do print morre (o rótulo curto cabe; o que não couber rola).

### B3 — O «DEFINIÇÕES» VIRA ENGRENAGEM DE PAINEL

O separador «Definições do Projeto» SAIU da fila (6 ficam — a ordem
renumerada: Consola 0 · Desempenho 1 · Animação 2 · Áudio 3 · Diálogos
4 · Assets 5; os índices da barra de topo seguem: `EditorTopBar.kt:139,163`).
A ENGRENAGEM (`DockGearButton` — `EditorOverlay.kt:1311-1324`, o ícone
`settings` a 24dp) vive no FIM da fila (também no peek recolhido) e
abre o PAINEL flutuante das definições (`EditorSettingsWindow` — o MESMO
corpo de sempre, agora em GRANDE por cima em vez de esmagado no dock).
O cabeçalho «Definições» titleLarge que comia o dock inteiro do print
morre com o separador. O acesso da BARRA DE TOPO segue (o botão
«definições» de sempre — `EditorTopBar.kt:142`).

### B4 — O INSPECTOR E A CONSOLA COMPACTOS

O `InspectorField` (`InspectorPanel.kt:625-653`) ganha o
`contentPadding` denso (6dp vertical — o M3 empurrava ~56dp por campo) +
`defaultMinSize(minHeight = rowCompact)` — o campo vive na banda 32dp;
o Inspector de 800×360dp volta a MOSTRAR várias propriedades de uma vez.
O cabeçalho dos painéis desce ao `rowStd` 34dp (`InspectorPanel.kt:948`).
O FILTRO da Consola (`ConsolePanel.kt:171-196`) perde o `label` (que
engordava o campo — o `placeholder` ocupa o lugar sem altura extra) e
ganha o contentPadding + o `rowStd`.

### B5 — O ORÇAMENTO DO DOCK (afirmado, não mudado)

O clamp R-088 segue intacto (`EditorHeightBudget.kt` — o gate 1.3.6-B5
afere): teto = corpo−160dp (a viewport mínima manda), default = 38% do
corpo, o teto absoluto 80%. A FASE 1.3.6 pina os números no ecrã do dono:
corpo 292dp → default **110,96dp** (221,9px a 2x) → viewport ≈181dp ≥
160dp com o dock ABERTO no default; o teto 132dp.

## §3 Provas (o que o harness AFERE)

- **FASE 1.3.6 NOVA no c33_virtual** (44 checks; **1602/0 verde**): as
  constantes do ESPELHO `ChromeDims.h` (a escala 4/8/12 · 32/34 · 40 ·
  20/24 · 46/22/30/12 · 11/13/20), o orçamento no 800×360dp (corpo 292,
  default 110,96, teto 132, viewport ≈181 ≥ 160, o 2x 221,9px), as
  larguras no 800dp (hier 160/insp 192/viewport 428 ≥ 50%) e os PINS DE
  FONTE nos Kotlin (os tokens, a MiniTab com glifo+scroll+indicador, os
  6 separadores SEM «Definições», a engrenagem, o campo de 32dp, o
  filtro com placeholder, os índices renumerados).
- **GATE ESTRUTURAL NOVO no CI** (`scripts/check_136_densidade_layout.py`
  — 20 asserções; registado no `release.yml`): a escala nos tokens +
  o espelho C++, a fila com glifo/rótulo/scroll/indicador, os 6
  separadores sem «Definições», a engrenagem do dock, o campo de 32dp, o
  orçamento intacto.
- **MUTAÇÕES M-1..M-8 vermelho→repôr→verde** (8/8 —
  `scripts/mutations_136.py`): a linha volta a 54dp (M-1), o toque cai a
  24dp (M-2), a viewport mínima cai a 60dp (M-3 — o dock comeria o ecrã),
  o rowStd do Kotlin volta a 54dp (M-4), o glifo perde o token (M-5), o
  «Definições do Projeto» volta à fila (M-6), a engrenagem abre nada
  (M-7) e o campo perde o contentPadding (M-8) — CADA UM parte o pin
  esperado (FASE ou gate).
- **Suite core**: verde no CI (o árbitro); docs-lint/STATE/CODEMAP
  verdes (corridos locais antes do push).

## §4 O que o harness NÃO prova (a declaração honesta)

1. **O pixel do Compose** — o contentPadding do M3 render um campo ~32dp
   é COMPORTAMENTO da lib; o número final no ecrã do C33 é do dono (a
   lista §5).
2. **A altura REAL do dock por separador** — os clamps são afervel
   (C++/Kotlin espelhados); o arrasto da pega no C33 é do dono.
3. **A legibilidade dos rótulos curtos** — «Desemp.», «Anim.»,
   «Diál.» são ESCOLHA (o nome inteiro vive no contentDescription e no
   print do dono se confirma).

## §5 A lista de verificação no C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.5 (a assinatura é a mesma — não
   desinstalar).
2. **O dock** → a fila mostra **GLIFO + rótulo curto** («Consola ·
   Desemp. · Anim. · Áudio · Diál. · Assets») — SEM «Á…» truncado; a
   fila ROLA se não couber; o ativo tem o traço elétrico por baixo.
3. **A engrenagem no FIM da fila** → abre o **painel flutuante das
   Definições** (o MESMO de sempre, em GRANDE) — o dock NÃO tem mais o
   separador «Definições do Projeto».
4. **O Inspector** → os campos de texto/valor vivem na banda 32-36dp
   (secções inteiras visíveis de uma vez — «campos demasiado grandes»
   morto).
5. **A Consola** → o filtro «filtrar» compacto (uma linha de altura
   ~34dp — o label que engordava saiu).
6. **A pega do dock** → arrastar até ao TETO: a viewport do jogo NUNCA
   desce abaixo de ~160dp (no C33 o dock para nos 132dp — corpo−160).
7. **A Hierarquia/Inspector** → as larguras de sempre (160/192dp no
   ecrã de 800dp — sem mudança da 1.3.5).
8. (Se algo falhar) **a Consola com o filtro «bridge»** → as linhas
   «editor:» dizem o que a engine fez — mandar o print ao agente.

## §6 Ficheiros tocados

```
app/src/main/java/vv/goni/editor/IllusionTheme.kt   (os tokens de densidade 1.3.6 NO IllusionDims)
app/src/main/java/vv/goni/editor/IllusionIcons.kt   (os glifos speed/chat NOVOS da fila)
app/src/main/java/vv/goni/editor/IllusionPanels.kt  (a MiniTab + a fila com glifo/scroll/indicador + o trailing)
app/src/main/java/vv/goni/editor/EditorOverlay.kt   (os 6 DockTabs + a ENGRENAGEM + os ramos renumerados)
app/src/main/java/vv/goni/editor/EditorTopBar.kt    (os índices do dock renumerados)
app/src/main/java/vv/goni/editor/InspectorPanel.kt (o campo compacto 32dp + o cabeçalho rowStd)
app/src/main/java/vv/goni/editor/ConsolePanel.kt   (o filtro compacto com placeholder)
app/src/main/cpp/ui/ChromeDims.h                   (o ESPELHO C++ da escala — NOVO, GL-free)
tests/c33_virtual.cpp                              (a FASE 1.3.6 — 44 checks)
scripts/check_136_densidade_layout.py              (o gate ESTRUTURAL NOVO no CI)
.github/workflows/release.yml                      (o passo do gate 1.3.6)
app/build.gradle                                   (vc 201 · 1.3.6)
STATE.md · CODEMAP.md                              (os índices, no MESMO commit)
```
