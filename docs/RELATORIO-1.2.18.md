# RELATORIO-1.2.18.md — O SELETOR DE COR (o Bloco F da fase de paridade)

> Campanha 1.2.18 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco F de 8)
> **Identidade da build: versionCode 181 · versionName '1.2.18'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (a auditoria dos prints do C33 1.2.9): «RGBA: os campos
> de cor são GIGANTES e não há seletor de cor.»

## §0 Sumário em uma frase

Toda a prop `hex` da tabela de reflexão (a 1.2.13) desenha AGORA o seletor
compacto — a amostra grande + o hex num campo só (#RRGGBB[AA]) + os
sliders Matiz/Saturação/Luminosidade/Opacidade — e os 4 campos de texto
R/G/B/A de largura inteira MORREM; a matemática (HSL↔RGB, o hex, a ponte
linear↔sRGB da prop `linear`) vive em `ColorMath.kt` como FUNÇÕES PURAS
aferradas por pins que CORREM no CI.

## §1 O que foi feito

- **O SELETOR (InspectorPanel.kt · `ColorField`)**: a `ArrayField`
  despacha as props `hex` ao `ColorField` novo — a AMOSTRA de 28dp +
  o campo HEX compacto (uma linha, com o «Aplicar» e a recusa honesta
  «Hex inválido — usa #RRGGBB ou #RRGGBBAA.») + os 4 SLIDERS (o Matiz
  pinta a faixa com o MATIZ puro — «caminha o arco-íris» ao arrastar;
  Saturação/Luminosidade/Opacidade pintam com a cor corrente; o valor ao
  lado em graus/percentagem). O commit viaja SÓ no fim do arrasto
  (`onValueChangeFinished` — o molde do `PropSlider` da aba Áudio; nunca
  um spam à bridge por frame) e honra o TAMANHO da prop (vec3 sem alfa,
  vec4 com).
- **A PONTE LINEAR**: o espaço dos sliders é o sRGB de EXIBIÇÃO (o que o
  olho vê na amostra); a prop `linear` (a 1.2.13) diz que a ENGINE guarda
  LINEAR — as portas `srgbToLinear`/`linearToSrgb` fazem a ponte com a
  curva sRGB EXATA (a peça a peça, a mesma do ColorSpaces do Compose).
- **A MATEMÁTICA (ColorMath.kt · NOVO)**: `rgbToHsl`/`hslToRgb`
  (round-trip exato), `parseHexColor`/`formatHexColor` (o campo
  compacto; a=1 OMITE o alfa), `srgbToLinear`/`linearToSrgb` — tudo
  PURO (zero Compose, zero android), TUDO clampado à gama [0,1] (a
  defesa de sempre: a UI nunca manda à engine um número fora da tabela).
- **O QUE JÁ VIVA (recapitulado)**: as props `hex` na tabela de reflexão
  (1.2.13 — a Light/Água/Partículas/Névoa/tint… TODAS ganham o seletor
  sem uma linha nova na bridge); o `linear` publicado no protocolo; o
  chip de cor antigo de 15dp (morre — a amostra de 28dp do seletor é a
  leitura).

## §2 Provas

- **ColorMathTest.kt NOVO** (tests-java/overlay-diag/ — corre no gate
  `test_overlay_diag.sh` COM kotlinc 2.0.21): os casos canónicos
  (vermelho H=0 · verde H=120 · azul H=240 · branco/preto/cinza S=0) ·
  os ROUND-TRIPS HSL↔RGB (h×s×l = 52×11×9 amostras; o matiz a ±0.6°; a
  nota honesta dos PÓLOS preto/branco onde a saturação é irrecuperável
  por definição) · o CICLO do matiz (360≡0; −120≡240) · o HEX (parse de
  6/8 dígitos com e sem #, as recusas de 4 dígitos/não-hex/vazio, o
  format que OMITE o alfa a=1, o round-trip #336699) · os CLAMPS
  (nunca um byte fora da gama) · a PONTE LINEAR (0↔0, 1↔1, 0.5 sRGB ≈
  0.214 linear, o round-trip a ±0.0005 em 65 amostras).
- **kotlinc 2.0.21 local** (o perfil da casa): os únicos erros NOVOS
  contra a árvore 1.2.16 são o RUÍDO do classpath android/compose
  (Slider/Spacer/copy — os MESMOS que a baseline tem no AudioTab/
  EditorTopBar/AnimationWorkspace); o erro REAL do rascunho (o `vecN`
  que a PropInfo não publica) foi apanhado e curado ANTES do commit (o
  tamanho autoritativo é o do VALOR — a tabela lê vec3/vec4 sempre
  completos).
- **Gates verdes DEPOIS da última edição de docs** (§4).
- Sem pins C++ NOVOS: a bridge NÃO mudou um byte (o contrato do
  setComponentProp é o de sempre — o vetor inteiro).

## §3 Compat

- O COMMIT é o MESMO contrato de sempre: o vetor completo
  (3 componentes nas vec3, 4 nas vec4 — o tamanho que a prop publica).
  Nenhuma prop nova, nenhum campo novo no protocolo, a bridge intocada.
- As props `hex` SÓ LEITURA continuam no ramo de leitura de sempre (o
  seletor só nasce nas editáveis).
- O `ColorMath.kt` é `internal` do pacote editor (nenhum .goni, nenhum
  protocolo o lê).

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex (0 hex fora do Theme — as cores do seletor são COMPUTADAS) ·
hierarchy · D20 · jni_parity · projects_ui · overlay ×2 · reload ·
glyph · check_main · link_parity · scope · release-identity 1.2.18/181.

## §5 O que testar no C33

1. **A amostra + o hex** — selecione um TIC com cor (a Luz, o tint da
   Malha, a Névoa do Ambiente): a linha da cor é AGORA a amostra +
   o campo #RRGGBB (os 4 campos gigantes morreram).
2. **Os sliders** — arraste o Matiz: a faixa caminha o arco-íris e a
   AMOSTRA muda ao vivo; o commit só entra ao LARGAR (o snapshot seguinte
   confirma — a cena fica suja UMA vez, não por frame).
3. **O hex** — escreva #FF8040 e toque «Aplicar»: a amostra salta para
   o laranja; um hex torto mostra o aviso e NADA envia.
4. **A prop linear** — uma cor LINEAR (a tabela diz): a amostra mostra
   a cor de EXIBIÇÃO (a ponte sRGB) e o commit volta a LINEAR (o valor
   no snapshot confere com o que estava ANTES de abrir o seletor).
5. **O alfa** — uma prop com 4 componentes traz o slider Opacidade; as
   vec3 (o tint) NÃO trazem (o contrato do tamanho).

## §6 Dívida honesta

- Os sliders não têm a FAIXA GRADIENTE clássica dos editores de desktop
  (o arco-íris inteiro na faixa do Matiz): a faixa pinta-se com a COR
  CORRENTE (o Matiz com o matiz puro) — a decisão é a ROBUSTEZ no C33
  (o Slider do material3 não expõe a faixa a um Brush sem cópia do
  componente; a leitura da cor não perde nada). O gradiente entra se o
  dono pedir.
- O toque no slider com o IME aberto pode pedir dois toques (o primeiro
  fecha o teclado — o comportamento Compose de sempre).
