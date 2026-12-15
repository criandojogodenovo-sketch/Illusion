# ESTUDO-UI-EDITOR.md — 1.3.7: o cromo do editor no C33 (sistema 1)

**versionCode 202 · ramo wip/c33-cjx.** Estudo SÓ DE LEITURA: nada de
código, versão, tag ou release. Objecto: o CROMO do editor em Compose
(topo, Hierarquia, Inspector, dock, Play, diálogos, lista de projectos) e
a ponte para a engine. A UI do jogo (motor C++) vive no
ESTUDO-UI-ELEMENTOS.md; a ferramenta Canva no ESTUDO-UI-CANVA.md.

Método: cada afirmação é PROVADO (ficheiro:linha ou conta feita no código
deste ramo), HIPÓTESE (dedução ainda sem prova) ou NÃO VERIFICADO (só se
confirma no aparelho). Evidência de partida: os prints do dono a 1.3.7 no
Realme C33 (1600×720 px, landscape) e a geometria medida: conteúdo da
app em x=64..1504 e y=96..720 — margem/recorte à esquerda 64 px, barra
de estado no topo 96 px, navegação à direita 96 px.

## §1.1 Os defeitos 1-10 do print — causa e classificação

1. **Dock: separadores e engrenagem cortados.** A fila MiniTab tem 30 dp
   de altura e é `horizontalScroll` numa coluna central de 360 dp
   (IllusionPanels.kt:198-199); o conteúdo (6 separadores ≥40 dp cada +
   o slot da engrenagem de 64 dp ao FIM do scroll — IllusionPanels.kt:
   274-282) excede a largura: as pontas ficam fora do clip e a
   engrenagem só aparece rolando. PROVADO (geometria); o corte exacto dos
   glifos é NÃO VERIFICADO (print). Classificação: **orçamento de
   largura** — a fila herda a largura da coluna da viewport, não do ecrã.
2. **Dock sem altura útil nos corpos.** A 312 dp úteis o corpo é 244 dp e
   o clamp do dock degena no PIN de 84 dp (EditorHeightBudget.kt:59-64);
   o corpo de cada painel fica com 84−12−30 = **42 dp** (DOCK_CHROME_DP
   42 = pega 12 + fila 30 — EditorHeightBudget.kt:15). A 42 dp: Consola
   mostra o filtro (34 dp, ConsolePanel.kt:289) + 1 linha de log
   (ConsolePanel.kt:246); Desempenho ~3 linhas `labelSmall`
   (EditorOverlay.kt:1398-1422); Animação sem selecção cai no EmptyState
   de 34 dp de ícone + 2 textos + 16 dp de padding vertical
   (HierarchyPanel.kt:669-698) — só o ícone cabe; Diálogos/NPCs cortam a
   1.ª linha (linhas de 40 dp — DialogsTab.kt:181). PROVADO (conta).
   Classificação: **orçamento de layout** (o pin 84 comeu o corpo).
3. **Barra da viewport: o leitor «0.» cortado.** O ViewportToolbar é uma
   pílula `clip` + `horizontalScroll` (EditorTopBar.kt:395-401) e o único
   leitor numérico é o valor do snap — `Text(snap.editor.snap.toString())`
   SEM padding de fim (EditorTopBar.kt:470-476). HIPÓTESE: o «0.» do
   print é o snap 0.5 com o último glifo fora do clip (a estrutura do
   clip é PROVADA; o valor exibido é NÃO VERIFICADO no aparelho).
   Classificação: **falta de respiro** no fim da pílula.
4. **Cabeçalho: subtítulo truncado quando o chip de erros aparece.**
   `Row { Column(weight(1f)) { projectLine } · ponto · chip }` — o chip e
   o ponto são medidos SEM weight, a coluna encolhe e o `projectLine`
   («${projectName} · ${sceneName}», EditorTopBar.kt:779-783) cai na
   Ellipsis (276-277). PROVADO (estrutura); os pixéis exactos são
   HIPÓTESE. Classificação: **bug de prioridade de layout** (o rótulo
   identitário perde para o aviso).
5. **Hierarquia: campo grande e «Pesquis…» cortado; sem árvore visível;
   losangos.** O campo é um `OutlinedTextField` M3 SEM override de altura
   (HierarchyPanel.kt:209-229) — ~56 dp nativos, o dobro da linha de 40 dp
   da lista (HierarchyPanel.kt:538; IllusionTheme.kt:194) — e o
   placeholder 11 sp faz Ellipsis na largura de texto que sobra no painel
   a 160 dp de piso. A indentação EXISTE no código: `padding(start = (6 +
   row.depth * 14).dp)` (HierarchyPanel.kt:549) — HIPÓTESE: no print os
   TICs estacionados (Vegetação/Corda/Água) estão todos ao MESMO depth,
   logo a coluna parece plana. Os TICs estacionados caem no fallback
   `"tic"` do ticKind (EditorBridge.cpp:254-272) e recebem o losango
   genérico `IllusionIcons.tic` (IllusionIcons.kt:190-193). PROVADO o
   mecanismo; NÃO VERIFICADO o depth real no aparelho. Classificação:
   **orçamento** (campo M3) + **lacuna de vocabulário** (ícone por tipo).
6. **Contador «0 erro(s) novo(s)» vermelho e a subir sozinho.** O ack
   arranca em **−1** (EditorClient.kt:579): com 0 erros, `0 > −1` é
   verdadeiro → ponto vermelho + chip «0 erro(s) novo(s)»
   (EditorTopBar.kt:284-306) até a Consola ser composta 1× (o ack
   só sobe — 584-586). O contador é o `g_errCount` CUMULATIVO desde o
   boot (EngineLog.cpp:172-177) publicado no snapshot `errors`
   (EditorBridge.cpp:2450); nunca desce. 0→46→123 = linhas E/ novas
   durante o Canva/Play. PROVADO o mecanismo; **quais** E/ dispararam é
   NÃO VERIFICADO (logcat do aparelho). Classificação: **bug lógico**
   (estado inicial) + **contagem cumulativa por desenho**.
7. **Janela de Cenas sobreposta e botões cortados.** O sheet sobe ao teto
   `sheetMax = 0.8×(útil−46) ≈ 213 dp` (SceneManagerDialog.kt:84-101 +
   EditorAlertDialog.kt:14-26); filhos fixos (título+subtítulo+campo ~56+
   botões ~48+ espaçamentos ≈ 170 dp) deixam <45 dp para a lista, cujo
   `heightIn(min=140)` coerce ao máximo disponível — a última linha fica
   colada ao campo «nova cena (3 no projecto)». Cada SceneRow é UM Row
   sem scroll nem ellipsis com 4 TextButtons (SceneManagerDialog.kt:
   248-285) — numa folha apertada os botões traseiros esmagam. PROVADO
   (estrutura); o empolamento exacto é HIPÓTESE (runtime). Classificação:
   **orçamento** + **falta de scroll/ellipsis na linha**.
8. **Play a mostrar o cromo.** Ver §1.4 — o desenho em código COBRE o
   cromo com scrim opaco; o print contradiz, logo há uma causa não
   visível no código desta caixa. Classificação: **NÃO VERIFICADO**.
9. **Lista de projectos «há 1 d» após abrir.** Ver §1.6. Classificação:
   **bug lógico de actualização** (não é de gravação).
10. **O resto funciona.** fps no rodapé (EditorTopBar.kt:869-875),
    «não guardado» (883-889), céu procedural do starter (1.3.2 — STATE.md
    §0). PROVADO por código; a fluidez é do aparelho.

## §1.2 A hipótese 720×312 dp — confirmação e a conta vertical

**CONFIRMAÇÃO (código) e DESMENTIDO (da régua 1.3.6):** em runtime NADA
assume 800×360 — o overlay mede o corpo REAL com `BoxWithConstraints`
depois de consumir `WindowInsets.safeDrawing` UMA vez na raiz
(EditorOverlay.kt:314-331; 334-335); o 800×360 existe só como RÉGUA de
auditoria CI (ChromeDims.h:52-55, `AUDIT_W_DP/AUDIT_H_DP`) e em
comentários. A audição da 1.3.6 (orçamento «38%+160 dp no 800×360»)
portanto afere um ecrã que o aparelho NÃO dá: com os insets do print
(estado 48 dp topo, navegação 48 dp à direita, recorte 32 dp à esquerda,
densidade 2.0) o útil é **720×312 dp** — 48 dp MENOS de altura do que a
régua. HIPÓTESE: os 312 dp (medida do print convertida; código não a
fixa); PROVADO: tudo o que se segue, aplicado a 312.

**A conta vertical a 312 dp (PROVADO, constantes do código):**

| Faixa | dp | Fonte |
|---|---|---|
| Cabeçalho | 46 | IllusionTheme.kt:190 (topBarH) |
| Corpo | 244 | 312−46−22 |
| → dock aberto (pin) | 84 | EditorHeightBudget.kt:59-64 |
| ··· pega + fila | 42 | DOCK_CHROME_DP (EditorHeightBudget.kt:15) |
| ··· corpo do painel | **42** | 84−42 |
| → viewport (coluna central) | **160** | 244−84 = VIEWPORT_MIN_DP |
| Rodapé | 22 | IllusionTheme.kt:191 (statusH) |

A barra da viewport (pílula) NÃO é orçamentada: flutua DENTRO dos 160 dp
da viewport (EditorOverlay.kt:493-502). Na largura: hierarquia 160
(piso HIER_MIN), inspector 180 (INSP_MIN), pegas 20 → viewport 360 dp =
exactamente 50% (VIEWPORT_MIN_PCT, EditorOverlay.kt:105-115).

**Sobrar à viewport: 160×360 dp** — o ecrã real consome o piso inteiro.
Chão do dock (98) > teto (84) é o que PINA o dock; o chão da Consola
(204) «cede à viewport mínima» (EditorHeightBudget.kt:46-49). Teclado:
a raiz consome só `safeDrawing` — SEM `imePadding` (EditorOverlay.kt:
314-331); `windowSoftInputMode` não existe no AndroidManifest; cada
 diálogo trata o IME a si próprio (SceneManagerDialog `.imePadding()`
 :94; CreateTicDialog :102-105; ScriptWorkspace ADJUST_RESIZE :137); a
 VvActivity mede a faixa do IME à mão e empurra para o C++
 (VvActivity.java:615-645).

**Como medir e mostrar a área útil real no Desempenho (PROPOSTA, sem
implementar):** publicar no snapshot os px do corpo (`viewportEcho` já
existe — EditorBridge.cpp:2776) e o `OverlayDiag.heightBudget` já calcula
o orçamento (EditorOverlay.kt:420); o painel Desempenho (EditorOverlay.
kotlin:1398-1422) pode mostrar «útil 720×312 dp · corpo 244 · dock 84 ·
viewport 160×360» lendo esses valores — um passo, um resultado: o dono
vê o número que explica cada print. O OverlayDiagnostics já loga
composeInsets/heightBudget (OverlayDiagnostics.kt) — falta expô-lo no UI.

## §1.3 Mapa completo do layout (quem desenha, quem manda no estado)

| Painel/janela | Desenha | Estado | Dimensão (dp) | Relação com o buraco |
|---|---|---|---|---|
| Barra de topo + trio ▶/⏸/■ + ⋮ | Compose (EditorTopBar.kt:245-336, 832-855) | snapshot bridge | 46 alto | acima do buraco |
| Hierarquia (gaveta esq.) | Compose (HierarchyPanel.kt) | snapshot (hierarchy) | 160 piso | sobrepõe o lado esq. |
| Inspector (gaveta dir.) | Compose (InspectorPanel.kt) | snapshot (inspector) | 180 piso | sobrepõe o lado dir. |
| Viewport 3D (o buraco) | ENGINE C++ (main.cpp, rect publicado) | ViewportGeometry→`viewportRect` | 360×160 | é o buraco |
| Barra da viewport (pílula) | Compose (EditorTopBar.kt:354-572) | snapshot | flutuante | DENTRO do buraco |
| Dock (6 abas + engrenagem) | Compose (IllusionPanels.kt:188-284; corpos: ConsolePanel/Perf/AnimationWorkspace/DialogsTab/AudioTab/AssetsPanel) | snapshot + prefs (dockHeight) | 84/42 | abaixo do buraco |
| Rodapé de estado | Compose (EditorTopBar.kt:863-901) | snapshot | 22 | abaixo |
| Janela de Play | Compose (EditorOverlay.kt:855-975) + ENGINE no buraco | snapshot play | moldura 16+44 | É o buraco em Play |
| Cenas / Criar TIC / AddComponent | Compose (folhas: SceneManagerDialog.kt:84-101 etc.) | comandos bridge | ≤620 largo, ≤80% alto | tampa o buraco |
| Canva «UI — projecto» | Compose (UiWorkspace.kt:208-238) + PNG da engine | árvore uiTree | full-screen | tampa tudo |
| Editor de script | Compose (ScriptWorkspace.kt) | buffer próprio | quase todo | tampa tudo |
| Definições (engrenagem) | Compose (SettingsPage.kt) | prefs locais | janela | tampa parte |
| Hub / lista de projectos | Compose (ProjectManagerActivity.kt) | projects.json | activity própria | fora do editor |

Desenho do ecrã a 720×312 dp (texto, valores PROVADOS §1.2):

```
x=0                hier 160   viewport 360            insp 180    720
┌─────────────────────────────────────────────────────────────────┐46
│ ILLUSION · jirid · sce… · ●0erro(s) │ ▶ ⏸ ■ ⚙ … (11 ícones)     │
├──────────────┬─┬─────────────────────────────────┬─┬────────────┤
│ PESQUIS…     │▌│   VIEWPORT 3D (buraco)         │▌│ Inspector  │
│ (campo M3    │2│   360 × 160 dp                 │0│ 180dp,     │
│  ~56dp alto) │0│   [pílula: play·zoom·«0.»]     │ │ cortado à  │
│ Vegetação◇   │d│   desenhado pela ENGINE        │p│  direita   │
│ Corda◇       │p│                                 │s│            │
│ Água◇        │ │                                 │ │            │
├──────────────┴─┴─────────────────────────────────┴─┴────────────┤12
│ Consola│Desemp.│Anim.│Áudio│Diál.│Assets → (scroll) ⚙         │30
│ [corpo do dock: 42 dp — 1 linha de log / 3 de perf / 1 ícone]   │42
├─────────────────────────────────────────────────────────────────┤22
│ fps 56 · draw 4ms · tris 12k · cena: não guardado               │
└─────────────────────────────────────────────────────────────────┘
```

## §1.4 Play — porque o código ESCONDE o cromo e o print mostra-o

PROVADO (cadeia): «play» → enterPlayMode (main.cpp:7057) → eco
`play.mode` (EditorBridge.cpp:2707, `bh.playMode=&g_editor.playMode`
main.cpp:13100) → decode (EditorClient.kt:901-913) → `if (snap.play.mode)`
monta o PlayWindowOverlay POR ÚLTIMO (EditorOverlay.kt:660-671) → scrim
OPACO em 4 faixas à volta do buraco (EditorOverlay.kt:876-908) — «o que
não é a janela do jogo é o SCRIM SÓLIDO». Input (PROVADO): os toques
nascidos no buraco vão à engine pelo ViewportTouchTracker
(EditorOverlay.kt:1054-1079); o resto é consumido pelo scrim
(`awaitPointerEventScope` — EditorOverlay.kt:906-908); na engine a
conversão para coords locais rejeita o que nasce fora (playwin::toLocal,
main.cpp:677-691 — «o chrome Compose fica com ele»). Stop: «stop» →
composePlayWindowClear + leavePlay (EditorBridge.cpp:1310-1316) →
leavePlayMode limpa janela/foco/scroll/dialog/áudio/anim e REPÕE a pose
por playSnapshotRestore (main.cpp:7161-7180); a selecção Compose nunca
foi desmontada — «o estado dos painéis sobrevive por construção»
(EditorOverlay.kt:791-796).

O print (hierarquia+inspector+barra com stop+dock à volta do jogo)
contradiz o scrim: HIPÓTESES (ordenadas): (a) eco atrasado — print no
1.º instante antes do poll de 10 Hz (EditorClient.kt:539); (b) o snapshot
do aparelho chegava sem `play.mode` verdadeiro; (c) entrada em Play por
via que não sobe `g_editor.playMode`. NÃO VERIFICADO: só o logcat + o
dump do snapshot no C33 decidem. O critério 1.3.5 está PROVADO no
harness (STATE.md) — no aparelho é declaração do dono.

## §1.5 Erros — quem escreve E/ e porque o «0» é vermelho

PROVADO: o EngineLog escreve «MM-DD HH:MM:SS.mmm L/GONI: msg»
(EngineLog.cpp:188-192) — o nível vive no índice 19; o contador sobe em
cada linha de nível 'E' (EngineLog.cpp:172-177) e é cumulativo desde o
boot; o snapshot publica `errors` (EditorBridge.cpp:2450); o ponto é
`danger` quando `consoleErrors > consoleAck` (EditorTopBar.kt:284-296) e
o ack arranca em −1 (EditorClient.kt:579) — daí o «0» vermelho inicial.
ACHADO EXTRA (PROVADO): o `ConsoleLine.level` lê `raw[10]/raw[11]`
(EditorClient.kt:418) — índices que NÃO correspondem ao prefixo real
(nível no 19): o nível avaliado dá `'?'` nas linhas reais e o filtro/
cor por nível degrada silenciosamente (ConsolePanel.kt:129-134, 259-263).
Quais E/ dispararam 0→46→123: NÃO VERIFICADO (logcat do aparelho).

## §1.6 Lista de projectos — onde vive o «último acesso»

PROVADO: `launchEditor` grava `editedAt = System.currentTimeMillis()` e
`save` ANTES de arrancar (VvProjects.java:217-223); o cartão mostra
`relativeTime(editedAt)` com os baldes «há N d» (<7 dias —
ProjectsFormat.java:105-118). A lista só refresca no `load` inicial, no
`entriesSignal` ou no `reload()` (ProjectManagerActivity.kt:388-396) —
**não há refresco ao VOLTAR do editor** (sem onResume): o ecrã mostra a
composição anterior. HIPÓTESE: o «há 1 d» do print é a linha composta
antes da abertura (o ficheiro já diz «agora»; o ecrã é que não recompôs).

## §1.7 Estudo — editores em ecrã pequenos landscape (com ligações)

- **Godot (editor Android)**: o editor CORRE em Android com teclado
  virtual e toque; tem registo próprio para aumentar a área de toque da
  scrollbar (docs.godotengine.org/en/stable/tutorials/editor/
  using_the_android_editor.html) — painéis redimensionáveis, não folhas.
- **Unity**: o editor é de desktop — não há edição em ecrã de telemóvel;
  serve de régua de DENSIDADE (docs.unity3d.com/Packages/
  com.unity.ugui@1.0/manual/class-RectTransform.html), não de layout
  pequeno.
- **Figma/Canva mobile**: a barra contextual + FOLHAS INFERIORES são o
  padrão de toque para «inspector» em ecrã pequeno (Canva mobile:
  canva.com/help/navigate-canva-mobile-app; folhas inferiores:
  nngroup.com/articles/bottom-sheet).
- **Material 3 adaptivo**: as window size classes põem 312 dp de ALTURA
  em «compact height» — o layout MUDAR de forma, não espremer
  (developer.android.com/develop/adaptive-apps/guides/
  use-window-size-classes; m3.material.io/foundations/layout/breakpoints).
- **Android insets/edge-to-edge/cutout**: o modelo que o repo já segue
  (uma raiz, safeDrawing uma vez) é o recomendado
  (developer.android.com/develop/ui/compose/system/insets;
  developer.android.com/develop/ui/views/layout/edge-to-edge).

**Três opções de layout para o C33 (SEM escolher — decisão do arquitecto):**
- **A — Dock morre por defeito, folhas por cima**: dock fechado ao abrir
  (peek 30), cada painel abre em folha flutuante ≤80% (o molde
  SceneManagerDialog). Vantagem: 42→160+ dp de conteúdo por painel.
  Custo: EditorOverlay.kt + IllusionPanels.kt + 6 corpos. Risco: o dono
  perde a vista simultânea consola+viewport.
- **B — Gavetas laterais viram folhas**: hierarquia/inspector fecham por
  defeito; a viewport ocupa ~720 dp; propriedades a pedido. Vantagem: o
  buraco 3D quase dobro. Custo: EditorOverlay.kt/HierarchyPanel/
  InspectorPanel. Risco: mais toques para editar (o atrito §1.1-5).
- **C — Cromo denso**: topo 32 + rodapé 18 + fila 24 + corpo ≥90 dp
  (piso novo ~312−32−18−24−90=viewport 164). Vantagem: mantém tudo
  visível. Custo: IllusionTheme.kt (tokens) + toda a fila/re-toque nos
  corpos. Risco: 24 dp de fila viola o alvo de 40 dp (linha por largura).

## Perguntas ao dono (máx. 8)

1. O print do Play foi tirado logo ao carregar em ▶ ou depois de alguns
   segundos? (decide a hipótese a/b/c do §1.4)
2. No print do Play, o ponto de erros dizia quanto? (casa com 46?)
3. A rolagem horizontal da fila do dock foi tentada? A engrenagem existe
   após rolar? (§1.1-1)
4. «0.» é o fim de «0.5» (snap) ou outro leitor? (§1.1-3)
5. Os TICs estacionados (Vegetação/Corda/Água) tinham PAI visível acima
   no print ou estavam na raiz? (§1.1-5)
6. Ao voltar do editor para a lista, o ecrã recompôs SEM tocar em nada?
   (confirma §1.6)
7. Aceita que a área útil (dp) apareça no painel Desempenho? (§1.2)
8. Qual das três opções A/B/C prefere explorar primeiro? (o arquitecto
   escreve a especificação — este estudo não escolhe)

## O que NÃO proponho

Não proponho tocar em código, versão, tag, release, STATE.md/CODEMAP.md;
não escolho entre A/B/C; não invento medidas de aparelho; não mudo o
modelo de insets único da raiz; não proponho esconder o contador de
erros sem consertar o ack −1 (a causa fica documentada em §1.1-6).

## Critérios de aceitação candidatos no C33 («um passo, um resultado»)

| # | Passo | Resultado esperado no C33 |
|---|---|---|
| 1 | Abrir o editor | «0 erro(s)» NÃO aparece vermelho com 0 erros reais |
| 2 | Abrir a Consola e voltar ao topo | ponto verde (ack apanhado) |
| 3 | Rodar a fila do dock | a engrenagem fica visível sem corte |
| 4 | Abrir dock n/ tab | ≥3 linhas de conteúdo legíveis |
| 5 | Abrir Play | cromo INVISÍVEL (só jogo + stop) — confirma §1.4 |
| 6 | Play → Stop | pose/inspector/selecção repostos como antes |
| 7 | Abrir e fechar o projecto | a lista mostra «agora» ao voltar |
| 8 | Teclado na pesquisa da Hierarquia | lista/rodapé não tapados às cegas |
| 9 | Painel Desempenho | mostra «útil 720×312 · viewport 160×360» |
| 10 | Print final | sem «Pesquis…», sem «0.», sem «sce…» |
