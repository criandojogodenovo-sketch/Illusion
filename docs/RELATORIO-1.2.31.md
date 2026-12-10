# RELATORIO-1.2.31.md — OS COLISORES VISÍVEIS + A ANIMAÇÃO POR CANAIS (a parte B da sessão 1.2.30+1.2.31)

**versionCode 194 · versionName '1.2.31'** (o gate R-015 afere o par
build.gradle ↔ relatório). A ordem do dono (a parte B): **(B1)** «desenha
no viewport do editor o contorno (wireframe) de cada componente Collider
(todos os formatos), respeitando offset, tamanho, rotação e
transformações do pai. Cores diferentes para sólido e trigger. O colisor
do TIC selecionado destaca-se» + o toggle «Mostrar colisores» na barra do
viewport (editor LIGADO por defeito, Play desligado, a escolha persiste);
**(B2)** «o keyframe passa a ser POR CANAL (Posição, Rotação, Escala) —
ao gravar, o dono escolhe quais canais gravar (P/R/E) e vê pistas
separadas na timeline; a interpolação é por canal; animações antigas (os
3 canais juntos) continuam a funcionar e a tocar igual (migração com
teste)». **NÃO toca no boot nem no código da janela de Play** (a 1.2.30
fica o ponto de teste limpo — a regra da ordem).

---

## §0 — O VEREDICTO em três colunas (provado · hipótese · não verificado)

| Achado | Estado | A prova |
|---|---|---|
| **O gizmo dos colisores (a geometria)** | **PROVADO no harness** | O `collect` PURO (`ui/ColliderGizmo.h` NOVO — o molde do LightGizmo): a geometria nasce no espaço LOCAL do shape, viaja pela matriz `world` do Transform3D (que JÁ compõe o pai desde a 0.12-V), projeta pelo `gizmo::projectPoint` e recorta pelo `gizmo::clipLine` (a FONTE ÚNICA nova — o LightGizmo passa a delegar NELA). Os pins contam: caixa/OBB **12 arestas** · esfera **3 anéis × 24 = 72** · cápsula **2 anéis + 4 geradoras = 52** |
| **As cores sólido/trigger/destaque** | **PROVADO no harness** | Os tokens NOVOS no `theme::kTheme` (colliderSolid **#46A758** verde · colliderTrigger **#FF8A3D** laranja · colliderSelected **#5EEAD4** ciano — conteúdo 3D, a MESMA exceção documentada dos eixos do gizmo; ligados ao Theme.h por `static_assert` como todos) — o pin conta 12+12 nas duas cores e o selecionado em ciano com o traço ×1.6 |
| **O PAI arrasta o colisor do filho** | **PROVADO no harness** | O pin compõe `parentWorld ∘ TRS` (a fonte única do TransformSystem): o pai desloca-se +3 em X e a caixa projetada do filho ANDA junto (a mutação M-B2 ignora o world → o pin fica VERMELHO — a criança descola) |
| **O Inspector à hora** | **PROVADO no harness** | O collect lê o componente VIVO a cada frame: o pin muda o `halfExtents` para o dobro e a caixa projetada DOBRA no MESMO draw (rácio 2.0 ±0.05 — o Z fixo isola a perspectiva) |
| **A caixa default do attach pela bridge** | **PROVADO no harness** | O ATTACH pela bridge/UI nasce com UMA caixa default («nunca um Collider SEM formas» no caminho da UI — o lambda do REGISTO no ComponentStore.cpp); o contrato R-078 da 1.2.13 fica INTACTO (um Collider nascido vazio publica SÓ «nshapes» — os pins reflexao_publish_os_ids_de_sempre/condições_de_visibilidade VERDES, sem reabrir decisão fechada). O preset NPC traz a esfera trigger PELO add-with-init (a caixa default não lhe entra) |
| **O toggle «Mostrar colisores»** | **PROVADO no harness** | A camada «colliders» é uma SESSION da engine (`g_showColliders`, default ON) pela bridge (`setViewportLayer` + o eco `viewportLayers.colliders` no snapshot — a fonte única de sempre); o draw é SÓ do editor 3D (nunca em Play nem no modo UI — estrutural, o contrato do lightgizmo). A FASE 1.2.31 desliga/religa pela bridge REAL e lê o eco |
| **A persistência da escolha** | **PROVADO por construção** | A pref `editor_show_colliders` (AppSettings.kt) — o botão grava; o `LaunchedEffect(bridgeOk)` do overlay empurra a escolha à engine QUANDO a bridge acorda (o MESMO molde das camadas grid/gizmos) |
| **A gravação POR CANAL (o motor)** | **PROVADO no harness** | O `addKey` da bridge é POR ALVO desde a 1.2.10 (o pin `animation_bridge_addkey_so_no_canal_escolhido`); os pins NOVOS: gravar SÓ Posição (uma pista) → no seek a Posição ANIMA (0→10 em t=1 = 5) e a Rotação/Escala FICAM (sem pista = sem escrita); o MESMO clip ganha Rotação DEPOIS (as duas pistas coexistem, cada uma anima o SEU canal) |
| **O clip ANTIGO (3 canais) toca IGUAL** | **PROVADO no harness** | O pin `anim1231_o_clip_antigo_toca_igual`: os 3 canais com chaves nos MESMOS tempos → as poses em 5 instantes são as esperadas (lerp por canal — a interpolação da 0.8.0, INTACTA); a MISTURA segue (o blend 50/50 por track correspondente, byte a byte) |
| **A UI dos chips P/R/E + «Gravar chave»** | **PROVADO por texto + construção** | Os chips ✓Posição/✓Rotação/✓Escala persistem (`anim_record_channels`, default 7 = os três); o «Gravar chave» envia UM addKey POR CANAL marcado ao tempo do cursor (o addKey cria a pista se faltar e ATUALIZA a chave no mesmo tempo — o contrato da bridge desde a 1.2.10). O CI não corre Compose (a limitação declarada): o kotlinc sem classpath afere o CONJUNTO de erros — **o diff contra a árvore 1.2.30 é VAZIO** (280 = 280; o tipo EXPLÍCITO `Int` do recMask mata a cascata BigInteger da inferência do delegado) |
| **O seek mostra a pose no editor** | **PROVADO no harness (a correção da FASE)** | A pose de preview vive no ESCOPO do `DrawPose` (o sandbox RAII do frame: o editor MOSTRA a pose ao desenhar e RESTAURA a real no fim — `animationPreviewDraw`). A FASE 1.2.31 lia o Transform3D FORA do escopo (a pose REAL, não a que o dono VÊ) — os checks agora leem DENTRO do DrawPose (o MESMO caminho do test_animation_bridge desde a F4) |
| **O pixel no C33 (o wireframe no ecrã, as cores, o desempenho GE8320)** | **NÃO VERIFICADO** | O CI não tem GPU do C33 (a regra da casa): os pins contam segmentos e afiram cores SEM GPU. O draw entra NO BATCH de solids da UI (o custo do gizmo de sempre — zero shaders, zero blur); NENHUM número de ms é afirmado — o dono lê o fps no print |

## §1 — A IMPLEMENTAÇÃO (o que mudou, ficheiro a ficheiro)

1. **`ui/ColliderGizmo.h` NOVO (272 linhas)**: o `collect` PURO
   (GL-free — os pins contam sem GPU) + o `draw` (as linhas no batch de
   solids do UiContext — `ui.drawLine`, o custo do gizmo de sempre).
   Os 4 formatos (`boxEdges` as 12 arestas com o `rot` do OBB · `ring`
   os anéis de 24); as cores `colorOf(trigger, selected)`; o traço
   `strokeOf` (0.85dp, o selecionado ×1.6); TIC inativo/invisível não
   desenha (o contrato dos passes).
2. **`ui/Gizmo.h` + `ui/LightGizmo.h`**: o `clipLine` MUDA-SE para
   `gizmo::clipLine` (a FONTE ÚNICA — o recorte paramétrico ao rect da
   viewport com o pad do meio-traço); o LightGizmo passa a delegar
   (alias estável — zero mudança de comportamento, o pin do
   test_light_gizmo segue VERDE).
3. **`ui/Theme.h` + `ui/UiContext.h`**: os tokens colliderSolid/
   colliderTrigger/colliderSelected (#46A758/#FF8A3D/#5EEAD4) na tabela
   + as constantes COLLIDER_* no UiContext ligadas por `static_assert`
   (a regra R-030 de sempre).
4. **`core/ComponentStore.cpp`**: o lambda do REGISTO «Collider» nasce
   com a caixa default (`shapes.empty()` → push `Shape{}`) — o caminho
   por NOME (a UI Compose, o editor C++, a V.ONI e o LOAD; o
   fillColliderComp repõe as shapes do ficheiro DEPOIS — o default
   nunca vaza para o .goni). O ciclo de vida `attach()` fica DE FORA de
   propósito: o contrato R-078 (nascido vazio publica SÓ «nshapes»)
   segue para quem cria direto.
5. **`core/Presets.cpp`**: o preset NPC usa o **add-with-init** para o
   Collider (a esfera trigger r=3 chega INTEIRA — um shape, o de sempre
   desde a 1.2.12; a caixa default do registo não lhe entra porque o
   preset não passa pelo registo).
6. **`platform/main.cpp`**: `g_showColliders` (session, default ON) +
   o `collidergizmo::draw` nos DOIS editores (o Compose overlay e o C++
   clássico — a MESMA session) + a camada «colliders» no
   `viewportLayer`/`setViewportLayer` do host. **Zero toques no boot e
   na janela de Play** (o diff é cirúrgico: o include, a global, dois
   blocos de draw e o par de handlers).
7. **`editor-bridge/EditorBridge.cpp`**: o eco `viewportLayers.
   colliders` no snapshot (a UI lê a engine — a fonte única).
8. **Kotlin**: o botão «mostrar colisores» na ViewportToolbar
   (EditorTopBar — o ícone `coll` NOVO no IllusionIcons, o cubo em
   wireframe) + o `colliders` no ViewportLayers (EditorClient) + o
   `LaunchedEffect(bridgeOk)` que empurra a pref (EditorOverlay) + as
   prefs `editor_show_colliders`/`anim_record_channels`
   (AppSettings.kt) + os chips P/R/E e o «Gravar chave»
   (AnimationWorkspace.kt — um addKey POR canal marcado, a pista
   resolvida pelo índice quando existe).

## §2 — AS PROVAS (pins + mutações, o método da casa)

**`tests/test_colliders1231.cpp` NOVO (7 pins)**: a contagem por formato
(caixa 12 · OBB 12 · esfera 72 · cápsula 52 — os 4 numa cena e cada um
sozinho; múltiplos shapes num componente: 12+72) · as cores
sólido≠trigger≠destaque (12+12; o selecionado em ciano com o traço ×1.6;
as três cores diferentes entre si) · O PAI (a criança segue o pai; a
largura projetada fica na banda honesta da perspectiva) · o
offset/rotação/tamanho + o Inspector à hora (o dobro de halfExtents → o
rácio 2.0; o center desloca; o OBB a 45° deita-se) · o TIC
inativo/invisível NÃO desenha + o clipLine (o dentro passa, o fora
corta) · **B2**: gravar só Posição não mexe R/E (a pista única; o quat
identidade; a escala 1.0) e a Rotação gravada DEPOIS coexiste (a Posição
segue DELA, a Euler volta pelos graus) · o clip ANTIGO toca igual (as
poses em 5 instantes + o blend 50/50 por track — a mistura não
regrediu).

**A FASE 1.2.31 do `c33_virtual` (a cena REAL pela bridge)**: a camada
nasce LIGADA · o toggle desliga/religa pela bridge e o eco
`viewportLayers.colliders` publica · DOIS colisores PELA bridge
(createTic + attachComponent — a caixa default nasce) → 2×12 segmentos ·
as cores 12 sólido + 12 trigger · o selecionado destaca (12 ciano + 12
sólido) · a GRAVAÇÃO por canais pela bridge REAL (o addKey «só Posição»
→ UMA pista; o seek ao meio → a Posição 5.0 e a Rotação/Escala intactas
— lidos DENTRO do DrawPose, o sandbox que o editor desenha) · o clip
antigo (as 3 pistas coexistem; o seek ao fim → a Posição 10.0, a Escala
no 1.0 pela chave única) · **1410 checks, 0 falhas**.

**MUTAÇÕES (vermelho → repor → verde)**: **M-B1** o `colorOf` devolve
sempre o sólido → `collider1231_cores_solido_trigger_destaque` VERMELHO
· **M-B2** o collect ignora o `world` do TIC →
`collider1231_o_pai_arrasta_o_colisor_do_filho` VERMELHO (a criança
descola) · **M-B3** o addKey volta a criar os 3 canais num só comando →
o pin 1.2.10 `animation_bridge_addkey_so_no_canal_escolhido` (o
tracks.size()==1) e o `edits_selected_tic` («A faixa já existe»)
VERMELHOS.

**A suite completa**: `test_core` **1550 testes — 1549 OK + a ambiental
R-039** (ENOSPC da sandbox; o CI é o árbitro) — os pins 1.2.13 da
reflexão (o contrato do Collider nascido vazio) VERDES sem mudança de
uma linha. **Kotlin (a lição 1.2.19)**: o conjunto de erros do kotlinc
sem classpath — **280 = 280, diff VAZIO** contra a árvore 1.2.30 (com
o AnimationWire.kt no conjunto); os imports NOVOS (LocalContext ·
CancellationException · JSONArray) conferidos um a um.

## §3 — O QUE O HARNESS NÃO PROVA (a lista honesta)

O pixel no ecrã do C33 (o wireframe visível, as cores percebidas, o
traço do selecionado), o desempenho no GE8320 (o draw entra no batch de
solids — o custo do gizmo de sempre; nenhum ms é afirmado), o layout
Compose real (os chips P/R/E na timeline do dock, o botão na toolbar) —
a lista §4 diz o que o dono vê. A gravação «por canal» da UI passa pela
MESMA bridge pinada; o que o harness não vê é o fluxo do DEDO no botão.

## §4 — O DONO NO C33: um passo, um resultado esperado

1. **Instalar por cima** do 1.2.30 (a assinatura é a mesma).
2. **Abrir o projeto** → os colisores da cena (o NPC do preset traz a
   esfera trigger) aparecem em WIREFRAME no viewport do editor (o sólido
   VERDE, o trigger LARANJA).
3. **Selecionar um TIC com colisor** (a Hierarquia) → o colisor dele
   destaca-se em CIANO com o traço mais GROSSO.
4. **Editar o colisor no Inspector** (o tamanho/forma) → o wireframe
   mexe NO FRAME seguinte (o gizmo lê o componente vivo).
5. **O olho da toolbar do viewport → «mostrar colisores»** → desliga
   (TODOS os wireframes somem) e religa; **a escolha sobrevive** a
   fechar/abrir a app.
6. **Criar um TIC novo → Inspector → adicionar «Collider»** → o
   colisor NASCE com uma caixa default VISÍVEL (nunca um Collider sem
   forma no caminho da UI).
7. **Animação: selecionar o TIC → anexar AnimationPlayer → a aba
   Animação** → os chips **✓Posição ✓Rotação ✓Escala** (os três ligados
   por defeito — o comportamento de sempre).
8. **DESMARCAR Rotação e Escala** → mover o TIC → **«Gravar chave»** →
   nasce UMA pista (a Posição) na timeline; dar Play/seek → **só a
   Posição anima** (a Rotação/Escala ficam nas do dono).
9. **Um projeto ANTIGO com animação de 3 canais** → dar Play → toca
   IGUAL à 1.2.30 (a migração é o próprio formato — nada regrediu).
10. **A janela de Play da 1.2.30 segue IGUAL** (o contorno verde-lima, o
    jogo visível — esta release NÃO toca lá); em Play os colisores NÃO
    se desenham (o editor é que os mostra).

## §5 — COMPAT (a regra da casa: nada parte)

O `.goni` antigo abre byte a byte (o serializer nunca escreve a caixa
default — o fillColliderComp repõe as shapes do ficheiro); o Collider
nascido vazio publica SÓ «nshapes» (o contrato R-078 da 1.2.13 — os
pins de reflexão VERDES sem alteração); o clipLine do LightGizmo é o
MESMO (só mudou de casa — o alias delega); a V.ONI, o attach e o catálogo
seguem (a caixa default entra no caminho por NOME — o lambda do registo);
as animações antigas tocam igual (a interpolação por canal da 0.8.0 é a
mesma de sempre — os pins 1.2.10 seguem VERDES).
