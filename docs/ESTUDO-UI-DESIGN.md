# ESTUDO-UI-DESIGN.md — 1.3.7: aspecto e UX «profissional e limpo»

**versionCode 202 · ramo wip/c33-cjx.** Estudo SÓ DE LEITURA do ASPECTO
(consistência visual) e da UX. Objectivo declarado do dono: o editor tem
de parecer profissional e limpo, não «vibe codificado» — hoje há coisa
grande e desorganizada. ESTE É O ESTUDO: não se redesenha nada aqui. O
croma em detalhe vive nos outros três ESTUDO-UI-*.md. Convenção PROVADO
(ficheiro:linha ou medida em tokens) / HIPÓTESE (aspecto sem medida) /
NÃO VERIFICADO (aparelho).

## §4.1 Inventário visual — tokens, mágicos, componentes

**Cores (IllusionTheme.kt:30-113 — 37 literais, 100% dentro do ficheiro
— o gate theme_hex_check R-030 aferra; fora dele só o UiIcons.java morto
com 4 hex do FOGO, UiIcons.java:249).** Neutros: bg #07090F, panel
#0D1118, panelAlt #131826, element #151B2A, elevated #1B2334, border
#232B3D, hairline #2A3450. AZUIS (6!): sapphire #3E7BFA, sapphireDeep
#1D4ED8, sapphireSoft #A9C4FF, electric #5EA0FF, electricAccent
#4D9AFF, canvaButton #3D7BFA (≠sapphire em 1/255 — IllusionTheme.kt:
71) + borderActive/glassBorder (=sapphire). Texto: #E8E6E3/#8A8A93/
#5A5A63. Estados: danger #E5484D, ok #46A758, warn #FFB020. Vidro:
glass #121215@0,72, glassStrong #0B0B0D@0,88; scrim RETIRADO sem uso
(:95). C++ (Theme.h): grafite + BRASA #FF5A1F — as DUAS gerações de UI
têm paletes DIFERENTES (Kotlin azul-preto, C++ brasa; warn diverge
#FFB020 vs #FF8A3D; tipografia 10/11/13/16/20 vs 12/14/16/20).
**Tipografia (IllusionTheme.kt:140-177):** 7 estilos, 2 famílias
(sans + monospace no labelSmall 10sp), 5 tamanhos (10/11/13/16/20 sp).
FUGAS: 12 sp à solta SÓ no ScriptWorkspace (20 literais —
ScriptWorkspace.kt:422..686) e o 14 sp do titleSmall M3 por defeito em
13 usos (DialogsTab/AnimationWorkspace/UiWorkspace/…). Mono onde? 66
usos do labelSmall (rodapé, consola, perf, chips) + 4 explícitos
(ConsolePanel.kt:257; AnimationWorkspace.kt:364; ScriptWorkspace.kt:99)
— as DUAS famílias convivem no MESMO ecrã (rodapé mono, restos sans).
**Espaçamento (IllusionTheme.kt:207-230):** escala ÚNICA declarada
4/8/12 (spaceXs/Sm/Md) + rowH 40, rowCompact/Std 32/34, touchMin 40,
iconSm/Md 20/24, cornerSm/Md 4/6 — ESPELHO exacto em ChromeDims.h:18-46
(PROVADO 10/10 valores). **Raios:** tokens 4/6; diálogos 16/12/14 à
solta (SceneManagerDialog.kt:98-100; ScriptWorkspace.kt:148-154;
WorkspaceFloatingWindow.kt:52-54) e hub 24 (HubPortal.kt:348).
**Elevação:** NENHUMA — painéis sobem por FILLS+molduras 1 dp
(IllusionPanels.kt:94-97), zero sombras/sombra-M3 (grep vazio; a
doutrina C++ «zero blur» — Theme.h:65-69). **Durações:** sem tokens —
tween(140) IllusionPanels.kt:120, 340/235 EyeBackground.kt:99.

**Mágicos (fora dos tokens, PROVADO por contagem):** ~603 literais dp
fora do IllusionTheme (629 no total), **65 valores distintos** (0..760),
disciplina fraca: 81 referências a IllusionDims vs ~603 crus (~88%
cru). A escala rival 6/10/14 sobrevive (6dp ×58, 10dp ×43, 14dp ×11 —
até `spaceXs+2.dp`=6 nos campos, InspectorPanel.kt:641); microvalores
2/3/5/7/17/19 por todo o lado; indents 6+depth·14
(HierarchyPanel.kt:549); ícones fora de 20/24: 15/17/18/19/34
(HubPortal.kt:372; HierarchyPanel.kt:221; AssetsPanel.kt:198).

**Componentes existentes (e quem os ignora):** PanelShell
(IllusionPanels.kt:83-101 — usado 3×; as gavetas estreitas usam
.background cru, EditorOverlay.kt:559-567); MiniTabRow (:170-284; o
ViewportToolbar REFAZ o padrão à mão — EditorTopBar.kt:580-625);
CollapsibleSection (:112-161; o Inspector faz o seu chevron —
InspectorPanel.kt:337-372); EmptyState (HierarchyPanel.kt:669-698, 8
usos); CanvaField 36 dp (UiWorkspace.kt:1104-1159, PRIVADO — o
Inspector re-faz InspectorField 32, InspectorPanel.kt:630-676; a
Consola re-faz CompactFilterField 34, ConsolePanel.kt:277; o hub
re-faz HubSearchField 40, HubPortal.kt:308-345 — **4 campos
paralelos**); HubPill ≥48 (HubPortal.kt:354-375) vs M3 TextButton no
editor — **5 sistemas de botão** (ToolIcon 40, ViewportToolIcon 40,
HubPill 48, HubHeaderButton 40, M3); **2 famílias de diálogo sem base
comum** (M3 AlertDialog em EditorAlertDialog.kt:30-47 vs Dialog+Surface
glass copiado 3× com raios 16/12/14); **3 chips feitos à mão**
(HierarchyPanel.kt:184-194; ConsolePanel.kt:159-172;
EditorTopBar.kt:650-664); cabeçalhos de painel: PanelHeader
(InspectorPanel.kt:960-989) re-feito à mão em AssetsPanel/HierarchyPanel.

## §4.2 Auditoria de consistência por ecrã (medidas PROVADO, contraste calculado)

Contrastes (WCAG — w3.org/WAI/WCAG22/Understanding/contrast-minimum;
cálculo próprio pelos tokens, método relative-luminance): aprovados
texto/bg 15,98; texto/panel 15,18; secundário/panel 5,53; sapphireSoft/
panel 10,83; warn 10,34; ok 6,24; sapphire/panel 4,88. **REPROVADOS
(<4,5):** textDisabled/panel **2,77** (labels de ícones — o «cinzento
ilegível»); branco/sapphire (botão HubHeaderButton) **3,88**
(HubChrome.kt:126-129); danger/elevated **4,01** («Apagar» nos
diálogos); danger/element **4,39** (chip da consola);
sapphire/selectedRow **4,08** (labels activos na linha lit). Alvo de
toque: casa 40 dp (ChromeDims.h:29) vs Material 48 dp
(m3.material.io/foundations/designing/structure; developer.android.com/
guide/topics/ui/accessibility/apps) e Apple 44 pt
(developer.apple.com/design/human-interface-guidelines/buttons).

| Ecrã | Texto | Controlos | Alvo toque | Desvios |
|---|---|---|---|---|
| Projectos (hub) | 20/16/13/11/10 | pílulas ≥48, pesquisa 40, linhas 40-48 | 48+ | 2 famílias de botão; mono/sem serifo misturados; azul em links+título+botões; contraste 3,88 no botão primário |
| Editor topo | 13/11/10 | ToolIcon 40, trio 40 | 40 | 11 ícones SEM rótulo (EditorTopBar.kt:117-150 — só contentDescription); subtítulo 10 mono truncável |
| Hierarquia | 13/11 | campo M3 ~56 vs linhas 40 | 40 | campo 1,4× a linha; ⋮ texto em vez do ícone more; indentação 14dp/depth fora da escala |
| Inspector | 13/11/10 | campos 32, toggles M3 40, secções 32-34 | 40 | moldura do painel corta à direita no print (orçamento §ESTUDO-UI-EDITOR 1.1-2); 34 props em scroll sem âncora visual |
| Dock (fila) | 11 | MiniTab 30 alto ×≥40 largo | 40 (largura) | fila 30 < 40 na ALTURA; rótulos 11sp cortáveis |
| Consola | 10 mono | filtro 34 | 34-40 | 1 linha visível a 42dp de corpo (orçamento); nível do log ilegível (EditorClient.kt:418) |
| Desempenho | 10 mono | — | — | 3 linhas; mono; serve de «painel técnico» — coerente |
| Anima/Áudio/Assets/Diál. | 11-14 | linhas 40; ícones 15-34 | 40 | corpos com 42 dp (orçamento); radii/alturas improvisadas |
| Cenas | 16/13/11 | campo M3 ~56, botões M3 | 40 | título sapphireSoft 16 vs M3 titleLarge; 4 botões esmagados sem ellipsis |
| Definições | 13/11 | switches, engrenagem 24 | 40 | janela própria, raio 14 |
| Canva | 13/11 | paleta linhas 40, CanvaField 36 | 40 | rótulos CAPS 10 mono; pegas 12/16/20 dp (ESTUDO-UI-CANVA §3.4) |
| Play (janela) | 10-11 | chrome 44, stop 40 | 40 | moldura 1dp; aviso «sem câmara» warn |

Densidade: os 56 dp do M3 OutlinedTextField (hierarquia/diálogos) são
o DUPLICAR da norma da casa (32-34) — a 1.3.6 já trocou os campos do
dock por 32-34 (ConsolePanel.kt:277; UiWorkspace.kt:1104); faltaram a
hierarquia e os diálogos. HIPÓTESE (aspecto): a leitura «grande e
desorganizada» do dono = soma dos 56 dp M3 + 6 azuis + 2 famílias tipográficas
+ 5 sistemas de botão + raios 4/6/12/14/16/24.

## §4.3 UX — fluxos e os 10 atritos maiores

Fluxos (toques PROVADO por código): criar projecto 2-3 (hub → novo →
form); abrir 1 (cartão → launchEditor); acrescentar TIC 2-3 (+ → preset
→ criar); editar propriedade 2-4 (expandir secção → campo → commit);
Play/stop 1+1 (▶/■ — os dois camandos mandam o mesmo «stop»); abrir
Canva 1 (ícone sem rótulo); guardar 1 (ícone save). Feedback existente:
dirty «não guardado» (EditorTopBar.kt:883-889), autosave com eco, erro
cumulativo no chip, vazio com EmptyState+acção. Estados de erro: a
bridge «sem resposta» (EditorTopBar.kt:302) e o honesto «?». 

**Top 10 atritos (ordenados por impacto no C33):**
1. Corpos do dock a 42 dp — nenhum painel inferior é utilizável (orçamento).
2. Contador vermelho «0 erro(s)» desde o arranque (ack −1) — alarme falso permanente.
3. 11 ícones sem rótulo no topo — descoberta por tentativa.
4. Engrenagem no fim do scroll da fila do dock — escondida.
5. Campos M3 56 dp (hierarquia, Cenas) a esmagar painéis de 160 dp.
6. Elementos do Canva «em conflito»/nome vazio (colisão de handles — ESTUDO-UI-CANVA §3.1-13).
7. Lista de projectos sem refresco ao voltar («há 1 d»).
8. Nível de log ilegível na Consola (EditorClient.kt:418) — o filtro
   de erros não separa E/ das restas.
9. Texto 10 sp mono + textDisabled 2,77:1 — rodapé/chips ilegíveis no sol.
10. Botões de linha (Cenas: 4 TextButtons) sem ellipsis/scroll — cortados a 620 dp.

## §4.4 Estudo — a linguagem dos editores profissionais (com ligações)

- **Unity/Godot/Unreal (desktop)**: um CINZA neutro de fundo + UM
  acento; painéis 24-32 px de cabeçalho; 3-4 tamanhos de texto; os
  rótulos dos botões são texto pequeno constante; a densidade vem das
  LINHAS baixas, não de campos grandes. Godot ANDROID mostra o editor
  completo em toque com scrollbar de área ampliada
  (docs.godotengine.org/en/stable/tutorials/editor/
  using_the_android_editor.html). uGUI/UMG para referência de cor/estado.
- **Blender (tablet)**: modo tablet que remove MODIFICADORES por
  segurar botões — tudo vira toque único + menus circulares
  (docs.blender.org/manual/en/latest/getting_started/configuration/
  hardware.html; projects.blender.org/blender/blender/issues/165897).
- **Figma/Canva mobile**: barra CONTEXTUAL + folhas inferiores — o
  «inspector» nunca é coluna fixa em 312 dp (canva.com/help/
  navigate-canva-mobile-app; nngroup.com/articles/bottom-sheet).
- **Procreate/Nomad (landscape de ferramentas)**: painéis de ferramenta
  à esquerda/direita FINOS + tudo o resto é tela; gestos substituem
  menu (help.procreate.com/procreate/handbook/interface-gestures/
  interface).
- **Android Studio**: régua de densidade/dp — o dp como unidade única
  (developer.android.com/training/multiscreen/screendensities).
- **Material 3**: tipografia 5 papéis, escala de espaçamento 4-8-12…,
  alvo 48 dp, componentes compactos — o corpo teórico das direções
  (m3.material.io/foundations/layout/breakpoints;
  developer.android.com/develop/adaptive-apps/guides/
  use-window-size-classes).
O que torna «profissional» (denominador das fontes): neutros
disciplinados + 1 acento, texto 10-13 na ferramenta, alturas de linha
UNIFORMES, rótulos junto dos ícones, estados (hover/press) discretos e
CONSISTENTES, zero ornamento sem função.

**Três direcções de design para 720×312 dp (SEM escolher):**
- **D1 «Sala de máquinas» (técnico escuro)**: neutros actuais;
  acento ÚNICO sapphire (os outros 5 azuis fundem-se nele); tipografia
  10/11/13/20 (mono SÓLE rodapé/consola/perf); espaçamento 4/8/12
  estrito (a escala rival 6/10/14 morre); alturas 32/34/40; ícones
  outline 20/24 UM peso; raios 4/6. Custo: IllusionTheme + ~10
  ficheiros de ecrã. Risco: baixo (tokens já existem, é adopção).
- **D2 «Oficina clara» (contraste alto)**: fundo neutro CLARO (painel
  #F2F4F8, texto #17181C), acento único índigo escuro; tipografia sem
  mono excepto consola; mesmas alturas. Custo alto: os 37 hex + Theme.h
  C++ + goldens visuais do harness. Risco: alto (a identidade «olho
  azul-preto» do hub é a marca).
- **D3 «Linha de montagem» (denso cinza-chumbo)**: neutros + brasa do
  C++ (UNIFICA as duas gerações de UI), estados como o motor já desenha
  (Down acende brasa); texto 10/11/12; alturas 28/32 (toque por
  LARGURA); rótulos nos botões do topo. Custo: médio; risco médio — o
  azul do hub e a brasa da engine ficam coerentes em vez de rivais.

**Biblioteca de componentes mínima (LISTA, sem código):** 1 campo
compacto (32-34 dp, o molde CanvaField público a TODOS — mata os 4
paralelos); 1 linha de lista (40 dp com variantes ícone/chevron);
1 cabeçalho de painel (34 dp + CAPS 11 + barra de acento); 1 botão de
barra (40 dp com variante toggled); 1 pílula/chip; 1 secção colapsável
(a actual); 1 diálogo de folha (o molde do SceneManager generalizado,
raio UNO); 1 EmptyState; 1 estado de foco/selecção. Tudo a ler de
IllusionDims e a alimentar os gates existentes (theme_hex/ui_vocab).

## §4.4b Custo por direcção e risco no GE8320/Compose

| Direcção | Ficheiros a tocar (estimativa) | Risco no C33 |
|---|---|---|
| D1 | IllusionTheme.kt + os ~10 ecrã com mágicos (hierarquia, inspector, dock, diálogos, hub) + ChromeDims.h se os 40/30 mudarem | baixo: sem blur/sombra por frame (a casa já é flat), só cores/dp; o M3 continua por trás |
| D2 | idem + Theme.h (C++) + regenerar goldens de cor + hub | alto: as golden dos testes e a identidade; o custo de desenho é igual (flat) mas a revisão visual é total |
| D3 | idem D1 + unificação Kotlin↔C++ das duas paletes | médio: tocar Theme.h mexe no Play desenhado pela engine (o jogo muda de cara junto) |

GE8320/Compose: nenhuma direcção exige blur/sombra por frame — todas
respeitam a doutrina flat da casa (zero elevation tokens); o peso
acresce só em recomposição de tokens (cor), não em GPU por frame.

## Perguntas ao dono (máx. 8)

1. «Profissional e limpo» quer dizer D1/D2/D3 — qual LHE parece? (só
   o dono decide; o estudo não escolhe)
2. O rodapé/consola mono a 10 sp: mantém como assinatura técnica?
3. Os 11 ícones do topo ganham rótulos curtos (13/11) ou tooltips?
4. Os azuis: um SÓ acento sapphire (D1) ou a brasa unificada (D3)?
5. O cinzento textDisabled pode subir para passar 4,5:1?
6. Campos M3 de 56 dp: substituir por 32-34 em todo o editor?
7. Prefere a barra de topo com rótulos-texto (custa largura) em vez
   de ícones soltos?
8. A identidade «olho» azul-preto do hub é inegociável? (mata D2)

## O que NÃO proponho

Não redesenho, não mudo tokens, não escolho direcção, não prometo
prazos; não proponho sombras/blur (proibido de casa no GE8320); não
proponho reescrever a UI C++ clássica (só registo a divergência das
duas paletes); nada disto entra no repo sem especificação do arquitecto.

## Critérios de aceitação candidatos no C33 («um passo, um resultado»)

| # | Passo | Resultado esperado |
|---|---|---|
| 1 | Qualquer ecrã | 1 família de botões, 1 campo, 1 raio de diálogo |
| 2 | Editor | zero texto <4,5:1 no rodapé/chips |
| 3 | Topo | cada acção identificável SEM tocar (rótulo ou ícone conhecido) |
| 4 | Dock | corpos ≥90 dp de conteúdo útil |
| 5 | Consola | linhas E/ destacadas por cor do nível (fix do índice) |
| 6 | Hierarquia | campo de pesquisa 34 dp alinhado às linhas |
| 7 | Print A/B | o dono aponta o «antes/depois» como mais limpo |
| 8 | Contagem | ≤12 valores dp distintos por ecrã novo |
