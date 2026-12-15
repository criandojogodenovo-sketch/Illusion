# ESTUDO-UI-CANVA.md — 1.3.7: a ferramenta «UI — projecto» (incluindo gizmos)

**versionCode 202 · ramo wip/c33-cjx.** Estudo SÓ DE LEITURA do Canva
(UiWorkspace.kt + EditorClient.kt + a ponte «uiPreview» → PNG base64 →
blit; drawUiTreePreview/UiRuntime.cpp; main.cpp). O desenho dos tipos
vive no ESTUDO-UI-ELEMENTOS.md; o cromo do editor no ESTUDO-UI-EDITOR.md.
Convenção PROVADO / HIPÓTESE / NÃO VERIFICADO (aparelho).

## §3.1 Os defeitos 11-15 — causa

11. **O diálogo ocupa quase o ecrã; ELEMENTOS corta em baixo;
    PROPRIEDADES mostra ~3 campos sem indício de scroll.** PROVADO: o
    UiWorkspace é um `Dialog` full-screen (`fillMaxSize().padding(6.dp)`,
    UiWorkspace.kt:208-238) com o corpo em Row de 3 colunas: paleta 148 dp
    + canvas weight(1f) + rail 150 dp (:342-349, :410-421). A paleta É
    scrollável (`verticalScroll`, :344-349) mas SEM indicador; o rail
    direito junta CAMADAS (weight 1f) com o bloco PROS + o bloco de
    PROS por CIMA sem altura reservada (:1022-1026): a Column sem peso
    é medida primeiro e o resto fica à fome — num ecrã de 312 dp o rail
    tem ~300 dp e sobram 2-4 campos visíveis; sem barra de scroll
    visível. HIPÓTESE: o corte em baixo da paleta no print é o fim do
    scroll invisível; NÃO VERIFICADO o número exacto de campos no C33.
12. **Canvas 788×355 px: rectângulos cinzentos+quadrados brancos /
    botão pequeno e desfocado / «Botão»/«Texto» minúsculos.** PROVADO
    (mecanismo): sem PNG (1.º instante ou decode falhado) o fallback
    desenha o PALCO cinza (`IllusionTokens.panel` — UiWorkspace.kt:
    729-733) + os corpos translúcidos do drawCorpoItem (:879-895); os
    «quadrados brancos» são as pegas de canto `electricAccent` 12 dp e o
    círculo de rotação (:794-805, :829-847) sobre o fallback. O botão
    pequeno/desfocado é o PNG: a engine renderiza a **480 px de largura
    por defeito** (o Kotlin NÃO envia `maxW` — UiWorkspace.kt envia
    `uiPreview` sem args; EditorBridge.cpp:1403-1405 usa 480) e o blit
    estica o bitmap ao palco inteiro (dstSize = stage×scale — :741-748):
    um botão 240×72 «de palco» (1600×720) ocupa 72×21,6 px no PNG e é
    ampliado ~1,6× — o texto 28 px·k(0,3)=8,4 px no PNG fica «minúsculo»
    e desfocado no ampliar. O elemento nasce centrado (UiEditor.cpp:
    2204-2207) — o «w200×h80» do print só sai com edição. NÃO
    VERIFICADO: qual dos dois estados o print congelou.
13. **2.º elemento «em conflito» com o 1.º — CAUSA PROVADA (a mais
    grave deste estudo): colisão de HANDLES no uiTree.** A bridge
    publica os handles dos items como NUMBER (Json.h:366 formata
    `%.9g`): EditorBridge.cpp:2835-2837 (e root :2821-2823, e os
    TouchControls :2888-2890) usam `jnum`, mas o Kotlin lê
    `optLong("h")` (EditorClient.kt:1013) enquanto a SELECÇÃO viaja
    como string exacta (`decodeLive` — :1174). O próprio código
    comenta o bug («os slots 3 e 4 da geração 1 viravam ambos
    4.2949673e+09», EditorBridge.cpp:212-215) e o fix `handleJson`
    (string) FOI aplicado à hierarquia/inspector — **não ao uiTree**.
    Conta feita: geração 1, slots 0..5 todos arredondam para
    4294967300 → dois elementos em slots vizinhos têm o MESMO handle
    no Kotlin ⇒ ambos acesos como «seleccionados» (dois quadros, dois
    conjuntos de pegas — «em conflito»), as rows das camadas ambas
    lit, o `nome` liga ao primeiro (:1013-1035) e os comandos
    (select/rename/delete) resolvem noutro TIC na engine. O print do
    dono «2.º elemento em conflito» é este mecanismo (PROVADO no
    código; a cena exacta do print é NÃO VERIFICADO). A cascata de
    nascimento (+48 px por irmão — UiEditor.cpp:2137-2152) FUNCIONA e
    não é a causa do empilhamento.
14. **Campo «nome» vazio com elemento seleccionado.** PROVADO (mesma
    raiz): o `nome` liga a `firstOrNull{it.handle==selected}?.name`
    (UiWorkspace.kt:1013-1035) com o handle NUMÉRICO (colidido) e a
    selecção STRING (exacta): quando não casa (selecção da engine num
    slot que o número não representa), o `firstOrNull` é null → campo
    vazio SEM gizmo. A tabela kControl NÃO tem prop «nome» (o nome
    vive no TIC — EditorBridge.cpp:469): o campo tem de vir da árvore.
15. **«Muitos elementos como quadrados, joystick incluído; outros nem
    aparecem.»** PROVADO em parte: o joystick desenha QUADRADO por
    desenho (ESTUDO-UI-ELEMENTOS §2.1); no Canva o corpo é o PNG
    (defocus de 480 px); Slider/Toggle/Menu/Joystick são os quadrados
    esperados; os que «não aparecem» são os INVISÍVEIS de sempre
    (visible=false não desenha — UiRuntime.cpp:1202) ou a colisão de
    handles a apagar o gizmo certo (13). NÃO VERIFICADO: quais faltam
    exactamente no print.

**Custo do PNG por actualização (leitura do código, PROVADO; tempos NO
C33 são NÃO VERIFICADO):** render a pedido — ao ABRIR, ao LARGAR o
arrasto, ao aplicar estilo/vidro, ao criar (UiWorkspace.kt:269, 284,
328, 363, 685-689; «nunca por frame» — EditorBridge.cpp:1393-1397);
o render corre no frameTick (1×/frame no máximo — :2549-2578) no CANTO
do framebuffer corrente (main.cpp:2369-2375; NÃO é FBO); readback RGBA8
de pw×ph×4 bytes (main.cpp:2407-2415); PNG próprio (zlib nível 6, filtro
0 — ThumbPng.cpp:210-253); base64 ×4/3 (:255-288); viaja UMA vez por
versão no snapshot ≤10 Hz (EditorBridge.cpp:2917-2930). No C33: palco
1600×720 px → k=480/1600=0,3 → PNG **480×216** → RGBA cru ~415 KB; PNG
comprimido (UI chapada) na ordem de dezenas/centenas de KB; JSON final
≈ PNG×1,33. ACHADO: commits de propriedades no CanvaField NÃO pedem
preview novo (UiWorkspace.kt:1071-1088) — o bitmap fica STALE até ao
arrasto seguinte.

## §3.2 Hipótese das escalas/origens — preview vs gizmos

PROVADO: blit, hit-test e gizmos partilham a MESMA fórmula — `scale =
min(canvasW/stageW, canvasH/stageH)` e `ox/oy` centrados, duplicados em
composição (:474-512) e no draw (:721-727) com a MESMA matemática; o
blit usa (ox,oy) e (stageW·scale, stageH·scale) — logo em regime
permanente não há divergência Kotlin-interna. As divergÊncias
candidatas (PROVADO que existem no código; HIPÓTESE que explicam o
print): (1) no 1.º frame `canvasW/canvasH` são 0 → scale=1, ox=oy=0 —
toques e gizmos deslocados um frame; (2) com janela de Play publicada o
`bh.uiStage` troca o palco pela JANELA (main.cpp:13387-13416) mas o
renderUiPreviewPng usa SEMPRE o ecrã inteiro (main.cpp:2345-2359) —
árvore e PNG em palcos diferentes em Play; (3) o arredondamento
`roundToInt` do dstSize vs floats do palco (≤1 px). «Gizmos em posições
que não coincidem» do print casa melhor com a colisão §3.1-13 (duas
selecções) e com (1) do que com uma troca de escala constante.

## §3.3 «ACA0ØMP» e o conflito de nascimento

Cadeia PROVADA: os ÚNICOS rótulos em maiúsculas curtas que a engine
pinta no preview são «JUMP» e «ACAO2» — os botões do TouchControls
desenhados por drawTouchControlsAt chamado no preview (EditorUi.cpp:
3737-3742 e :3756-3761; main.cpp:2392-2401). HIPÓTESE (a mais
consistente com o print): a 8,4 px de altura de fonte no PNG (480 px de
largura, §3.1-12), «ACAO2» lê-se «ACA0» (O↔0) e «JUMP» amputado dá
«ØMP»; ampliados pelo blit ficam «grandes e sobrepostos». NÃO
VERIFICADO: um recorte do PNG em pixels decide. (O alfabeto base64 não
contém Ø — ThumbPng.cpp:261-262 — e a fonte não inventa glifos:
FontAtlas.h:17-18 avança 0,30·altura nos ausentes; «ACA0ØMP» literal
NÃO existe no repo — busca vazia.)

## §3.4 GIZMOS — o que existe hoje e o padrão

**Hoje (PROVADO, UiWorkspace.kt; alvos em dp):** mover = arrasto do
corpo (647-680); seleccionar = toque no corpo (613-618); escalar pelos
4 CANTOS desenhados 12 dp (:794-805) com alvo de acerto 20 dp (:655) —
«o mais próximo dentro de ~20 dp»; rotação: pega circular r=7 dp a
18 dp acima do topo-centro (:829-847; alvo 16 dp — :627-646) com snap
15° DENTRO de ±3° (:700-706 — o C++ faz snap INCONDICIONAL,
UiRuntime.cpp:1471-1474: divergência); âncora: UMA cruz de 7 dp na
posição ax/ay da engine (:806-823 — a grelha 3×3 das 9 âncoras vive
só no Inspector, ComponentProps.cpp:1483-1512); marca de tipo 2×10 dp
(:865-874). Sem multi-selecção, sem guias/snap de posição, sem pipeta
de alvo mínimo: **os alvos 12/16/20 dp estão ABAIXO dos 40 dp da casa
(ChromeDims.h:29) e dos 48 dp do Material**
(m3.material.io/foundations/designing/structure;
developer.android.com/guide/topics/ui/accessibility/apps) — e do HIG
44 pt (developer.apple.com/design/human-interface-guidelines/buttons).

**Padrão (ligações):** Figma/Canva: 8 pegas + alça de rotação com
ângulo, alvos ≥44/48, snap+guias, multi-selecção com bounding comum
(help.figma.com/hc/en-us/articles/360039957734-Apply-constraints-to-
define-how-layers-resize). Unity Rect Tool: âncoras manipuláveis no
ecrã + pivô (docs.unity3d.com/Packages/com.unity.ugui@1.0/manual/
UIBasicLayout.html). Godot: âncoras com PREVIEW de esticamento,
snap 15° default (docs.godotengine.org/en/stable/tutorials/ui/
size_and_anchors.html). Unreal UMG: pinos de âncora no ecrã
(dev.epicgames.com/documentation/unreal-engine/umg-best-practices-in-
unreal-engine). Dedo vs rato: Material/Apple pedem alvo 44-48 dp
(ligações acima); Godot Android aumenta a área de toque da scrollbar
(docs.godotengine.org/en/stable/tutorials/editor/
using_the_android_editor.html).

**Três opções de implementação para o C33 (SEM escolher):**
- **A — corrigir o Compose por cima do PNG (menor custo):** handles
  desenhados ≥48 dp de ALVO (o desenho pode ficar 12-14 dp com um halo
  de toque invisível), snap incondicional, âncora 3×3, e o fix da
  colisão §3.1-13 (handles como string). Custo: UiWorkspace.kt +
  EditorClient.kt/EditorBridge.cpp (a string). Risco: o PNG a 480 px
  continua desfocado até se mandar `maxW` pelo canvas real.
- **B — gizmos DESENHADOS pela engine no PNG:** o drawUiTreePreview
  pinta as pegas no render — o WYSIWYG absoluto e um só caminho de
  desenho; o toque continua Compose com zonas alvo. Custo:
  UiRuntime.cpp/UiEditor.cpp + main.cpp. Risco: pega a 8,4 px de
  escala vira pó — os gizmos precisam de escala fixa (desenhar depois
  do scale, fora do k); o arrasto perde o feedback <1 frame (a preview
  é a pedido, não por frame).
- **C — híbrido:** corpos + handles da engine no PNG a resolução
  real (`maxW` = largura do canvas) e o Compose só ORDEM/hit. Custo:
  os dois lados. Risco: o custo por actualização sobe (RGBA 812×~355
  no C33 ≈ 1,1 MB cru) — medir no aparelho antes de decidir.

## §3.5 Estudo — coordenadas, WYSIWYG e ecrãs diferentes (ligações)

- **Unity uGUI**: um Canvas com **Canvas Scaler** (escala por
  referência/px) e RectTransform com âncoras/pivô — o mesmo layout
  resolve em qualquer resolução
  (docs.unity3d.com/Packages/com.unity.ugui@2.0/manual/script-CanvasScaler.
  html; …/class-RectTransform.html).
- **UMG**: desenho WYSIWYG com os brushes do jogo; âncoras/DPI scaling
  por DPI do sistema (dev.epicgames.com/documentation/unreal-engine/
  umg-anchors-in-unreal-engine-ui).
- **Godot**: Control com âncoras por percentagem do pai + offsets; o
  editor desenha com a MESMA engine do jogo (docs.godotengine.org/en/
  stable/tutorials/ui/size_and_anchors.html).
- **Figma/Canva**: coords absolutas por frame + constraints (Figma) ou
  posicionamento absoluto (Canva) — o «responsive» é decisão do
  utilizador, não do motor (help.figma.com/hc/en-us/articles/
  360040451373-Guide-to-auto-layout-in-Figma).
- **Illusion hoje**: palco em PX REAIS do ecrã (sem virtual) com
  insets da safe área (main.cpp:2345-2359; bh.uiStage :13387-13416);
  âncoras 9 em valores absolutos do palco — os rectos redimensionam
  com o ecrã porque o palco É o ecrã; o Canva blita com letterbox
  (scale min dos dois eixos). HIPÓTESE de risco declarado: sem palco
  virtual, um projecto editado noutro ecrã com outros insets nasce
  deslocado nos bordos (as âncoras Left/Right usam os insets do
  APARELHO que editou).

## Perguntas ao dono (máx. 8)

1. O «ACA0ØMP» aparecia SOBRE o botão pequeno ou noutro sítio? (§3.3)
2. O 2.º elemento: dois quadros azuis acesos? (confirma §3.1-13)
3. Depois de criar o 2.º, o «nome» mostrava o nome do 1.º? (idem)
4. Os elementos que «não aparecem»: estavam na lista CAMADAS? (§3.1-15)
5. Aceita preview mais nítido (maxW pela largura do canvas) mesmo
   custando um PNG maior por actualização? (§3.4-C)
6. As pegas a 20 dp: consegue apanhá-las com o dedo no C33? (registo
   de uso, não de print)
7. Prefere gizmos sempre visíveis (8 pegas) ou só na selecção
   (actual)? (o padrão é «só na selecção»)
8. A âncora 3×3 no ecrã (como Godot/Unity) entra no planeamento?

## O que NÃO proponho

Não mudo o protocolo, os gizmos, o PNG nem o seu custo neste estudo;
não escolho A/B/C (§3.4); não proponho render por frame (o desenho da
casa é «a pedido»); não afirmo tempos no C33 (o §3.1 é leitura de
código, bytes/px/frequência).

## Critérios de aceitação candidatos no C33 («um passo, um resultado»)

| # | Passo | Resultado esperado |
|---|---|---|
| 1 | Abrir o Canva | PNG visível <1 s; sem fallback cinza |
| 2 | Criar 2.º elemento | UM quadro de selecção (o 1.º fica quieto) |
| 3 | Seleccionar o 2.º | «nome» mostra o nome do 2.º |
| 4 | Arrastar o corpo | preview refresca ao LARGAR (não por frame) |
| 5 | Apanhar canto | alvo ≥40 dp; redimensiona SEM saltos |
| 6 | Rodar | snap 15° audível/visível nos 45°/90° |
| 7 | Texto «Botão» no preview | legível (sem pixelização) |
| 8 | Ver o PNG (modo dev) | 480 px de largura; JUMP/ACAO2 nítidos |
