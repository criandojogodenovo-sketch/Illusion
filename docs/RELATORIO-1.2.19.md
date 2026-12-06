# RELATORIO-1.2.19.md — O PICKER DE ASSETS + O HEIGHTMAP DO TERRENO (o Bloco G da fase de paridade)

> Campanha 1.2.19 · 2026-12-06 · branch `wip/paridade-1.2.13` (a FASE DE
> PARIDADE E REPARAÇÃO do dono — Bloco G de 8)
> **Identidade da build: versionCode 182 · versionName '1.2.19'**
> (app/build.gradle — o gate R-015 afere o par).
> O pedido do dono (a auditoria dos prints do C33 1.2.9): «não consigo
> atribuir a malha importada ao Player» e «não dá para importar terreno
> (heightmap PNG)».

## §0 Sumário em uma frase

A prop de asset do Inspector deixa de ser UM CAMPO DE TEXTO (a 1.2.13) e
ganha o PICKER com a lista da ENGINE (o objeto aditivo `"assets"` do
snapshot — a MESMA do seletor C++); a atribuição vai pela FONTE ÚNICA de
sempre (o `applyAssetPick`: o bind REAL do mesh/textura + o fit 0.8.9 +
os 5 slots GTB1 + o undo), e o TerrenoComp ganha o IMPORT do heightmap
PNG (o resample bilinear com a amplitude em unidades de mundo, o undo
pela pilha da ESCULTURA — a pincelada gigante).

## §1 O que foi feito

- **O CATÁLOGO NO SNAPSHOT (EditorBridge.cpp)**: o objeto ADITIVO
  `"assets"` publica `{meshes:[…], textures:[…]}` pelas portas novas do
  Host (`assetCount`/`assetAt` — a FONTE ÚNICA é o `refreshCatalog` do
  main; o teto 256 do orçamento, o molde do objeto `audio` da 1.2.11). A
  UI NUNCA hardcodifica listas (a regra da 1.1.0 estendida aos assets).
- **O OP `assetAssign` (a ponte final da FONTE ÚNICA)**: `{handle, kind
  ("mesh"|"texture"), slot (0..4), rel, reqId}` → o Host do main corre o
  MESMO `applyAssetPick` do seletor C++ (o bind pelo GpuAssets + o fit
  uniforme 2/maior-eixo + o auto-bind dos 5 slots do GTB1 + o `pushUndo`
  do g_undo); `rel ""` = LIMPAR (o none de 1.ª classe da 0.8.12 — o slot
  sai pelo deferred free do ponto seguro); `rel "cube"` (kind mesh) = o
  cubo procedural de sempre. O eco volta pela fila fsResults COM a
  mensagem (o toast do C++; a UI Compose mostra-a) e a cena fica SUJA.
- **AS RECUSAS HONESTAS (na bridge E no main)**: o kind desconhecido
  recusa NA BRIDGE (o Host NEM é chamado — o «clip» da aba Áudio não
  passa pelo seletor de malhas); o handle torto recusa; o rel fora do
  catálogo recusa com O MOTIVO («importe-o na aba Assets primeiro»); o
  TIC sem MeshRenderer recusa dizendo O QUÊ falta; a carga que falha
  mantém o estado ANTERIOR (o contrato do applyAssetPick de sempre).
- **O OP `terrainHeightmap`**: `{handle, src (o staged ABSOLUTO do
  picker SAF — o MESMO contrato do `src` do fsImport), amp, reqId}` → o
  Host lê o ficheiro (`fileapi::readAll`), decodifica o PNG (`loadPng`
  — o caminho REAL do device) e aplica à grelha global.
- **A MATEMÁTICA (TerrainComp::applyHeightmap · PURO/GL-free)**: o
  resample BILINEAR da imagem (RGBA 8-bit) à grelha GLOBAL;
  `h = (lum − 0,5) × amp` com a luminância Rec.709 (o olho pesa o
  verde; o cinza-médio 0x80 fica EM VOLTA de 0 — a patch pronta a
  esculpir); o amp não finito vira 1.0 (a defesa de sempre); as
  entradas tortas (null/0×N) não tocam na grelha; `markAllDirty` no
  fim (o render re-sobe os chunks TODOS — a patch inteira mudou).
- **O UNDO DO TERRENO PELA PILHA CERTA**: o TicSnap NÃO captura uma
  grelha PLANA (o flat = vazio do serializer — a otimização da
  fase/terreno T1), logo o `pushUndo` dos TICs NÃO repõe o heightmap.
  O caminho é o `SculptUndoStack` da escultura T2: o import empurra a
  PINCELADA GIGANTE (o rect inteiro [0..gridX−1]×[0..gridZ−1] com o
  antes/depois das ALTURAS — os pesos ficam de fora, intocados); o seq
  partilhado faz o interleaving honesto com o g_undo dos TICs (o
  dispatcher do main decide quem sai primeiro — o MESMO de sempre). O
  orçamento da pilha (6 MB) cabe o pior caso 8×8 (257×257 alturas ×2 ≈
  528 KB); quem NÃO cabe fica SEM undo com o aviso no log (a regra da
  pincelada).
- **A UI (InspectorPanel.kt)**: a prop `t` com semântica conhecida
  desenha o `AssetField` — o valor honesto (o placeholder da engine:
  «(primitiva)»/«(sem)») + o botão que abre o `AssetPickerDialog` (a
  lista do catálogo + «(nenhum)»/«cubo» nos meshes + o vazio honesto
  «importe na aba Assets»); o MeshRenderer vai pelo `assetAssign`
  (FONTE ÚNICA); o TerrenoComp escreve a REF pela tabela de reflexão
  (o renderer resolve texPath AO DESENHAR — main.cpp:450; o caminho É
  o dado); o clip de áudio FICA no texto (a aba Áudio é a porta dele).
  O TerrenoComp ganha o bloco «amplitude do heightmap» + «Importar
  heightmap…» (o MESMO pickProjectImport SAF das abas; a recusa da
  amplitude ≤ 0 é honesta).
- **O EditorClient**: o `AssetsCatalog` decodifica o objeto aditivo
  (defaults vazios — a bridge velha segue byte a byte); os helpers
  `assignAsset`/`importTerrainHeightmap` esperam o eco pelo requestFs
  (o molde do animAttachGm da 1.2.16) e devolvem null em sucesso.

## §2 Provas

- **test_assetpicker1219.cpp NOVO (4 pins)**:
  1. **A matemática pura** — o xadrez 2×2 com amp 4: os 4 cantos da
     grelha 65×65 = ±amp/2 EXATOS; o centro e os meios das arestas = 0
     (a média bilinear); o amp dobra linear; o cinza 0x80 ≈ 0; as
     defesas (null/0×N não mexem; o amp NaN vira 1.0); o markAllDirty
     suja os 4 chunks.
  2. **O op assetAssign pela ponte** — o envelope (handle/kind/slot/
     rel) viaja INTEIRO ao Host; o eco ok traz a msg + a cena SUJA; a
     RECUSA ecoa fsErr com a mensagem EXATA; o kind «clip» recusa na
     bridge (o Host nem é chamado); o handle torto recusa.
  3. **O op terrainHeightmap com PNG REAL** — o `encodePngRgba` (o
     MESMO encoder das thumbs) escreve o xadrez; o Host lê+decodifica+
     aplica (o TRIO do main); as alturas nascem com amp 6 → cantos ±3;
     as recusas honestas (sem TerrenoComp, o caminho relativo, o
     ficheiro ausente).
  4. **O catálogo no snapshot** — a ordem preservada, o teto 256, e a
     AUSÊNCIA quando o Host não publica (a bridge velha segue igual).
- **MUTAÇÕES (coladas)**:
  - **M-Ga** — o `assetAssign` devolve fsOk mesmo na recusa do Host →
    `assetpicker1219_o_op_assetassign_pela_ponte FALHOU
    (test_assetpicker1219.cpp:354 — "a recusa ecoa fsErr")`; reposta →
    verde.
  - **M-Gb** — o `applyHeightmap` esquece o `markAllDirty` →
    `heightmap1219_a_matematica_pura_do_resample FALHOU
    (test_assetpicker1219.cpp:267 — "o import suja TODOS os chunks")`;
    reposta → verde.
- **FASE 1.2.19 do c33_virtual (26 checks NOVOS · 1252/0 no total)**:
  o catálogo publica no snapshot (o mesh E a textura legado); o
  PlayerBody3D (o TIC do print) recebe a malha importada com o BIND
  REAL (o `Mesh*` — não só o caminho), o prim limpo, o FIT uniforme
  0.5 (o AABB x±2 → alvo 2/maior 4), a linha no engine.log e o UNDO
  repõe; as recusas honestas (fora do catálogo com o motivo; o TIC sem
  MeshRenderer diz O QUÊ falta); a textura entra no slot 0 com o BIND
  real (o `Texture*` pelo pipeline); o heightmap PNG entra no Terreno
  (amp 6 → cantos ±3, a grelha esculpida, o log) e o UNDO repõe o
  terreno LISO (a pincelada gigante na pilha da escultura); a cena
  fica SUJA.
- **Suite completa: 1511 testes — 1509 OK + 2 conhecidos** (a
  ambiental de sempre R-039 ENOSPC do disco da sandbox — errno 28, o CI
  é o árbitro; e o `ctx_state_vc_bate` da VERSÃO, que fica verde com o
  STATE.md DESTE commit).
- **kotlinc 2.0.21 local** (o perfil da casa): o diff do CONJUNTO de
  erros contra a árvore 1.2.18 (InspectorPanel/EditorClient/
  AnimationWorkspace) ficou SÓ com o ruído do classpath android/compose
  (LocalContext/pickProjectImport/suspend-em-cascata — os MESMOS que a
  baseline). O erro REAL do rascunho foi apanhado e curado ANTES do
  commit: **o KDoc do AssetsCatalog dizia "assets/*.gmesh" e a
  sequência «barra-asterisco» ABRIA UM COMENTÁRIO ANINHADO** (o
  "Unclosed comment" que engolia o EditorClient INTEIRO — A LIÇÃO DA
  1.2.13 REPETIDA; o KDoc agora reescreve sem a sequência E documenta
  a lição no próprio sítio).
- **A LIÇÃO DO HARNESS (o SEGV curado)**: a FASE 1.2.19 trocava o
  `g_storage` sem RECONSTRUIR o `g_texCache`/`g_pipeline` e sem
  religar o `g_gpu.setPipeline` — a textura do picker passava pelo
  pipeline VELHO a apontar o storage MORTO (use-after-free → SEGV na
  1.ª textura). A sequência do boot (cache+pipeline nascem COM o
  storage; o GpuAssets aponta ao pipeline VIVO) está agora colada na
  própria FASE com a NOTA — quem trocar o storage numa fase futura não
  volta a cair.
- **Gates verdes DEPOIS da última edição de docs** (§4).

## §3 Compat

- O protocolo segue 2: o objeto `"assets"` é ADITIVO (a bridge velha não
  publica; o decode Kotlin mostra o vazio honesto); os ops novos são
  comandos DESCONHECIDOS para uma UI velha (a linha E/ de sempre).
- O `setComponentProp` NÃO mudou um byte: as props `t` da tabela de
  reflexão continuam editáveis por caminho (o picker do TerrenoComp USA
  esse caminho — o renderer resolve texPath por frame); o MeshRenderer
  ganhou a porta assetAssign SEM perder a antiga.
- O `.goni` NÃO muda: o heightmap escreve na grelha de alturas QUE JÁ
  SERIALIZA (quantizada a 3 decimais, desde a fase/terreno T1); o
  terreno de fábrica (flat) e os .goni de sempre ficam byte a byte.
- O `applyHeightmap` é header-inline PURO (nenhum CMakeLists novo — sem
  .cpp fresco; a regra dos DOIS CMakeLists não acorda).

## §4 Gates (verdes depois da última edição de docs)

docs_lint · docs_lint_state · R-078 (148 — o picker é camada UI sobre as
props que JÁ estavam na tabela) · gmesh_docs · ui_vocab · theme_hex (0
hex fora do Theme) · hierarchy · D20 (2,86/3,67) · jni_parity ·
projects_ui · overlay ×2 · reload · glyph · check_main · link_parity
(139 TUs) · scope · release-identity 1.2.19/182.

## §5 O que testar no C33

1. **A malha no Player** — importe um glb/fbx/obj na aba Assets,
   selecione o Player e toque a prop «malha» no Inspector: a lista traz
   os meshes importados + «cubo» + «(nenhum)»; a escolha entra com o
   FIT (a escala do Transform ajusta-se UMA vez) e a cena fica suja.
2. **O undo** — Desfazer depois de atribuir: a malha anterior volta.
3. **A textura** — a secção Material do MeshRenderer: cada slot abre o
   picker das texturas; a escolha LIGA a textura (não só o caminho).
4. **O heightmap** — crie um Terreno, abra a secção no Inspector:
   «amplitude do heightmap» + «Importar heightmap…» → escolha um PNG da
   galeria; as montanhas nascem com a amplitude escolhida; Desfazer
   repõe o terreno liso.
5. **As recusas** — um rel que não está no catálogo, um TIC sem
   MeshRenderer, uma amplitude 0: a mensagem honesta aparece DEBAIXO do
   campo (nunca um sucesso fingido).

## §6 Dívida honesta

- O picker do MATERIAL EXTRA (o seletor «material: i/N» do C++ para os
  meshes MULTIMAT) fica na fila: o Inspector publica os 5 slots do
  material 0 (o de sempre); os materiais 1..N do GTB1 seguem pelo
  caminho do C++ quando o dono pedir.
- O heightmap é CINZA (a luminância Rec.709 dos 3 canais); um heightmap
  com canal ALFA de máscara (o canal R puro de alguns tools) lê-se
  pela luminância — o mesmo critério do C++ de sempre.
- O gradiente do seletor de cor (a dívida da 1.2.18) segue em aberto.
