# RELATORIO-1.3.7.md — O CANVA QUE DESENHA COM O CÓDIGO DO JOGO

**versionCode 202 · versionName '1.3.7'** (o gate R-015 afere o par
build.gradle ↔ relatório). A PARTE C do prompt dos três releases — a
última: **o canva da UI desenha com o MESMO código do runtime**, os
**estilos reais** (raio/sombra/inset/contorno + o estado premido), os
**defaults que não empilham** e os **gizmos completos** (4 cantos ·
snap de rotação · âncora) — tudo SEM tocar no boot; água, vegetação e
corda continuam estacionadas.

- **(C0) a AUDITORIA primeiro** — `docs/AUDITORIA-UI.md` (a régua do
  dono: o estado de CADA controlo em `UiRuntime.cpp:368-707`, o canva
  Compose vs o editor C++ 2D, o padrão Canva/Godot/Unity/Unreal — o §1
  deste relatório resume-a);
- **(C1) o canva desenha com o MESMO código do Play** — a ENGINE
  renderiza a árvore (`drawUiTreePreview` — o `drawElement` de sempre +
  os joysticks do `drawTouchControlsAt`) e devolve PNG base64 pela
  bridge («uiPreview» → snapshot `{v, png}`); o Canva Compose **BLITA o
  bitmap** e desenha só os GIZMOS por cima — o print «rectângulos
  vazios» morre;
- **(C2) os defaults que NÃO empilham** — a CASCATA de nascimento
  (48px por irmão, com seleção +48 do irmão editado; o 2.º joystick
  deslocado +12% da largura) — o print «os novos EMPILHAM» morre;
- **(C3) os ESTILOS REAIS** (o JOGO desenhou quadrados desde 0.7.0):
  campos `radius`/`shadow`/`inset` NOVOS no UiElement (só viajam quando
  != default — os .goni antigos byte a byte) + o `TextStyle::Outline`
  (o texto com contorno) + o **estado visual** (Normal/Hot/Down — o
  botão ARMADO do Play acende a BRASA antes do release) + o elemento
  NOVO nasce COM RAIO (Button/Card 8, InputText 6 — o
  `elementDefaultStyles`);
- **(C4) os gizmos do canva** — ESCALAR pelos 4 CANTOS (era só o
  inf-dir), ROTAÇÃO com SNAP de 15° (o `uiGizmoSnapRot` do C++ que o
  Compose ignorava) e a **ÂNCORA** publicada pela engine (ax/ay) com a
  cruz no Canva;
- **(C5) o painel de propriedades ROLA** — a tabela do Control cresce
  31→34 (raio/sombra/inset) e o «contorno» entra nas escolhas do estilo;
  o bloco vive no scroll de sempre — nada cortado.

## §1 A AUDITORIA (o resumo — a régua completa em docs/AUDITORIA-UI.md)

O `drawElement` (`UiRuntime.cpp:368-707`) é a FONTE ÚNICA do desenho:
o Play chama-o pelo `drawUiTree` e o editor C++ 2D chama-o pelo
viewport — mas desenhou SEMPRE `panel`/`frame` SÓLIDOS: zero raio (o
`panelRounded`/`frameRounded`/`panelPill` do `UiContext.h:202-232`
viviam SÓ no chrome do editor), zero sombra, zero contorno, inset
GRAMADO (10*k), zero estado. E o Canva Compose (`UiWorkspace.kt`)
desenhava «rectângulos translúcidos» (`drawCorpoItem`, 731-747 de
antigamente) — NÃO o runtime. O benchmark (§3 da AUDITORIA): o
denominador de Canva/Godot/Unity/Unreal é (1) o editor desenha com o
código do jogo, (2) o novo não nasce em cima do outro, (3) gizmos
mover/escalar/rodar+snap/âncoras, (4) o painel rola — a 1.3.7
transporta EXATAMENTE esse modelo (a solução já existia em C++ no
editor clássico — o §2.2 da auditoria).

## §2 O que foi implementado

### C1 — O PREVIEW (a engine desenha; o Canva blita)

- **`drawUiTreePreview`** (`ui/UiRuntime.cpp`): a árvore resolvida no
  PALCO, escalada ao alvo (rects×k + `ScopedTextScale(k)` + clip — o
  MESMO modelo do viewport 2D do editor C++), desenhada pelo MESMO
  `drawElement`. Os gizmos ficam de FORA (são do Canva).
- **`renderUiPreviewPng`** (`main.cpp`): o render no canto do
  framebuffer (o rascunho que o frame seguinte repinta), `glReadPixels`
  (o MESMO pipeline da thumb), PNG (`thumb::encodePngRgba`) e **base64**
  (o `thumb::b64Encode` NOVO — o decode já vivia no GltfImporter). Os
  JOYSTICKS entram pelo `drawTouchControlsAt` (base + knob + JUMP — a
  mesma cara do Play).
- **A bridge**: o comando «uiPreview» (a pedido — ao abrir o Canva, ao
  LARGAR o gesto, a criar/aplicar estilo — nunca por frame) guarda o
  PNG; o snapshot publica `uiPreview {v, png}` SÓ quando a versão avança
  (a UI cacheia por v — o png viaja UMA vez por mudança).
- **O Canva** (`UiWorkspace.kt`): descodifica (Base64 +
  BitmapFactory), cacheia por versão e **BLITA ao palco**
  (`drawImage` no rect do palco escalado). O fallback (sem preview) é o
  desenho de sempre — honesto, nunca preto.

### C2 — A CASCATA (o print «os novos EMPILHAM»)

O default centrado (âncoras Center/Middle + ox=−w/2) fazia CADA
elemento novo nascer NO MESMO sítio. A cura: `cascadePosFromSiblings`
(48px por passo, 6 colunas/4 filas — o TIC novo EXCLuído da contagem, a
lição do harness) quando não há seleção; o `seedPosFromSelection` sobe
de +24 para +48 (o irmão novo VÊ-SE ao lado do editado); o 2.º joystick
desloca +12% da largura (o relX/relY default era o MESMO para todos —
os stick caíam uns por cima dos outros).

### C3 — OS ESTILOS REAIS (no MESMO drawElement — o JOGO ganha-os)

- **Campos novos NO FIM do UiElement**: `radius` (0 = quadrado como
  sempre), `shadow` (0 = off; >0 = o quad translúcido deslocado por
  baixo), `inset` (10 = o gramado de sempre) — só serializam != default
  (`raio`/`sombra`/`inset` no .goni — as chaves ausentes abrem byte a
  byte). O `TextStyle` ganha `Outline = 3` («contorno»: cada glifo 4×
  deslocado no tom BG antes do centro — `UiContext.cpp`).
- **O desenho**: `drawShadow` + `drawFill`/`drawFrame` por
  `panelRounded`/`frameRounded` quando radius>0 (o Slider/Toggle ganham
  a PILARINA e o botão REDONDO quando arredondam — o comentário antigo
  confessava «a casa desenha QUADRADOS»); o inset do texto é PROP em
  TODOS os ramos (10*k → e.inset*k).
- **O ESTADO** (`UiElement::State` — Normal/Hot/Down): o botão ARMADO
  do Play (`g_playUi.armed` → `drawUiTree(..., downTic, downElem)` →
  `drawCanvas(..., elemStates)`) desenha em **Down** — o fill mistura a
  BRASA 25% e a moldura ACENDE. O Hot fica para o editor (cursor).
- **O NASCIMENTO COM CARA**: `elementDefaultStyles` — o Button/Card
  nasce raio 8 (kRadiusCard), o InputText 6 (kRadiusField); os outros
  quadrados como sempre. O Inspector publica/escreve pela tabela
  (kControl 31→34: raio/sombra/inset + o contorno nas escolhas).

### C4 — OS GIZMOS do Canva (`UiWorkspace.kt`)

ESCALAR pelos **4 cantos** (o mais próximo dentro do alvo ~20dp — o
lado agarrado anda, o oposto prende; o MESMO contrato do
`uiGizmoCornerRect` do C++); ROTAÇÃO com **SNAP de 15°** (a 3° do
múltiplo prende — o `uiGizmoSnapRot` que o Compose ignorava); a
**ÂNCORA** publicada pela engine (ax/ay no snapshot por item) com a
cruz no Canva; o MOVE de sempre + a pega de rotação de sempre. Ao
LARGAR qualquer gesto o preview REFRESCA.

### C5 — O PAINEL QUE ROLA

As 34 props do Control (as 3 novas de estilo ao fundo) vivem no
`.verticalScroll` do Inspector de sempre — o print 1.3.4
«propriedades CORTADAS» tinha sido morto na 1.3.6 (campos de 32dp); a
1.3.7 acrescenta AS PROPS sem cortar nada.

## §3 Provas (o que o harness AFERE)

- **FASE 1.3.7 NOVA no c33_virtual** (35 checks; **1637/0 verde**): o
  PIXEL do preview no rasterizador soft (o fb do stub, o MESMO molde
  da FASE 13 — o PNG é RELIDO pelo `loadPng` de produção): o CENTRO do
  botão é o FILL LINE do tema, o CANTO (1,1) é o BG (**o arco ROUNDED
  corta** — a casa desenhou quadrados até 1.3.6), o (9,9) é o FILL, o
  TEXTO «Botão» desenhado (glifos ~245); a CASCATA (o 1.º centrado, o
  2.º a +48 do selecionado, o 3.º a +96 sem seleção, o 2.º joystick
  deslocado); os ESTILOS pela bridge (raio/sombra/inset/contorno) + os
  defaults por tipo + o .goni grava/lê; o ESTADO — o pixel da moldura
  Normal (TEXT) vs **Down (a BRASA 255,90,31)** — as três caras
  distinguem-se NO PIXEL; o preview é o PALCO INTEIRO ao pixel (k=1).
- **GATE ESTRUTURAL NOVO no CI** (`scripts/check_137_canva_estilos.py`
  — 39 asserções; registado no `release.yml`): o preview (o render no
  main + o comando + o blit do Canva), a cascata, os estilos (campos +
  desenho + serializer + a tabela 34), os gizmos (4 cantos + snap +
  âncora) e o painel que rola.
- **MUTAÇÕES M-1..M-8 vermelho→repôr→verde** (8/8 —
  `scripts/mutations_137.py`): o novo nasce QUADRADO (M-1), a cascata
  morre (M-2), o PNG não viaja (M-3), o preview desenha nada (M-4), o
  raio não desenha (M-5), o blit morre (M-6), o snap morre (M-7) e a
  âncora não publica (M-8) — CADA UM parte o pin esperado (FASE ou gate).
- **Suite core**: verde no CI (o árbitro); docs-lint/STATE/CODEMAP
  verdes (corridos locais antes do push).

## §4 O que o harness NÃO prova (a declaração honesta)

1. **O PIXEL no C33 do dono** — o rasterizador soft (glstub fb) prova o
   CAMINHO (o preview nasce do `drawElement` e volta como PNG; os píxeis
   de FILL/ARCO/TEXTO/BRASA conferem); o ecrã REAL do device é do dono
   (a lista §5).
2. **A fluidez do Canva** (o arrasto dos gizmos, o SNAP à mão, a
   âncora cruzada — o harness afere o CONTRATO do fonte; a mão é do
   dono).
3. **A legibilidade** — o raio 8 num botão de 240×72 é ESCOLHA da casa
   (o dono vê e manda; o Inspector muda o raio por elemento).
4. **O benchmark** §1 é MODELO (o que cada ferramenta FAZ de sempre) —
   não medido nesta caixa.

## §5 A lista de verificação no C33 (um passo, um resultado esperado)

1. **Instalar por cima** do 1.3.6 (a assinatura é a mesma).
2. **Abrir o Canva** (o botão UI da barra) → o canvas mostra **O JOGO
   desenhado** (o botão com RAIO, o TEXTO «Botão», a moldura) — não
   rectângulos vazios; mover/rodar/escalar → ao LARGAR, o canvas
   refresca com a posição nova.
3. **Criar um 2.º e 3.º botão** → nascem **AO LADO** (deslocados —
   nunca em cima do primeiro).
4. **O Inspector do botão** → as props novas **raio/sombra/inset** e o
   estilo com **Contorno**; o campo raio a 20 → o botão ARREDONDA no
   canvas ao aplicar.
5. **A rotação** → rodar devagar: **PRENDE** aos múltiplos de 15°.
6. **Os cantos** → agarrar QUALQUER dos 4 cantos escala (o inf-dir
   não é o único).
7. **A âncora** → a cruz no ponto de âncora do selecionado.
8. **O Play** → PRESSIONAR um botão de UI (sem soltar): a moldura
   **ACENDE na brasa** enquanto o dedo está em cima (o estado premido).
9. **O slider/toggle com raio** (Inspector: raio 24): o botão do
   slider REDONDO e o toggle em PÍLARA no Play e no canva.
10. (Se algo falhar) a Consola com o filtro «bridge» → mandar o print.

## §6 Ficheiros tocados

```
docs/AUDITORIA-UI.md                                (a AUDITORIA — NOVO)
app/src/main/cpp/components/UiCanvas.h/.cpp        (radius/shadow/inset + State + Outline + elementDefaultStyles)
app/src/main/cpp/ui/UiRuntime.cpp/.h               (os estilos no drawElement + drawUiTreePreview + o estado no drawCanvas/drawUiTree)
app/src/main/cpp/ui/UiContext.cpp                  (o CONTORNO no labelStyled)
app/src/main/cpp/ui/UiEditor.cpp                   (a CASCATA + os defaults de estilo + o joystick deslocado)
app/src/main/cpp/core/SceneSerializer.cpp          (o .goni grava/lê raio/sombra/inset)
app/src/main/cpp/editor-bridge/ComponentProps.cpp  (kControl 31→34 + o contorno)
app/src/main/cpp/editor-bridge/EditorBridge.cpp/.h (o comando uiPreview + o snapshot {v,png} + a âncora ax/ay)
app/src/main/cpp/platform/main.cpp                 (renderUiPreviewPng + o Down no drawUiTree + o hook)
app/src/main/cpp/render/ThumbPng.cpp/.h           (o b64Encode)
app/src/main/java/vv/goni/editor/EditorClient.kt   (o UiPreviewState + a âncora no item)
app/src/main/java/vv/goni/editor/UiWorkspace.kt    (o BLIT + os 4 cantos + o snap + a âncora + os pedidos)
tests/c33_virtual.cpp                              (a FASE 1.3.7 — 35 checks com PIXEL)
scripts/check_137_canva_estilos.py                 (o gate ESTRUTURAL NOVO no CI)
scripts/mutations_137.py                           (as provas de mutação M-1..M-8)
.github/workflows/release.yml                      (o passo do gate 1.3.7)
app/build.gradle                                   (vc 202 · 1.3.7)
STATE.md · CODEMAP.md                              (os índices, no MESMO commit)
```
