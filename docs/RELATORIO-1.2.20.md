# RELATORIO-1.2.20.md — O NASCIMENTO À FRENTE DA CÂMERA + O CORPO DO NPC + A LINHA POSITIVA (o Bloco A da fase dos prints 1.2.19)

> Campanha 1.2.20 · 2026-12-07 · branch `wip/paridade-1.2.13` (a fase
> dos prints do C33 1.2.19 — Bloco A de 6 + o adendo V.ONI)
> **Identidade da build: versionCode 183 · versionName '1.2.20'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (os prints do C33 1.2.19): «Água, Vegetação e NPC
> aparecem na Hierarquia, draws 0, nada se vê na cena».

## §0 Sumário em uma frase

O TIC deixa de nascer CEGO na origem (fora do enquadramento quando a
câmara mexeu — a causa nº 1 dos «draws 0») e passa a nascer À FRENTE DA
CÂMERA (o XZ do alvo da órbita, alinhado ao snap da barra); o NPC ganha
o CORPO VISÍVEL de sempre (o cubo lit — a causa nº 2: o preset era
Transform+NpcComp+Collider e NÃO TINHA NADA a desenhar, BY DESIGN); e o
diagnóstico ganha o PAR HONESTO — a LINHA POSITIVA `reportDrawn` (o
passe diz O QUE desenhou: draws, vértices, pos e escala na Consola) ao
lado da linha do motivo, com a lição R-076 (`precision highp int` no FS)
colada nos shaders que faltavam.

## §1 O que foi feito

- **O NASCIMENTO À FRENTE DA CÂMARA (Presets.h/.cpp · main.cpp)**: o
  `createTicFromPreset` ganha o parâmetro OPCIONAL `birthPos` — o XZ do
  ALVO da órbita do editor (o sítio para onde o dono OLHA), o Y continua
  o de sempre do preset (assente no chão: 0.55 os corpos, 0.5 a água e
  os restantes, 0 o terreno no ramo dele, 2 o prego da corda). O
  `createTicUndoable` do main passa `g_camera.target` com o alinhamento
  ao snap da barra (`g_snapValue > 0` arredonda o XZ; 0 = livre — o
  contrato da grelha de sempre). `nullptr` = a ORIGEM de sempre
  (byte a byte — o `populateStarter` e os pins antigos NÃO mudam um
  byte). Os SINGLETONS LÓGICOS (WorldEnvironment · Wind) ficam SEMPRE
  na origem (o «sítio» não importa a eles — o 1.º ATIVO manda).
- **O CORPO DO NPC (Presets.cpp)**: o preset Npc ganha o MeshRenderer
  do cubo (o MESMO contrato visual do PlayerBody3D — o main passa o
  cubo e o litMaterial de sempre); a lógica segue INTACTA (NpcComp +
  a área de deteção do Collider trigger + SEM BodyComp). ANTES: o
  preset era Transform+NpcComp+Collider — NADA a desenhar (o print
  «NPC … draws 0, nada se vê» era o desenho BY DESIGN, não um bug do
  render).
- **A LINHA POSITIVA (render/DrawDiag.h/.cpp · main.cpp)**: o
  `reportDrawn` NOVO loga O QUE O PASSE FEZ — draws, vértices, pos e
  escala (o dono VÊ na Consola a diferença entre «desenhou mas está
  fora do enquadramento» (pos/escala na linha) e «não desenhou» (a
  linha do motivo)). Edge-triggered como o `report` de sempre: 1 linha
  por nascimento/recuperação — nada por frame (o anti-spam da casa); o
  teto de 64 entradas segue o de sempre. O CICLO honesto: um MOTIVO
  novo APAGA a positiva (o TIC deixou de desenhar) e a RECUPERAÇÃO
  volta a logá-la — o par «voltou a desenhar» + o que o passe fez.
  Chamado nos passes da ÁGUA, da VEGETAÇÃO e da CORDA (os três do
  print do dono; a malha comum já tem o contador do DrawStats).
- **OS MOTIVOS COM OS NÚMEROS (main.cpp)**: a linha da pegada ZERO da
  água agora DIZ a escala e a pos («escala (0.0, 1.0, 0.0), pos (7.5,
  0.5, -3.0)» — o dono vê O QUÊ aumentar); a da densidade×raio da
  vegetação idem (os valores de cada um).
- **A LIÇÃO R-076 COLADA NOS QUE FALTAVAM (Material.cpp ·
  ParticleShader.h · Renderer.cpp)**: `precision highp int` no FS do
  PBR do Material (o FS USA ints: uSplat/uAlphaMode/uTwoSided/
  uAuthoredLightState — o default GLES de int no FS é MEDIUMP e o
  GE8320 não perdoa), no FS das partículas e nos FS base+SDF do
  Renderer (estes nem usam inteiros, mas A DEFESA FICA — o molde da
  casa; o bulk segue em mediump float). A água (WaterShader) e a
  vegetação (VegetationShader) JÁ nasceram com a lição (1.2.9); a
  corda documentou o «SEM ints no FS» no próprio sítio.
- **O SINAL POSITIVO DO glGetError (main.cpp)**: o `firstDrawGlCheck`
  de sempre dizia apenas o ERRO (1× por sessão por renderer); agora
  diz também o LIMPO («o 1.º draw do passe da água correu limpo
  (glGetError OK)») — o dono distingue «o driver rejeitou o passe» de
  «o passe correu e o problema é outro».

## §2 Provas

- **test_presets.cpp (+2 pins)**: `preset_1220_nasce_a_frente_da_camara`
  — o birthPos (7.25, −3.5) aplica o XZ ao PlayerBody3D/Água/Corda/
  Luz Direcional com o Y de cada um INTACTO (0.55 · 0.5 · 2.0 · o da
  luz) e o `nullptr` = a origem BYTE A BYTE; a água mantém a pegada
  8×8 de sempre. `preset_1220_o_npc_tem_corpo_visivel` — o MeshRenderer
  EXISTE, a lógica (NpcComp + a área trigger + sem BodyComp) segue.
- **test_drawdiag1214.cpp (+2 pins)**: a linha positiva é
  edge-triggered (1× o nascimento, SILÊNCIO nos frames seguintes; o
  MOTIVO novo apaga-a e a RECUPERAÇÃO re-loga o par honesto — o ciclo
  completo nasce/motivo/recupera) e CHEGA AO TAIL do engine.log (a
  Consola lê-a — com o nome do TIC, os draws e a pos formatada).
- **c33_virtual.cpp — a FASE 1.2.20 (10 checks)**: pelo caminho REAL da
  bridge (`createTic` com a câmara a olhar (7.3, −3.2) e o snap 0.5):
  a ÁGUA nasce NO ALVO (7.5, −3.0 — o snap alinhou) com o Y/escala de
  sempre; a VEGETAÇÃO e o NPC no MESMO sítio; o NPC TEM CORPO (o cubo
  do main) e a lógica segue; a linha POSITIVA (com o renderer ok) ou o
  MOTIVO honesto (sem renderer no harness — o diagnóstico NUNCA cala)
  chega ao engine.log; o corpo do NPC desenha pelo passe da malha (o
  caminho comum, independente do renderer da água). NOTA HONESTA: o
  harness usa o glstub — o draw aqui NÃO prova o GPU real (o passe da
  água só desenha de facto no device; a linha positiva + o glGetError
  do 1.º draw são o par de diagnóstico no C33).
- **Suite completa: 1515 testes — 1514 OK + a ambiental de sempre
  (R-039 ENOSPC do disco da sandbox; o CI é o árbitro)** ·
  **c33_virtual 1262/0 (1252 + os 10)**.

## §3 Compat

- O `birthPos` é OPCIONAL com default nullptr: TODOS os chamadores
  antigos (o `populateStarter`, os pins, o loader) ficam BYTE A BYTE
  (a origem de sempre); só o «+» do editor (o `createTicUndoable`)
  passa o alvo da câmara.
- O NPC NOVO ganha o MeshRenderer; os .goni ANIGOS (NPC sem
  MeshRenderer) abrem como SEMPRE (o componente é opcional — quem não
  está no ficheiro não nasce; o loader nunca inventa corpo).
- O protocolo da bridge NÃO mudou um byte (o op `createTic` é o de
  sempre — o nascimento é TRANSPARENTE para a UI); o `reportDrawn` é
  interno ao engine.log (a Consola lê o tail que JÁ existia).
- O `precision highp int` não manda nada novo ao driver (highp int é
  obrigatório em GLES 3.0 no FS para inteiros; a diferença é que o
  default MEDIUMP deixava o GE8320 à sorte) — os shaders que já
  desenhavam seguem idênticos.

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148 — nenhum campo novo na tabela;
o bloco é comportamento de CRIAÇÃO, não de reflexão) · gmesh_docs ·
ui_vocab · theme_hex (0 hex fora do Theme) · hierarchy · D20 ·
jni_parity · projects_ui · overlay ×2 · reload · glyph · check_main ·
link_parity · scope · release-identity 1.2.20/183.

## §5 O que testar no C33

1. **O nascimento à frente** — abra um projeto, ORBITE a câmara para
   um sítio qualquer e toque «+» → Água: a mancha de água nasce ONDE
   a câmara olha (não na origem, longe); repita com Vegetação, NPC e
   PlayerBody3D — TODOS nascem à frente.
2. **O NPC visível** — crie um NPC: o cubo lit aparece na cena (com a
   área de deteção invisível de sempre); a Hierarquia lista o Npc
   como antes; em Play o diálogo/interação segue como na 1.2.12.
3. **O par honesto na Consola** — crie uma Água e abra a Consola: a
   linha POSITIVA diz os draws/vértices/pos/escala («o TIC «Agua»
   (Água) desenha — 1 draw, 384 vértices, pos (…), escala (…)»); se
   a água NÃO desenhar, a linha do MOTIVO diz porquê COM os valores
   (a pegada, o renderer, o glGetError).
4. **A pegada ZERO com números** — crie uma Água e ponha a escala X/Z
   a 0 no Transform: a Consola diz a escala e a pos exatas (o que
   aumentar — sem adivinhação).
5. **O sinal limpo do driver** — no 1.º draw de cada passe (água/
   vegetação/corda) a Consola diz «correu limpo (glGetError OK)» —
   se o C33 ainda não desenhar a água com o passe limpo, o motivo
   está FORA do GL (a pos/escala na linha positiva apontam-no).

## §6 Dívida honesta

- O harness (glstub) não prova o GPU real: a linha positiva da água/
   vegetação só dispara no device (no stub o renderer reporta !ok e o
   MOTIVO honesto é o que chega) — o par de diagnóstico no C33 é o
   árbitro final, como sempre.
- A câmara do editor começa a olhar a ORIGEM (o alvo inicial de
   sempre): o primeiro TIC de um projeto NOVO nasce na origem (o
   mesmo sítio de sempre — byte a byte); o à-frente só difere quando
   o dono ORBITA antes de criar (o fluxo do print).
- Os prints do dono 1.2.19 também apontam o LAYOUT (top bar alta,
   painéis de 1-2 linhas, o search do Hub cortado — o Bloco B) e a
   aba UI (Bloco C): seguem nas próximas releases desta fase, na
   ordem do pedido.
