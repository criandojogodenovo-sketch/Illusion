# RELATORIO-1.2.16.md — O IMPORT DA ANIMAÇÃO + O DOCK REDIMENSIONÁVEL (o Bloco D da fase de paridade)

> Campanha 1.2.16 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco D de 8)
> **Identidade da build: versionCode 179 · versionName '1.2.16'**
> (app/build.gradle — o gate R-015 afere o par.)
> O pedido do dono: «Animação: painel compacto ancorável e redimensionável
> (estilo Godot); keyframes só no canal selecionado; lista de clips;
> importar animação.»

## §0 Sumário em uma frase

O bloco fecha a ÚLTIMA porta que faltava na Animação Compose: o IMPORT —
o botão «Importar…» da timeline manda o .gm irmão do glb/fbx importado ao
TIC SELECIONADO pelo op `animAttachGm` da bridge (o MESMO `attachGAnim`
do apply do C++: retargeting POR NOME de joint, o AnimationPlayer NASCE
se faltar, o eco volta com a contagem clips/unmapped) — e dá ao dock
inferior a PEGA de redimensionamento estilo Godot (a altura arrasta NO
TOPO, com o clamp por separador: a Animação até 50% do corpo, os outros
~35%; a viewport nunca perde a metade).

## §1 O que foi feito

- **A PORTA DO IMPORT (a bridge)** — `animAttachGm`
  (app/src/main/cpp/editor-bridge/EditorBridge.cpp): lê o .gm do storage
  do projeto (`readGAnim`), anexa ao TIC do handle pelo `attachGAnim` (a
  FONTE ÚNICA da F3 — o retargeting POR NOME; `unmapped` conta os joints
  sem correspondência), o `AnimationPlayer` nasce se faltar, o eco volta
  pela fila `fsResults` COM a contagem (o `requestFs` da UI espera por
  ele), a cena fica SUJA (o autosave vê o attach como edição — o padrão
  do setComponentProp) e a linha do attach vai ao engine.log (a Consola
  lê o tail). As RECUSAS honestas: o handle torto, o ficheiro ausente,
  os bytes que não são .gm, o ficheiro sem clips utilizáveis e o
  RE-IMPORT (a guarda de duplicados da F3 diz O QUE aconteceu — «os
  clips já estão no TIC», nunca um «sem clips» mentiroso).
- **O BOTÃO «IMPORTAR…» (a UI)** — `AnimationWorkspace.kt`: o seletor de
  ficheiros do projeto (o MESMO `pickProjectImport` do AssetsPanel) → o
  `fsImport` (o conversor escreve o .gm irmão) → o FIM do import dispara
  o `animAttachGm` no TIC selecionado → a mensagem diz o que entrou
  («N clip(s) importados» / «N joint(s) sem correspondência (engine.log)»).
  Tudo em `runCatching` (a regra da casa).
- **O DOCK REDIMENSIONÁVEL (estilo Godot)** — `EditorOverlay.kt`: a
  `HDragHandle` (a gémea horizontal da `VDragHandle` de 1.2.1) no TOPO
  do dock; a altura (`dockHeightDp`) SOBREVIVE à rotação (saveable); o
  clamp por separador vive no `EditorBottomDock`: a Animação até 50% do
  corpo (a timeline pede espaço), os outros ~35%, o chão de 96dp (a
  fila + conteúdo útil — nunca um dock inútil de 2 linhas); a viewport
  nunca perde a metade (o invariante de 1.2.1 segue intocado — é de
  LARGURA e o dock é dokado POR BAIXO).
- **O QUE JÁ VIVA (recapitulado para a rastreabilidade)**: as faixas POR
  CANAL (Posição/Rotação/Escala + as de joint do esqueleto) e o `addKey`
  que escreve SÓ no canal pedido (target+element — o print do dono
  «arrastar a barra afetava Position+Rotation+Scale» morreu na F4/1.2.2);
  a lista «Clips (N) ▾» com nome+duração (o snapshot `animation`); o modo
  compacto do dock (1.2.10).

## §2 Provas

- **4 pins NOVOS** (tests/test_animimport1216.cpp): o botão pela ponte
  (o eco com a contagem; o player NASCE no SELECIONADO — um decoy criado
  antes fica LIMPO; a cena SUJA; a linha no log); o retarget conta 1
  joint sem mapa (o eco diz QUANTOS, o log diz o NOME); as recusas
  honestas (as 4 mensagens + o re-import duplicado com a verdade); o
  clip publicado na PORTA da timeline (o snapshot `animation` — a lista
  «Clips (N) ▾» lê exatamente ele).
- **MUTAÇÕES COLADAS** (aplicadas e VERMELHAS, revertidas):
  - **M-Ia** — o eco perde a contagem (fsOk SEM payload) → 3 pins
    vermelhos (pins 1/2/3 — a UI ficaria sem saber o que entrou).
  - **M-Ib** — o attach ao 1.º TIC da cena em vez do handle pedido → o
    pin 1 vermelho (o player NASCEU NO DECOY — a animação entraria
    noutro TIC).
- **FASE 1.2.16 do c33_virtual** (14 checks NOVOS): o .gm irmão no
  projeto (o `writeGAnim` da casa); o attach ao SELECIONADO no caminho
  REAL da bridge com o eco (2 clips); o player NASCE com os clips; a
  LISTA da timeline publica os importados; a linha no engine.log; a cena
  SUJA; o RETARGET com 1 joint sem mapa (eco + log com o NOME); o
  RE-IMPORT com a mensagem da verdade (duplicados) e o TIC segue com 2
  clips.
- c33_virtual: **1226/0** (1212 + os 14 da FASE 1.2.16).
- Suite completa: **1507 testes — 1506 OK + a ambiental de sempre**
  (R-039 ENOSPC; o CI é o árbitro).
- **kotlinc 2.0.21 local** (o perfil da casa — sem o classpath
  android/compose): 0 erros REAIS nos .kt do bloco — o diff contra a
  árvore da 1.2.15 só tem o ruído esperado do classpath ausente (as
  novas chamadas seguem os MESMOS moldes do AssetsPanel/AudioTab: o
  `pickProjectImport` + o `requestFs` dentro de `LaunchedEffect`/
  `scope.launch`).
- Gates TODOS verdes DEPOIS da última edição de docs (§4).

## §3 Compat

- O op `animAttachGm` é NOVO na bridge (nenhum cliente antigo o manda);
  os ops de sempre seguem byte a byte. O `attachGAnim` (a FONTE ÚNICA)
  NÃO mudou — o bloco só lhe abriu a porta da bridge.
- O dock: a altura default continua 188dp no saveable; o CLAMP aplica-se
  na renderização (a Animação num corpo de ~290dp do C33 mostra ~145dp
  — o «ocupa o ecrã todo» do print morre no clamp); a pega só escreve
  valores coeridos. O dock RECOLHIDO segue byte a byte (o peek de
  sempre).

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148) · gmesh_docs · ui_vocab ·
theme_hex · hierarchy · D20 · jni_parity · projects_ui · overlay ×2 ·
reload · glyph · check_main · link_parity · scope · release-identity
1.2.16/179.

## §5 O que testar no C33

1. **O import** — com um TIC selecionado na aba Animação, toque
   «Importar…» e escolha um .glb/.fbx COM animação: o seletor fecha, a
   mensagem diz quantos clips entraram e a lista «Clips (N) ▾» passa a
   listar os clips importados (nome + duração).
2. **O retarget** — importe o MESMO ficheiro a um TIC com OUTRO
   esqueleto: a mensagem diz quantos joints ficaram sem correspondência
   (os nomes no engine.log/Consola).
3. **A pega do dock** — abra a Animação no dock inferior e ARRASTE a
   faixa fina no TOPO: o dock cresce/encolhe ao vivo; em ANY separador a
   viewport NUNCA encolhe abaixo de metade do corpo.
4. **O canal selecionado** — o «+ chave» de CADA faixa escreve só nela
   (a Posição não mexe a Rotação — o print do dono de 1.2.9).

## §6 Dívida honesta

- A pega de redimensionamento é camada Kotlin/Compose: o c33_virtual
  aferra a PONTE e os DADOS (o eco, o player, o snapshot da timeline, o
  log); o ARRASTO físico no C33 REAL segue **não verificado sem o
  device** (o layout afervel-se pelo overlay_layout_check no CI).
- Os clips de UI (UiPos/UiColor/UiAlpha) continuam «em breve» honesto na
  timeline (o otherTracks conta; o print avisa) — o plano do dono não os
  pedia neste bloco.
