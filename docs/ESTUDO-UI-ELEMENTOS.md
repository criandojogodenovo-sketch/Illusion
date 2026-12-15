# ESTUDO-UI-ELEMENTOS.md — 1.3.7: como cada elemento da UI do jogo é desenhado (sistema 2)

**versionCode 202 · ramo wip/c33-cjx.** Estudo SÓ DE LEITURA do MOTOR
C++ que desenha a UI do JOGO (o `drawElement` do UiRuntime.cpp e a
árvore de Control/UiElement). O cromo do editor vive no
ESTUDO-UI-EDITOR.md; a ferramenta que edita esta árvore (Canva) no
ESTUDO-UI-CANVA.md. Convenção: PROVADO (ficheiro:linha), HIPÓTESE,
NÃO VERIFICADO (só no aparelho).

## §2.1 Catálogo completo — todos os tipos que existem no código

Dois enums: `Control::Kind` (Control.h:55-76 — o Joystick=9,
InputText=10, ScrollVert=11, Slider=12, Toggle=13, HealthBar=14) e
`UiElement::Kind` (UiCanvas.h:35-57 — ids divergem a partir do 9; o
mapeamento é EXPLÍCITO no setKind, Control.h:123-143). Defaults:
UiCanvas.cpp:14-79 (tamanho/cor) e :137-147 (texto). O desenho é UM
só sítio: `drawElement` (UiRuntime.cpp:368-808, dispatch :474) — o Play
(drawUiTree :1023) e o PREVIEW (drawUiTreePreview :1170-1211) chamam a
MESMA função. Estados: **implementado** = desenha tudo do tipo;
**parcial** = desenha com lacunas; **placeholder** = só moldura/aviso.

| Tipo | Forma esperada | Utilidade | Runtime (linha) | Preview | Estado | Resultado visual |
|---|---|---|---|---|---|---|
| Painel | rect (raio se raio>0) | agrupar | UiRuntime.cpp:475-487 | igual | implementado | fill+moldura 1px; sombra opcional |
| Texto (Label) | texto centrado | rótulo | :489-505 | igual | implementado | fundo só se α>0; texto fitted inset `e.inset` |
| Botão | rect com estado | acção | :507-526 | igual | implementado | fill+moldura 2px+texto; Hot/Down mistura brasa (417-435) |
| Imagem | textura no rect | arte | :528-554 | igual | parcial | textura OU «(sem imagem)» (539-545) |
| Menu | lista de linhas | menu jogo | :556-594 | igual | parcial | linhas c/ fundo opcional; sem raio, sem marcado |
| Cartão (Card) | painel c/ título | agrupar | :596-608 | igual | implementado | painel+moldura+separador+title |
| Artigo | texto multilinha | texto longo | :610-660 | igual | implementado | wrap greedy; corta no fundo do rect |
| Coluna (VBox) | contentor vertical | layout | :662-672 | igual | parcial | fundo opcional; FILHOS pelo resolver (296-353) |
| Linha (HBox) | contentor horizontal | layout | :662-672 | igual | parcial | idem |
| Joystick | base redonda + knob | input | EditorUi.cpp:3691-3725 (drawTouchControlsAt) | via drawTouchControlsAt (main.cpp:2393-2401) | parcial | QUADRADO (ver abaixo) |
| Campo texto (InputText) | rect + valor + caret | input | :674-691 + PlayWidgets.cpp:67-105 | igual | implementado | painel+moldura 2px+valor; foco/caret no Play |
| Scroll vertical | rect + thumb | contentor | :693-702 + thumb drawCanvas :846-868 | igual | parcial | fundo opc.; thumb 3px; filhos com clip |
| Slider | trilho + knob | valor | :707-741 | igual | parcial | trilho brasa/LINE; knob QUADRADO h/2 (ou pill se raio>0) |
| Toggle | pílula + knob | bool | :743-775 | igual | parcial | knob QUADRADO h−8 (pill só se raio>0) |
| Barra de vida | moldura + fill | HP | :777-798 | igual | parcial | fill bresa `panelRounded(rad·0.5)` se raio>0 |

**Porque o joystick é QUADRADO (PROVADO):** o Joystick NUNCA passa no
`drawElement` — o espelho da árvore põe `kind=Panel, visible=false`
(UiRuntime.cpp:1121-1122; Control.h:88-91) e quem desenha é o
`drawTouchControlsAt`: base = `ui.frame` quadrada 2·joyR + ponto
central; knob = QUADRADO 44·k (EditorUi.cpp:3691-3725) — comentário da
casa: «base em quadro + ponto central (mono brutalist)» (:3701) e «knob
quadrado» (:3706). O raio do tema NUNCA se aplica: o desenho não passa
por `drawFill/panelRounded`. O hit-test é CIRCULAR (TouchControls.cpp:
68). **Que tipos não são «renderizados» a sério:** nenhum cai em rect
genérico — mas Menu (linhas sem marcado/raio), Slider/Toggle (knobs
quadrados), VBox/HBox (só fundo; filhos pelo chamador) e o Joystick
(quadrado por desenho) são os que o dono LÊ como quadrados no print
(HIPÓTESE a leitura; o desenho é PROVADO).

**Campos declarados e MORTOS no runtime (ACHADO):** `opacity`,
`pivotX/pivotY` e na prática `stretch/margins` serializam
(SceneSerializer.cpp:490-513) e editam-se (ComponentProps.cpp:1513-1596)
mas NÃO se aplicam ao desenho: `collectUiTree` só copia âncoras
(UiRuntime.cpp:1091-1108), a rotação é SEMPRE no centro (:441-443) e o
`opacity` não tem consumidor em ui/. Control.h:39 promete o contrário —
dívida declarada. PROVADO.

## §2.2 O fluxo do desenho — texto, cantos, contorno, sombra, estados

- **Árvore → desenho**: Control (por TIC) → `collectUiTree` (espelho,
  UiRuntime.cpp:1091-1123) → `resolveCanvasLayout` (resolver ÚNICO de
  rect/hit/editor — :296-353; contentores: `sizeOf` auto no eixo,
  `placeAt` empilha com pad+spacing+align; ScrollVert desloca −scroll e
  faz clip) → `drawUiTree` (Play) ou `drawUiTreePreview` (Canva:
  resolve no palco REAL, escala k=alvo/sw, clip ao palco e aos pais,
  ScopedTextScale — :1170-1211).
- **Texto**: FontAtlas stb_truetype assado a 28 px (main.cpp:1461),
  atlas 1024×512 R8 (FontAtlas.cpp:123-124), fontes do sistema em
  ordem Roboto→DroidSans→NotoSans→OPPO (FontAtlas.cpp:12-19), cobertura
  PT verificada (:44-54). O tamanho não segue a ALTURA do elemento:
  `fontScale` por elemento (×28 px) + escala do contexto
  `k = textScale × textK()` com `textK() = densidade/2` (UiContext.cpp:
  587; Theme.h:345-346) — a densidade entra SÓ no texto. O resto do UI
  é em PX do palco (não dp; sem palco virtual 800×360 — o ChromeDims
  só é régua de CI).
- **Overflow**: horizontal com elipse U+2026 ficando o maior prefixo
  (TextFit.h:36-75); vertical: o Artigo para no fundo do rect (:623).
- **Cantos**: `panelRounded/frameRounded` (UiContext.cpp:309-354/511-551)
  — escada de 4 quads por canto, raio limitado a min(w,h)/2.
  `panelPill` para o caso cheio (UiContext.cpp).
- **Contorno de texto** (textStyle=Outline): 4 desenhos deslocados 1 px·k
  na cor do BG antes do centro (UiContext.cpp:594-633).
- **Sombra** (1.3.7): quad translúcido deslocado `e.shadow·k`
  (UiRuntime.cpp:393-402). **Inset** do texto: prop `e.inset` (default
  10 — UiCanvas.h:145-155; Label :502-503).
- **Estados do botão**: `State{Normal,Hot,Down}` (UiCanvas.h:87-90);
  o Down mistura brasa no fill (mix 0.25) e o Hot 0.12 (UiRuntime.cpp:
  417-435); o armed do Play acende via g_playUi (main.cpp:2199, 2320).
  **Hot é DORMENTE**: definido e lido mas NINGUÉM o passa (:422) — sem
  hover no touch. PROVADO.
- **Âncoras**: `elementRect` 9 posições (Left/Center/Right ×
  Top/Middle/Bottom — UiRuntime.h:42-57); `controlRect` aplica stretch
  (pai−margens, UiRuntime.h:65-73) mas só é chamado no editor
  (UiEditor.cpp:1770) — em runtime o stretch NÃO chega ao desenho
  (mesma dívida acima).
- **Imagem**: `imageQuad` uv 0..1 SEM preservar proporção, tint branco×α
  (UiContext.cpp:1491-1521; UiRuntime.cpp:361-366). **9-slice: NÃO
  EXISTE** — zero ocorrências de slice/nove-cortes no cpp (PROVADO por
  busca). Estados de textura falhada: nome da ref impresso (:546-552).
- **Escalas por densidade/resolução**: `ScopedTextScale` iguala o preview
  ao Play reduzido (UiContext.h:531-543; usado UiEditor.cpp:342/408 e
  UiRuntime.cpp:1187); no Play k=1.

## §2.3 Comparação com os padrões (lacuna / diferente / ok)

Ligações: Canva (canva.com/online-whiteboard/ui-design-tool), Figma
(help.figma.com/hc/en-us/articles/360039957734 — constraints;
…/360040451373 — auto layout), Unity uGUI
(docs.unity3d.com/Packages/com.unity.ugui@1.0/manual/class-RectTransform.
html e …/script-CanvasScaler.html), Unreal UMG
(dev.epicgames.com/documentation/unreal-engine/umg-anchors-in-
unreal-engine-ui), Godot Control (docs.godotengine.org/en/stable/
tutorials/ui/size_and_anchors.html).

| Conceito | Padrão (Figma/Canva/uGUI/UMG/Godot) | Illusion 1.3.7 | Veredicto |
|---|---|---|---|
| Preencimento | cor/gradiente por elemento | `e.color` RGBA | ok |
| Traço | stroke largura+cor | moldura 1-2px fixa por tipo | diferente (sem largura editável) — justificado? |
| Raio | prop universal (px) | `radius` (0=quadrado) + defaults 8/6 | ok (novo) |
| Sombra | x/y/desfoque/cor | `shadow` = offset só | lacuna (sem desfoque/cor) |
| Estilo de texto | família/peso/tam/cor | fonte ÚNICA, `fontScale`, Bold/Italic/Outline; cor = tema | diferente (sem cor por elemento) |
| Âncoras/limits | 9 + offsets (Godot/uGUI) | 9 âncoras + ox/oy | ok |
| Esticar c/ margens | stretch + margins (uGUI/Godot) | serializa, NÃO desenha | **lacuna (bug §2.1)** |
| Pivô | pivot 0..1 (uGUI/Godot) | serializa, roda no centro | **lacuna** |
| Opacidade | 0..1 | serializa, sem consumidor | **lacuna** |
| Auto layout | Figma auto layout / UMG slots / Godot container | VBox/HBox pad/spacing/align | ok (parcial: sem wrap/grid) |
| 9-slice | universal nos quatro | inexistente | lacuna |
| Estados visuais | hover/press/disabled | Down/Hot (Hot dormente); sem disabled | parcial |
| Tema por classe | estilos nomeados (temas) | defaults por TIPO na criação | diferente (sem folhas de estilo) |

## §2.4 O que é um «placeholder» aqui

Definição da casa (do código): desenho HONESTO de ausência — o que não
tem dado desenha o AVISO, nunca mentira. Ocorrências (PROVADO):
- Imagem sem ref: moldura + «(sem imagem)» centrado (UiRuntime.cpp:
  539-545; a moldura-diagonais prometida em UiContext.h:440-448 é texto
  no comentário, o desenho real é fill+frame).
- Imagem com ref falhada: o NOME da ref no rect (:546-552) — «sabe-se o
  que faltou carregar».
- Contentor vazio: mantém tamanho manual — comentário «(placeholder)»
  (UiRuntime.cpp:186).
- Preview com árvore vazia: fundo limpo, zero elementos (main.cpp:
  2404).
- Picker de imagem sem textura: «placeholder» (UiEditor.cpp:1931) e
  valor «(sem)» no Inspector (ComponentProps.cpp:1636).
Fora da UI: thumbs/impostores (ThumbRender.cpp:370; ImpostorIndex.cpp:
94). PROVADO por busca; nenhum elemento desenha «quadrado vazio» SEM
ser esse contrato — os quadrados do print vêm dos tipos §2.1
(Slider/Toggle/Joystick/Menu), NÃO de placeholders genéricos.

## §2.5 Componente / estilo / layout — como cada plataforma separa

- **Unity uGUI**: o componente é o script+Rect; o ESTILO vive em
  componentes (Image/Text) e no Canvas + Canvas Scaler; o LAYOUT em
  LayoutGroup. Herança de tema NÃO existe (prefabs fazem de tema).
- **Unreal UMG**: widget = classe; o estilo vem dos BRUSHES compartilhos
  (Slate) e o layout dos slots/âncoras por painel.
- **Godot**: Control = componente; THEME nomeado por classe
  (theme overrides por nó ou global); layout = âncoras + contentores.
- **Figma/Canva**: SEM componente no runtime — layers + constraints/auto
  layout; o «estilo» são os efeitos/fill/stroke por camada e «bibliotecas
  de componentes» são cópias ligadas.
- **Illusion hoje**: componente = Control+UiElement (um payload por TIC);
  estilo = campos por INSTÂNCIA (radius/shadow/inset + defaults de
  nascimento — UiCanvas.cpp:121-136) SEM folha/theme por classe; layout =
  âncoras+margens no Control e o resolver único (§2.2). Ou seja: a
  separação dos três EXISTE em silhueta (payload/estilo/resolver), falta
  a camada de TEMA por tipo (a única paleta global é Theme.h — cores).

## Perguntas ao dono (máx. 8)

1. O joystick quadrado («mono brutalist») fica ou ganha base redonda?
   (mudança em drawTouchControlsAt, não no drawElement)
2. Slider/Toggle com knob quadrado: estética da casa ou a mudar?
3. A dívida pivot/opacity/stretch (§2.1): implementa-se ou declara-se
   «só-editor» e remove-se da UI editável?
4. O raio por defeito 8/6 no nascimento agrada? (nasce gravado no .goni)
5. Menu: precisa de marcado/seleccção e de raio nas linhas?
6. A cor do TEXTO fixa no tema serve, ou quer cor por elemento?
7. 9-slice para Imagem/Painel com moldura: entra no planeamento?
8. Que tipos faltam na paleta do Canva em relação às suas necessidades?

## O que NÃO proponho

Não mudo desenho, defaults, serialização nem acrescento tipos; não
decido a estética quadrada (é identidade declarada do motor); não
proponho implementar a dívida pivot/opacity/stretch (só a documento);
não escolho entre as lacunas a fechar primeiro.

## Critérios de aceitação candidatos no C33 («um passo, um resultado»)

| # | Passo | Resultado esperado |
|---|---|---|
| 1 | Play com 1 botão raio 8 | cantos redondos + brasa no premir |
| 2 | Play com slider | knob redondo (raio>0) e trilho brasa |
| 3 | Play com joystick | base QUADRADA visível + knob segue o dedo |
| 4 | Play com imagem sem textura | «(sem imagem)» centrado, sem rect mudo |
| 5 | Canva: nascer botão | nasce com raio 8 e NÃO empilha (§3) |
| 6 | Texto longo no Artigo | corta no fim do rect, sem overflow |
| 7 | Toggle on/off | knob à direita/esquerda com cor brasa |
| 8 | Menu 2 linhas | duas linhas de altura h/2 legíveis |
