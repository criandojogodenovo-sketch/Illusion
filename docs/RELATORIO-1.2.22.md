# RELATORIO-1.2.22.md — OS WIDGETS DE VALOR + O CANVA DO DONO (o Bloco C da fase dos prints 1.2.19)

> Campanha 1.2.22 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco C de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 185 · versionName '1.2.22'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (os prints do C33 1.2.19): «Slider, Toggle, Barra de
> vida: em breve» · «os botões Renomear/Duplicar/Apagar dobram em 3
> linhas» · «sem controlos de escala/rotação» · «não dá para editar o
> texto da label, só o nome da camada».

## §0 Sumário em uma frase

Os widgets de valor ENTRAM de verdade (o Slider, o Toggle e a Barra de
vida: kinds NO FIM das enums, payload `vmin/vmax/value` só-Quando !=
default, o draw em quads com a brasa do tema, o Play com o
`feedValueWidgets` que respeita o z-order do topo, e as props
vmin/vmax/valor pela tabela de reflexão do R-078) e a aba UI ganha o
canva do dono: a paleta com os TRÊS, a secção PROPRIEDADES (o TEXTO
editável + os numéricos de sempre), a pega de ROTAÇÃO no canvas, os
botões da camada em ÍCONES numa linha — e a cura do bug latente do
hit-test do palco (o ox/oy era ignorado).

## §1 O que foi feito (a engine)

- **OS KINDS (components/UiCanvas.h + components/Control.h)**: os
  `UiElement::Kind::Slider=11 · Toggle=12 · HealthBar=13` e os
  `Control::Kind::Slider=12 · Toggle=13 · HealthBar=14` — NO FIM das
  enums (os ids históricos intactos; builds antigas ignoram — a
  forward-compat da casa); o mapeamento é EXPLÍCITO no `setKind`
  (nunca o cast silencioso — a lição da 1.2.7); os nomes canónicos
  `slider/toggle/healthbar` nos DOIS sentidos (o vocabulário do .goni
  e do uiAddElement).
- **O PAYLOAD (UiCanvas.h + core/SceneSerializer.cpp)**: `vmin = 0 ·
  vmax = 1 · value = 0` NO FIM do struct (a regra da casa); o
  serializer transporta `vmin/vmax/valor` SÓ quando != default (os
  .goni antigos ficam byte a byte; um ficheiro VELHO abre com os
  defaults — forward-compat); o `fillUiElementJson` partilhado lê (o
  Control e o canvas legado usam o MESMO leitor).
- **O DRAW (ui/UiRuntime.cpp)**: os três casos NO drawElement — o
  slider (o trilho h/4 com a metade CHEIA na brasa + o botão h/2 na
  posição do valor), o toggle (a pill com a metade acesa quando
  `value>0.5` + o botão h−8 na metade corrente) e a barra de vida (a
  moldura + o preenchimento pela fração 0..1 clampada) — TUDO em
  quads `panel/frame` com A BRASA do tema (`theme::kTheme.accent` —
  zero hex novo, zero shaders novos; o orçamento do C33 manda). As
  defesas: o span<=0 degrada a vmin (nunca NaN) e as frações clampam.
- **O PLAY (ui/PlayWidgets.h/.cpp NOVO `feedValueWidgets` + o wiring
  no main.cpp)**: o SLIDER — o press ARMA e reclama o dedo (o dedo
  não vai ao joystick), CADA move escreve `value = vmin +
  fração×span` CLAMPADA (a fonte da verdade é o Control), o drag
  continua fora do rect (os limites em cache — o molde do scroll) e o
  release desarma com o valor ficando; o TOGGLE — o press ARMA e o
  RELEASE NO MESMO TIC alterna `value` 0↔1 (o protocolo do botão de
  sempre: o dedo que sai antes NÃO dispara — o hit-test da posição do
  release); **O Z-ORDER**: o ÁRBITRO do press é o `hitTestUiTree` (o
  elemento do TOPO ganha — um toggle/botão POR CIMA de um slider
  recebe o toque; o slider só arma quando ELE é o topo) — os kinds
  Slider/Toggle ENTRAM no hitTestUiTree (o hit não passa ATRAVÉS
  deles ao que está por baixo). A ordem no feedCanvasPlay: o scroll
  continua o primeiro dono, os widgets de valor reclamam ANTES dos
  botões (um slider nunca dispara a ação declarativa).
- **AS PROPS (editor-bridge/ComponentProps.cpp)**: `vmin/vmax/valor`
  na tabela do Control (28→31 · o guard `ctlIsValueWidget` publica SÓ
  nos três kinds) — o contrato R-078 com os TRÊS troços ligados: a
  tabela publica E escreve, o `setComponentProp` da bridge passa por
  ELA, o save/load transporta as chaves (o gate aferra o par).
- **A ÁRVORE (ui/EditorUi.cpp)**: os ícones do hierIconFor com o
  CONJUNTO existente (o slider como o Sort, o toggle como o Cursor, a
  barra como o Box — zero glifos novos).

## §2 O que foi feito (a aba UI — o Canva)

- **A PALETA (UiWorkspace.kt)**: o Slider/Toggle/Barra de vida entram
  na PaletteMain com os kinds `slider/toggle/healthbar` (a fila «EM
  BREVE» MORRE — a lista fica vazia e a cabeça só desenha se algo for
  em breve: nada mentiroso); os glifos e as cores da família
  (⬌/◑/▤ na brasa do canvaButton).
- **AS PROPRIEDADES (UiWorkspace.kt)**: a secção PROPRIEDADES do
  selecionado — o espelho do ESPETRO publicado (o Control do TIC): os
  numéricos de sempre (x/y/w/h/rot) + vmin/vmax/valor nos widgets + O
  TEXTO editável (o print do dono «só o nome da camada editava» morre:
  o campo texto escreve pela bridge com o commit no DONE do teclado —
  nunca um spam por tecla); o campo COMPACTO da casa (`CanvaField`: o
  rótulo + o BasicTextField no vidro — o molde da pesquisa do hub da
  1.2.21, NADA se corta em 36dp).
- **A PEGA DE ROTAÇÃO (UiWorkspace.kt)**: o círculo com o ponto 18dp
  acima do topo-centro da SELEÇÃO (a linha liga ao corpo); o arrasto
  escreve o ÂNGULO dedo↔centro no `rot` (graus, −180..180
  normalizado); o corpo do item GIRA desenhado (o MESMO pivô-centro do
  drawElement da engine); os joystick/botao seguem SEM rotação (o
  layout deles é derivado); o canto INF-DIR continua o
  redimensionar de sempre (o grip desenhado).
- **OS BOTÕES DA CAMADA (UiWorkspace.kt)**: o print «Renomear/
  Duplicar/Apagar dobram em 3 linhas» morre — os ÍCONES de sempre
  (rename/copy/trash) numa LINHA de 40dp cada (o rótulo no
  contentDescription; a acessibilidade segue).
- **A CURA DO HIT-TEST LATENTE (UiWorkspace.kt)**: o `ox/oy` do
  centrado do palco era IGNORADO pelo hit-test (os toques caíam
  DESLOCADOS nos ecrãs onde o palco não enche a largura — a origem
  agora é PARTILHADA pelo gesto e pelo desenho; os handles exigiam
  coords exatas).

## §3 Provas

- **test_widgets1222.cpp NOVO (5 pins)**: os kinds/espelho/nomes nos
  dois sentidos/defaults de tamanho · o serializer (o round-trip com
  o payload, o byte-a-byte nos defaults, o .goni velho que abre) · o
  slider em Play (o press ARMA e ESCREVE, o move por fração, o clamp
  fora do rect, o release deixa o valor, o span-zero degrada a vmin,
  o press fora não arma) · o toggle (o press NÃO muda o valor, o
  release no mesmo TIC alterna, o ciclo 0↔1, o dedo-que-sai não
  dispara) · o draw dos três (os QUADS EXATOS: os corpos, o trilho
  196×12 da brasa ao 50%, a barra 207×32 ao 75%, e a defesa do
  fillW<=0 que não emite).
- **A FASE 1.2.22 do c33_virtual (24 checks)**: pelo caminho REAL da
  bridge — o uiAddElement cria os TRÊS (os kinds no uiTree com os
  rects default RESOLVIDOS) · as props pela tabela (vmax=2 e
  valor=0.75 escrevem pela bridge e LÊEM pelo snapshot do inspector) ·
  o .goni transporta as chaves e REABRE com o payload · o PLAY: o
  drag do slider no rect RESOLVIDO escreve 1.5 (75% de 0..2) e o tap
  do toggle liga/desliga (o ciclo) · a limpeza (a árvore volta vazia).
- **Suite completa: 1520 testes — 1519 OK + a ambiental de sempre
  (R-039 ENOSPC do disco da sandbox; o CI é o árbitro)** ·
  **c33_virtual 1286/0 (1262 + os 24)** · o gate R-078 a 151 campos.
- **O kotlinc 2.0.21 local (o diff do CONJUNTO contra a árvore
  1.2.21)**: SÓ os ruídos esperados do classpath (os usos androidx
  NOVOS — BasicTextField/KeyboardType/ImeAction/LocalFocusManager/
  ImageVector/rotate — conferidos contra os imports do ficheiro ANTES
  do push; a lição da 1.2.19 cumpre-se).

## §4 Compat

- Os kinds NO FIM das enums (0..10 intactos) + o payload com defaults
  → os .goni antigos abrem byte a byte (o leitor: ausentes = defaults);
  um .goni NOVO numa build VELHA ignora os kinds 11..13 (a política do
  serializer — forward-compat como o InputText/ScrollVert da 1.2.7).
- O protocolo da bridge NÃO mudou (o `uiAddElement` aceita os kinds
  novos pelo vocabulário de sempre; o `setComponentProp` escreve pelas
  props novas pela MESMA tabela); o hitTestUiTree ganha os kinds — os
  BOTÕES por baixo de um slider/toggle deixam de roubar o toque (a
  cura correta do z-order; antes o hit passava ATRAVÉS).
- O registro V.ONI NÃO muda (o uiAddElement é um OP da bridge, não um
  comando V.ONI — a referência fica; os widgets chegam ao V.ONI pelas
  props do Control no adendo da fase).

## §5 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (151 — os 3 campos novos com os
três troços ligados) · gmesh_docs · ui_vocab · theme_hex (0 hex fora
do Theme) · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity · scope · release-identity
1.2.22/185.

## §6 O que testar no C33

1. **A paleta** — abra a aba UI (o botão «UI» da barra de topo): a
   paleta tem Slider/Toggle/Barra de vida ATIVOS (a fila «em breve»
   desapareceu); toque cada um: o widget nasce no centro do palco.
2. **As propriedades** — selecione um Slider no canva: a secção
   PROPRIEDADES mostra x/y/w/h/rot + mínimo/máximo/valor; escreva
   0.5 no «valor» e toque DONE: o botão do slider MEXE para o meio.
3. **O texto da label** — crie um Texto, selecione-o e edite o campo
   «texto» nas PROPRIEDADES: o texto do elemento muda (não só o nome
   da camada — o print morre).
4. **A rotação no canva** — selecione um elemento e arraste o CÍRCULO
   acima do topo-centro: o corpo GIRA à volta do centro; o valor rot
   aparece no campo das propriedades.
5. **A barra de vida** — crie-a e ponha o valor 0.75: o
   preenchimento desenha 3/4 na brasa.
6. **O PLAY** — entre em Play: arraste o botão do slider (o valor
   acompanha o dedo); toque no toggle (liga; toque de novo: desliga);
   o botão do joystick continua vivo FORA dos widgets.
7. **Os botões da camada** — a linha do selecionado mostra os ÍCONES
   renomear/duplicar/apagar NUMA linha só (nada dobrado em 3).

## §7 Dívida honesta

- O Inspector C++ CLÁSSICO (o fallback) mostra os widgets com as
  linhas comuns (x/y/w/h/cor/visível) mas SEM as linhas vmin/vmax/
  valor (o uiInspectorPlanControl fica como está — o Inspector
  COMPOSE publica-as pela tabela; a tabela de alinhamento do Bloco F
  decide se entram no clássico).
- O toggle/barrinha não têm ESTADO de armado visual no draw (o flip é
  instantâneo — o feedback visual do press fica para o polish; o
  contrato do valor está aferrado).
- A V.ONI ainda não lê/escreve as props dos widgets por NOME (o
  adendo da fase — o acesso reflexivo — cobre o Control inteiro).
