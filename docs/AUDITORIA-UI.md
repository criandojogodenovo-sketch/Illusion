# AUDITORIA-UI.md — 1.3.7: O CANVA QUE DESENHA COM O CÓDIGO DO JOGO

**versionCode 202 · versionName '1.3.7'.** A PARTE C do prompt dos três
releases: primeiro a AUDITORIA (este ficheiro — a régua do dono: «audit
docs/AUDITORIA-UI.md: UiRuntime.cpp:368-697 o estado de cada controlo,
UiWorkspace.kt / ui/UiEditor.cpp o estado do canva, o padrão
Canva/Godot/Unity/Unreal»), depois a IMPLEMENTAÇÃO (§5).

O PRINT DO DONO (1.3.4): «os elementos da UI são todos rectângulos
VAZIOS (sem texto/raio/borda/imagem), os novos elementos EMPILHAM no
mesmo sítio e o painel de propriedades é CORTADO». A pergunta da
auditoria: ONDE nasce cada sintoma (ficheiro:linha) e o que cada
referência faz de diferente.

## §1 O ESTADO DE CADA CONTROLO — `ui/UiRuntime.cpp:368-707` (o drawElement)

O `drawElement` é a FONTE ÚNICA do desenho: o Play chama-o pelo
`drawUiTree` (UiRuntime.cpp:1023) e o editor C++ clássico chama-o pelo
viewport 2D (UiEditor.cpp:423). O QUE ELE DESENHA HOJE:

| Controlo | O desenho hoje (ficheiro:linha) | O que FALTA (o print) |
|---|---|---|
| **Panel** | fill sólido + moldura 1px (432-433) | RAIO (panelRounded existe e não se usa) |
| **Label** | fundo OPCIONAL alpha>0 + texto fitted, inset 10px (436-449) | inset FIXO (sem prop) |
| **Button** | fill + moldura 2px TEXT + texto (451-466) | RAIO/ESTADO (sem反馈 de premido) |
| **Image** | textura OU placeholder honesto «(sem imagem)» (468-493) | OK no Play; o CANVA não o desenha (§2) |
| **Menu** | linhas com fundo opcional (495-527) | — |
| **Card** | panel+moldura+separador de título (529-539) | RAIO |
| **Article** | panel + wrap greedy (541-589) | — |
| **VBox/HBox** | fundo opcional (591-600) | — |
| **InputText** | panel+moldura+valor; o FOCO vive no drawInputFocus (602-617; PlayWidgets.cpp:78) | RAIO |
| **ScrollVert** | fundo opcional + thumb 3px no drawCanvas (619-627; 736-752) | — |
| **Slider** | trilho brasa/line + botão QUADRADO h/2 (632-658) | botão redondo (panelPill existe) |
| **Toggle** | duas metades + botão QUADRADO h−8 (660-681) — o comentário CONFESSA: «a casa desenha QUADRADOS» | RAIO/pill |
| **HealthBar** | moldura + fill brasa (683-697) | RAIO |

**O VEREDICTO §1**: as primitivas de estilo JÁ EXISTEM no
`UiContext.h:202-232` — `panelRounded`, `panelRoundedGradientV`,
`frameRounded`, `panelPill` — mas o `drawElement` NUNCA as chama: usa só
`panel`/`frame` (fill e moldura SÓLIDAS, cantos 90°). ZERO sombra, zero
contorno de texto (o `labelStyled` é Bold/Italic — UiContext.h:235),
zero padding por elemento (insets 10*k GRAMADOS nos ramos), zero estado
visual (o botão ARMADO do Play — main.cpp:2189, g_playUi.armed — não
muda NADA no desenho). O raio do TEMA existe: `Theme.h:383-384`
(kRadiusCard 8 · kRadiusField 6).

## §2 O ESTADO DO CANVA — os DOIS editores

### §2.1 O Canva Compose — `UiWorkspace.kt` (o editor do Android)

- **O desenho NÃO é o do runtime**: `drawCorpoItem` (731-747) desenha um
  RECT TRANSLÚCIDO + moldura na «cor do kind» — o print «rectângulos
  vazios» é LITERAL: nem texto, nem imagem, nem slider/toggle desenhados.
  Os glifos de identidade (136-168) vivem só na PALETA e nas camadas.
- **Os gizmos**: MOVER (arrasto do corpo, 482-519) + ESCALAR pelo canto
  INF-DIR apenas (588-590, alvo ~20dp) + RODAR pela pega 18dp acima do
  topo-centro (564-580) **SEM SNAP** (o rot é contínuo −180..180 — o
  `uiGizmoSnapRot` de 15° do C++ existe, UiRuntime.h:137, e NÃO é usado
  aqui). ANCORAS: nenhum gizmo as mostra (só o Inspector).
- **O palco**: escala fit (432-446) sobre o stage da engine (o
  `uiStage` da bridge — main.cpp:13283) — o espaço é O MESMO do Play;
  só o DESENHO diverge (§2.1 primeiro ponto).
- **Os defaults de criação**: `uiAddElement` → `uiAddTreeElement`
  (UiEditor.cpp:2134) nasce SEMPRE «centered» (âncoras
  Center/Middle + ox=−w/2, oy=−h/2, 2174-2177) — **CADA elemento novo
  nasce EXATAMENTE no centro do palco**; o `seedPosFromSelection`
  (2115-2127) só desloca +24px QUANDO a seleção é um Control (e +24 é
  invisível a olho nu) → o print «os novos EMPILHAM».
- **O painel de propriedades**: o Inspector de sempre (InspectorPanel.kt)
  publica a tabela kControl (ComponentProps.cpp:1444, 31 props) — com os
  campos NOVOS de estilo (§4) o bloco cresce e o SCROLL do painel passa
  a ser exigido (o print 1.3.4 «propriedades CORTADAS»).

### §2.2 O editor C++ clássico — `ui/UiEditor.cpp` (o viewport 2D)

O CONTRÁRIO do Canva em TUDO o que importa: **desenha com o MESMO
código do runtime** (drawElement com rects escalados + `ScopedTextScale`
+ clip ao mini-ecrã — 405-428, «o mini-canvas é o Play REDUZIDO ao
pixel») e tem os GIZMOS da casa (4 cantos — 445-452 `uiGizmoCornerRect`;
rotação com haste — 453-456; snap 15° — UiRuntime.h:137). O joystick
desenha a BASE+KNOB reais (drawTouchControlsAt, EditorUi.cpp:3691). Ou
seja: **a solução do print já existe em C++** — o Canva Compose é que
não a usa. A 1.3.7 TRANSPORTA o modelo, não inventa um novo.

## §3 O PADRÃO — Canva · Godot · Unity · Unreal

O modelo de referência de cada um (o que o dono pediu: «对标»):

- **Canva**: WYSIWYG TOTAL — o ecrã de edição É o render final; o
  elemento novo entra em ESPAÇO LIVRE (nunca em cima do anterior); o
  gizmo de rotação SNAPA a passos e mostra o ângulo; painel lateral de
  propriedades ROLA quando cresce.
- **Godot**: os Control são desenhados pela MESMA engine no editor e no
  jogo (o viewport de edição é o renderer); âncoras com gizmos e
  PREVIEW de esticamento; snap configurável (15° default).
- **Unity**: o Canvas desenha com o MESMO renderer em Scene e Game; o
  RectTransform tem gizmos de mover/rodar/escalar + ÂNCORAS manipuláveis
  no ecrã.
- **Unreal (UMG)**: o designer PRÉ-VISUALIZA com os MESMOS brushes do
  Slate que o jogo corre; pinos de âncora no ecrã.

**O DENOMINADOR**: (1) o editor desenha com o código do jogo;
(2) o elemento novo não nasce em cima do outro; (3) os gizmos cobrem
mover/escalar/rodar(+snap)/âncoras; (4) o painel de propriedades rola.
O Illusion C33 tem (1) em C++ (§2.2) e NONE disto no Canva Compose
(§2.1) — e o drawElement (§1) não tem os ESTILOS reais que os quatro
pressupõem (raio/sombra/estado).

## §4 O PLANO DA 1.3.7 (o que a implementação faz)

1. **C1 — o canva desenha com o MESMO código**: a engine RENDERIZA a
   árvore (drawUiTree — o runtime) offscreen ao pedido da bridge
   («uiPreview»), devolve PNG base64; o Canva Compose BLITA a imagem
   (Bitmap) e desenha só os GIZMOS por cima. O Kotlin deixa de desenhar
   «rectângulos vazios» — desenha o JOGO.
2. **C2 — o default que não empilha**: `uiAddTreeElement` ganha a
   CASCATA de nascimento (o passo de 48px pelo ÍNDICE do irmão; com
   seleção Control, o offset do irmão) — o print «EMPILHAM» morre.
3. **C3 — os estilos REAIS no drawElement** (e logo no JOGO — é a mesma
   função): campos `radius`/`shadow`/`inset` NOVOS no UiElement (só
   viajam != default — a política de sempre) + `textStyle` ganha
   `Outline`; o desenho usa `panelRounded`/`frameRounded` (raio),
   sombra (quad translúcido deslocado), inset do texto pela prop e o
   CONTORNO (4 draws offset + o centro); o BOTÃO ganha o ESTADO
   (normal/premido — o armed do feedCanvasPlay acende o premido).
4. **C4 — os gizmos do Canva**: ESCALAR pelos 4 cantos (o C++ já tinha),
   ROTAÇÃO com SNAP 15° (o uiGizmoSnapRot existe), a ANCORa do
   selecionado desenhada (a cruz 3×3 do Godot) e o move de sempre.
5. **C5 — o painel de propriedades ROLA**: o bloco Control do Inspector
   (as props NOVAS de estilo: raio/sombra/inset/estilo de texto com
   contorno) dentro do scroll de sempre — nada cortado.
6. **C6 — as provas**: FASE 1.3.7 no c33_virtual (os pins de ESTRUTURA +
   o PIXEL: o preview PNG descodificado pelo PngLoader da engine e
   AFERIDO pixel a pixel no rasterizador soft do harness) + o gate
   `check_137_canva_estilos.py` + mutações M-1..M-8 + a declaração
   honesta §5.

## §5 O que o harness NÃO prova (a declaração honesta — escreve-se ANTES de correr)

1. **O PIXEL no C33**: o rasterizador soft (glstub fb) prova o CAMINHO
   (o preview nasce do drawElement e volta como PNG); o pixel REAL no
   device do dono é DELE (a lista §5 do RELATORIO).
2. **A fluidez do arrasto** dos gizmos no C33 (o harness afere o
   CONTRATO do fonte; a mão é do dono).
3. **A legibilidade** (raio 8 num botão de 200×80 é a escolha da casa —
   o dono vê e manda).
4. **O benchmark §3** é MODELO (o que cada ferramenta FAZ de sempre),
   não medido nesta caixa.
