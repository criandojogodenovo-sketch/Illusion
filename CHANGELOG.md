# CHANGELOG.md — o registo da era ILLUSION

> Este changelog abre com a era ILLUSION (a migração do repo e o que
> vem depois). O histórico COMPLETO por versão da era G.One VV vive
> onde sempre viveu: `docs/DIARIO.md`, `docs/RELATORIO-*.md` e
> `docs/arquivo/` — nada disso foi reescrito. As convenções de
> verdade da casa seguem: nada de apresentar planeado como feito; o
> estado por sistema vive no STATE.md e o plano no
> docs/ROADMAP-ILUSION.md.

## [fase/terreno T4] — O CHÃO DO TERRENO NA FÍSICA (o heightfield de repouso)

- `render/TerrainMesh.h`: `terrainWorldHeight` (a altura do terreno em
  COORDS DE MUNDO — mundo→local pelo conjugado da rotação + escala,
  bilinear, o Y de volta ao mundo; −1e30 = sem terreno).
- `physics/PhysicsSystem.cpp`: os TERRENOS ativos+visíveis da cena viram
  o CHÃO dos corpos — um corpo por BAIXO da superfície no (x,z) dele
  SOBE até ela e fica grounded (a resolução VERTICAL, o MESMO contrato
  do chão estático; o sweep LATERAL contra a encosta fica documentado
  como LIMITE honesto no RELATORIO-TERRENO §T4).
- Pin: `terrain_physics_ground` (a bola rígida POUSA no topo do monte
  2.0+r; o terreno DESLOCADO também apanha — o mundo→local do transform).

## [fase/terreno T3] — AS CAMADAS DE TEXTURA PINTÁVEIS (o splat)

- `TerrainComp`: 4 camadas (a BASE = o texPath de sempre + as camadas
  1..3 com PESO POR VÉRTICE em grelhas gémeas da de alturas; o resize
  preserva os pesos; Σw ≤ 1 garantido pelo pincel e pela FS).
- O pincel «pintar» (SculptTool::Paint): a camada ativa sobe ao alvo e as
  outras descem proporcionalmente (a soma NUNCA passa 1 — o clássico
  splat); a camada 0 (base) APAGA a pintura; o `paintLayer` vive nos
  params (a toolbar escolhe).
- O RENDER splat (o MESMO truque do skin): `aSplat` no location 5 (só o
  VAO do terreno liga; os meshes de sempre seguem byte a byte) + o
  FS blends a base (1−Σw) com as 3 camadas (units 3/4/5; uSplat=0 = o
  lit de sempre EXPLÍCITO a cada draw); `Mesh::createSplat/updateSplat`
  (o VBO extra — a pintura re-sobe SÓ os pesos).
- A serialização: "tex2..4" (só quando definidas) + "w1..w3" quantizados
  a 2 decimais (só quando há peso — os .goni de sempre ficam byte a
  byte); o "w" estranho é IGNORADO (a defesa do "h").
- O undo: a região da pincelada leva ALTURAS e PESOS (SculptGrid); o
  delete é undoável COM a pintura (o TicSnap leva os pesos).
- A toolbar: o chip «pintar» + os chips base/cam.1..3 (só com o pincel
  de pintar) — SÓ com um TerrenoComp selecionado.
- Pins: `sculpt_paint_layers` (a saturação, a troca proporcional, a
  base que apaga, o resize que preserva, o round-trip quantizado, a
  defesa do "w", o undo da pintura).

## [fase/terreno T2] — A ESCULTURA (os 5 pincéis + raio/intensidade/queda + toque e pinch + undo/redo por pincelada)

- `ui/TerrainSculpt.h/.cpp` NOVOS (o molde ui/CamGizmo: a matemática de
  input+desenho da ferramenta, GL-free, aferrável por 8 pins):
  - as 5 FERRAMENTAS pedidas: elevar/baixar (h ± strength·peso·kStampGain —
    uma passagem pela largura do pincel eleva ≈ strength), suavizar (média
    3×3 lida de CÓPIA — sem viés direcional), nivelar (à altura capturada
    no 1.º carimbo da pincelada) e ruído (determinístico por vértice — o
    MESMO ponto = o MESMO valor);
  - RAIO/INTENSIDADE/QUEDA com clamps de defesa (0.25..32 · 0..4 · 0..1);
    a queda é UMA lei para todas (falloff 0 = cilindro duro; 1 = cúpula
    (1−u²)^4 suave);
  - o RAYCAST ecrã→terreno que não existia: o raio do pixel pela BASE da
    câmara (o unproject da casa) + marcha com passo step()/2 e bisseção de
    8 contra o heightfield (slab do AABB primeiro; margem ±1 passo para o
    AABB degenerado do terreno flat);
  - o DRAG interpolado (carimbos a cada radius/2 — o arrasto rápido não
    deixa buracos; segmento > 4×radius = teleporte, carimba só no destino);
  - a MÁQUINA DE GESTOS: press com acerto arma e reclama o dedo; 12px (o
    MESMO kTapPx da casa) separam o tap (seleção) da pincelada; o dedo
    PARADO não acumula (só carimba ao ANDAR); 2.º dedo DURANTE a pincelada
    = PINCH DO RAIO (a pincelada pausa e o anel cresce/encolhe); 2.º dedo
    sem pincelada = a câmara é dona dos dois (desarma limpo);
  - o ANEL de retrovisor (a circunferência do raio projetada NA SUPERFÍCIE
    — segue as alturas).
- `core/UndoStack`: o RELÓGIO PARTILHADO (nextUndoSeq) — as pinceladas e
  as operações de TIC interleavam nos MESMOS botões: quem se desfaz é o
  MAIS RECENTE (o dispatcher editorUndoAny/RedoAny do main).
- O UNDO DA PINCELADA é POR RECT (só a região tocada viaja — nunca a
  grelha inteira; orçamento de 6 MB com expulsão dos mais velhos; resolve
  o TIC pelo handle VIVO ou pelo NOME — o padrão restoreTic).
- `platform/main.cpp`: o feed da escultura no MESMO sítio do gizmo (com a
  ferramenta ligada o gizmo CEDE o dedo — move-se o terreno com a
  ferramenta off); as máscaras claimed alargadas (orbit/tap respeitam o
  pincel); o anel desenhado nos DOIS ramos (overlay Compose e clássico);
  o desfacher unificado nos botões da barra C++ e nos comandos da bridge;
  o canUndo/canRedo conta os DOIS stacks.
- EditorBridge: o comando `sculptSet` (os params vivem NA ENGINE — o
  padrão gizmoMode; só o que mexeu viaja, com as clamps de defesa) + o
  objeto `sculpt` no snapshot (ADITIVO — o decode antigo ignora sem
  mentir, o padrão viewportRect).
- Compose (EditorClient/EditorTopBar): o `SculptState` decodificado com
  runCatching; os chips das 6 ferramentas + os 3 sliders (raio/força/
  queda) na toolbar do viewport — SÓ com um TerrenoComp selecionado e
  fora do Play (nada de botões mortos); Floats formatados com %.1f (NUNCA
  %d — a lição do RC1 da 1.2.2); o hint «2.º dedo = raio».
- `tests/test_terrain.cpp`: +8 pins (weight/noise/stamp_ops/drag/raycast/
  undo_rect/undo_interleave/feed — o feed injeta o gesto INTEIRO com o
  InputState da casa). BUGS CURADOS pelos pins: o conjugado do Quat estava
  com a ordem errada ({x,y,z,w} da casa — a ordem errada era uma rotação
  de 180° silenciosa); as atribuições procX/procY do "dedo parado"
  faltavam no feed; o sentinela R-060 contava 13 presets (o Terreno é o
  14.º).
- Verificação local: os 16 pins do terreno+escultura VERDES; check_main
  LIMPO; TODOS os gates VERDES (scope/docs-lint/jni-parity/theme-hex/
  ui-vocab/glyph/gmesh/hierarchy/projects-ui/overlay-layout); a suíte
  corre com as 4 falhas PRÉ-EXISTENTES da base (§3 do RELATORIO-TERRENO).

## [fase/terreno T1] — o TIC DE TERRENO (heightmap em chunks com LOD)

- `components/TerrainComp.h` NOVO: a grelha GLOBAL de alturas (f32, unidades
  de mundo) partilhada pelos chunks — o vértice da costura existe UMA vez;
  32×32 quads/chunk (33×33 vértices, cabe no índice u16), 1..8×1..8 chunks;
  dirty POR CHUNK (a escultura da T2 marca); `resize` com PRESERVAÇÃO do
  rect comum e defesa contra grelha inconsistente; `heightAtLocal` bilinear
  (a física da T4 e o pincel da T2 perguntam por aí).
- `render/TerrainMesh.h` NOVO (GL-free, o padrão Grid.h): os vértices do
  chunk com NORMAIS por diferenças centrais na grelha global (casam byte a
  byte na costura), UVs globais; os índices por nível de LOD (passo 1/2/4 —
  nível 0: 6144 índices, 1: 1536, 2: 384) + `lodLevelFor` (0 = OFF).
- `render/Mesh`: move ctor/assign (o vector do espelho GPU mexe os Mesh) +
  `updateVertices`/`updateIndices` (re-upload no MESMO VAO/VBO/EBO — a
  escultura não recria objetos GL; validação isfinite a MESMA do create).
- `platform/main.cpp`: o espelho GPU (`TerrainGpu` — um Mesh POR chunk),
  sync no draw (a PODA primeiro, os chunks sujos depois), cull por frustum
  por chunk + LOD pela distância ao AABB (SÓ os índices re-sobem quando o
  nível muda); o 15.º item do «+» cria o Terreno (Transform+TerrenoComp,
  SEM mesh, SEM física — a colisão vem na T4).
- EditorBridge: o catálogo (preset «Terreno» + componente «TerrenoComp»),
  os props do Inspector (chunksX/Z, lado, LOD 1/2, tint, textura, ativo —
  com as MESMAS clamps de defesa) e o `setComponentPropValue` com resize
  PRESERVADOR.
- SceneSerializer: o TerrenoComp viaja no .goni (FLAT não tem "h" — os
  ficheiros de sempre ficam byte a byte; esculpido faz round-trip
  quantizado a 3 decimais; "h" com comprimento errado é IGNORADO).
- UndoStack: o TicSnap leva o terreno (o delete é undoável COM as alturas).
- pickSceneTic apanha o terreno (AABB da patch projetado — o MESMO método
  do mesh).
- `tests/test_terrain.cpp` NOVO: 8 pins (grelha/height/mesh/LOD/AABB/
  preset/serialize/undo). Verificação local: os 8 VERDES; a suíte corre
  com as 5 falhas PRÉ-EXISTENTES da base 8ae3ebd (viewport_drag_sem_
  teleporte, glresources_ciclo, sentinela_r039, ctx_state_vc [CORRIGIDA
  AQUI — STATE.md dizia 157, o build.gradle é 158], regress_viewport_rect)
  — documentadas no RELATORIO-TERRENO.md §T1.

## [ILLUSION-1.2.2 RC1] — diagnóstico do primeiro layout no C33

- Remove o formatador posicional em `OverlayDiag.viewportOrigin` e protege os
  logs de diagnóstico contra exceções. Mantém o capturador Java/Kotlin no Hub.
- Adiciona teste JVM e gate contra formatadores posicionais no `OverlayDiag`.
- A validação desta build no C33 ainda não foi realizada.

## [ILLUSION-1.2.1] — 2026-11-29 — a reparação do overlay no C33 real + o hub em duas colunas

O dono testou a 1.2.0 no Realme C33 (1600×720, landscape) e ela FALHOU:
o Inspector solto no centro, a viewport em fatia de ~64px, faixas pretas
laterais e a hierarquia escura. A 1.2.1 instrumenta a cadeia de medida
INTEIRA em runtime, cura a janela do overlay (o par
usePlatformDefaultWidth/decorFitsSystemWindows que faltava), aferra o
modelo de medida do briefing num gate novo do CI e refaz o hub ao estilo
Unity Hub/Godot (o briefing completo, o audit com ficheiro:linha e o
NÃO VERIFICADO declarado: RELATORIO-1.2.1.md).

### Feito
- A INSTRUMENTAÇÃO (o passo 1 do dono): o OverlayDiagnostics.kt NOVO
  publica no logcat ILLUSION/OVERLAY — sempre NA MUDANÇA — o tamanho
  REAL da janela do Dialog (decor + origem + layoutParams), os insets
  que o decor VÊ e os que a raiz APLICA, as larguras REAIS de
  Hierarquia/Inspector/viewport com a decisão dock/gaveta, a ORIGEM que
  produz o rect, o rect ENVIADO e o ECO; o main.cpp ganhou o «viewport
  USADO» (o rect pós-clamp, on-change) — a cadeia enviada→recebida→eco→
  usada inteira num `adb logcat -s ILLUSION/OVERLAY GONI`.
- A JANELA (a causa nº1): o Dialog deixou o tema por defeito
  (FLUTUANTE — apertável + o decor a consumir os insets = o
  double-inset) e ganhou o tema NÃO-flutuante translúcido
  (res/values/styles.xml + cutout shortEdges em values-v27) +
  setDecorFitsSystemWindows(false) (flags LAYOUT_* pré-30): o
  MATCH_PARENT vale o ECRÃ INTEIRO e os insets são aplicados UMA vez,
  na raiz Compose.
- O MODELO DE MEDIDA (a causa nº2/3): o EditorMeasure NOVO — hierarquia
  ~20% do corpo com piso 160dp, inspector ~24% com teto 280dp, viewport
  NUNCA <50% da largura (os tetos dinâmicos das pegas clampeiam o
  arrasto), gavetas SEM SCRIM quando o dock não cabe (nenhum composable
  opaco sobre o buraco; o toque na zona 3D é da engine) e UMA só fonte
  de largura para defaults E decisão (a divergência cfg.screenWidthDp ×
  maxWidth do diálogo morreu).
- O HUB: duas colunas (a marca + as acções à esquerda com o Criar a
  ocupar a linha; a lista de projectos à direita com o SCROLL PRÓPRIO —
  o hack .height(((shown.size+1)/2*150).dp) que CORTAVA a lista em
  baixo foi removido), o olho REDUZIDO e CENTRADO com a ÍRIS INTEIRA
  (1,8× a dimensão menor em vez de 1,15× a maior) e o SCRIM de
  legibilidade (o gradiente horizontal com os tokens hubScrim* no
  IllusionTheme.kt).
- O GATE NOVO scripts/overlay_layout_check.py no job core-tests: a
  janela, o modelo, a cadeia de medida e o hub aferrados
  ESTRUTURALMENTE no fonte (o CI sem ecrã; a verificação VISUAL é do
  dono — o §7 do relatório com o passo-a-passo do logcat).

### Verificação
test_core 0 falhas (GONI_SKIP=os 2 pesados da sandbox) · check_main/
link_parity VERDES · os gates Python TODOS VERDES (incl. o novo
overlay_layout_check) · **NÃO VERIFICADO em ecrã real** — sem SDK/
emulador no sandbox/CI; as screenshots e os valores do logcat são do
dono (RELATORIO-1.2.1.md §1/§7).

## [ILLUSION-1.2.0] — 2026-11-29 — a STAGE 1.2: o repair do workspace landscape + o olho animado + o ícone ILS

O dono reportou a regressão de landscape da 1.1.0 (os painéis a tapar
o viewport no C33 800×360dp); esta etapa cura a causa raiz, faz do
olho a identidade VIVA do hub em ecrã inteiro e troca o ícone da app
pelo monograma ILS (o briefing completo, o audit com ficheiro:linha e
as provas: RELATORIO-1.2.0.md).

### Feito
- O REPAIR DO WORKSPACE (P1): o audit achou 4 causas raiz — a engine
  desenhava o 3D no rect LEGADO do editor C++ (a barra de 40dp + a tab
  de 32dp que já não existiam na UI Compose), as larguras FIXAS
  264/300dp que comiam 73% do ecrã, a toolbar scrollable com os
  toggles FORA do ecrã e os toques em coords da janela do diálogo. A
  cura é o MODELO DE MEDIDA AUTORITÁTIVO: o comando bridge
  `viewportRect` (protocolo 2 ADITIVO, com o eco no snapshot; pins ×3)
  e a engine recorta o pass 3D/aspect/gizmo/orbit/pick pelo rect da
  UI; os insets UMA vez na raiz; as larguras PROPORCIONAIS com tetos
  relativos; a toolbar com a SUA região + o divisor e os toggles CEDO;
  a TOOLBAR DO VIEWPORT flutuante (o play/gizmos/snap/repor — o molde
  do vpchrome C++); o cabeçalho PRÓPRIO no conjunto de baixo; os
  cabeçalhos de painel FORTES; os toques em COORDS DO ECRÃ; o estreito
  com o inspector fechado por defeito + o scrim.
- O OLHO HIPER-REALISTA ANIMADO do hub (B/C): as 9 camadas assadas
  pelo scripts/illusion_eye_hub_gen.py (a íris com os DOIS planos
  musculares cruzados + o colarete + os criptos + o limbo nítido; a
  pupila-horizonte com o anel de fótons em lâmina — perfil radial
  provado 5×; as correntes elétricas em 3 profundidades que SAEM do
  olho; os reflexos molhados de 3 atos; a pálpebra com a penumbra + a
  sombra projetada; o fundo com a órbita + o ANEL DIAGONAL QUENTE
  preservado) após 3 rondas de crítica VLM até ACCEPT, e o
  vv/goni/hub/EyeBackground.kt com as 7 animações (a rotação lenta da
  íris, as correntes em sentidos opostos, a pulsação da pupila, o
  piscar irregular com o duplo ocasional, o paralaxe dedo/giroscópio
  com 4 profundidades, as partículas pré-alocadas, o bloom cozido) — o
  loop escreve SÓ em FloatState lido na fase de desenho (zero
  bitmap/alocação por frame), PARA no ON_PAUSE e tem o MODO DE
  MOVIMENTO REDUZIDO persistido nas Definições.
- O HUB EM VIDRO (D): o olho é o fundo em ecrã inteiro (1.15× a
  dimensão maior — a íris corta nas bordas) e a UI vive por cima nos
  painéis translúcidos com a borda fina (nunca blur por frame); o
  wordmark 30p + a tagline; a hierarquia Criar > Importar/Definições;
  a entrada escalonada e o pressScale.
- O ÍCONE «ILS» (E): o monograma em peso pesado safira→elétrico com o
  bisel e a LÂMINA do horizonte azul→ciano; o adaptativo + o
  MONOCROMÁTICO (themed icons Android 13+) + o legacy 48..192 nas 5
  densidades; o fundo #05060A; 5 rondas de crítica VLM até ACCEPT com
  a prova numérica (0 px de lixo cromático — o bug do over() uint8
  curado); os pins do ícone recalibrados com nota.
- A PRESERVAÇÃO (F): o núcleo C++ intocado na estrutura (as únicas
  mudanças nativas: o comando viewportRect + o eco e as 6 linhas do
  main.cpp); a UI C++ clássica INTACTA como fallback; a assinatura e
  os 4 secrets VV_* de sempre; os formatos .goni/.gmesh intocados; os
  gates TODOS (os recalibrados documentam a MESMA INTENÇÃO).

### Limitações declaradas (o RELATORIO §7)
- O sandbox não tem Android SDK/emulador/dispositivo: o Compose NÃO
  foi executado em ecrã (a compilação é aferida pelo CI; as
  screenshots ficam ao dono).
- O fps da animação NÃO foi medido (o orçamento é cumprido por
  desenho; o número no C33 fica ao dono).
- O portrait do editor não é atingível por desenho (sensorLandscape).

## [ILLUSION-1.1.0] — 2026-11-28 — a STAGE 1.1: o redesign da UI/UX + a correção da descoberta de componentes

O dono REJEITOU a apresentação visual e o layout da 1.0.0; esta etapa
faz o editor EXISTENTE parecer uma game engine (o briefing completo, o
audit antes de mexer e as provas: RELATORIO-1.1.0.md).

### Feito
- A IDENTIDADE «BURACO NEGRO + OLHO REALISTA»: a pupila é o horizonte
  de eventos com o anel de fótons em lâmina + o fosso escuro; a íris
  safira com as fibras em espiral de acreção; o disco externo inclinado
  com o doppler EXTREMO e o arco da lente; o hub usa o asset como PEÇA
  CENTRAL (o olho isolado REMOVIDO; avaliado por crítica de direção de
  arte até ACCEPT).
- O ESPAÇO DE TRABALHO RESPONSIVO: nos ecrãs largos a hierarquia à
  esquerda + o viewport AO CENTRO + o inspector à direita DOCKADOS E
  SIMULTÂNEOS (a 1.0.0 só mostrava UM painel) + o baixo em abas; tudo
  colapsável e AJUSTÁVEL pelas pegas; nos estreitos, drawers; o estado
  sobrevive à rotação; o offset da janela nos toques do viewport.
- A TOOLBAR completa: undo/redo · guardar (com o ● DIRTY do título) ·
  play/pause/stop · os gizmos · o SNAP real · repor câmara · os toggles
  dos painéis · a UI CLÁSSICA C++ (o fallback intacto).
- A DESCOBERTA REAL (o protocolo 2 da bridge): o CATÁLOGO publicado
  PELA ENGINE (os 13 PresetKind + a Camera especial + os 17 componentes
  do registo com as regras); os diálogos de criar TIC e adicionar
  componente com pesquisa/categorias/descrições; O BUG DA CÂMARA da
  1.0.0 CURADO; a edição por componente no Inspector (os MESMOS campos
  do C++ com as MESMAS clamps; o selo «ro» no só-leitura; o − com
  confirmação).
- A HIERARQUIA com pesquisa + colapso por nó + duplicar + mover para a
  raiz; o BROWSER com a ÁRVORE de pastas lateral + a data nos
  metadados.

### Engine
- ZERO mudança de comportamento no núcleo (a cláusula «preserve the
  engine»): as únicas linhas de produto C++ são a bridge ESTENDIDA (os
  comandos apontam às MESMAS funções dos botões C++) e o Host do
  main.cpp; o c33_virtual 1113/0 prova a UI C++ byte a byte.

## [ILLUSION-1.0.0] — 2026-11-28 — a STAGE 1: a reconstrução do editor + o APK assinado

O primeiro ILLUSION de cara nova (o plano: ROADMAP-ILUSION.md; a
verdade completa, provas coladas e pendências: RELATORIO-1.0.0.md).

### Feito
- A PONTE editor↔engine (`cpp/editor-bridge/`): comandos assíncronos
  drenados no ponto seguro do frame + snapshots JSON imutáveis (≤10 Hz)
  + blobs de miniaturas — a UI Compose NUNCA toca no estado da engine.
- O HUB DE PROJETOS em Compose (a tela de boas-vindas reconstruída: a
  marca com o OLHO azul-safira + «A New Beginning.»; criar com
  templates/abrir/importar/recentes/duplicar (cópia real)/renomear/
  apagar com confirmação/definições — cada botão com ação REAL; o
  formato projects.json e o VvProjects NÃO mudaram).
- O OVERLAY do editor em Compose (toolbar com play/pause/stop + gizmos
  + repor câmara; hierarquia com seleção/visibilidade/criar/apagar com
  confirmação; inspector com o transform EDITÁVEL (a convenção YXZ do
  Inspector C++) + os componentes em leitura real; o BROWSER DE ASSETS
  com árvore/breadcrumb/pesquisa/filtro/ordenação/grelha-lista/
  miniaturas/import com progresso/renomear-mover-copiar-apagar com
  confirmação e a CAUSA em cada falha — tudo pelo ProjectStorage
  (scoped storage por construção); a consola real com níveis/pesquisa;
  o estado de animação REAL; a barra de estado pela FONTE ÚNICA
  DrawStats). O editor C++ segue INTACTO como fallback («UI clássica»).
- A ASSINATURA (a pendência D-6 da ETAPA 0 FECHADA): a keystore NOVA
  dedicada (RSA 4096, alias `illusion`, 30 anos) + os 4 secrets VV_*
  configurados no repo pela API autorizada — o APK 1.0.0 sai ASSINADO e
  o apksigner do verify-entry-symbols volta a correr com chaves
  (docs/SIGNING.md — o registo da identidade, o backup e a forense da
  identidade antiga 44f39bed… que NÃO era recuperável: as passwords são
  secrets write-only).
- Pins ×13 NOVOS da bridge (tests/test_editor_bridge.cpp) · os 12 gates
  VERDES (5 recalibrados ao alvo Compose com o intuito de casa:
  projects_ui · reload_concurrency · theme_hex (+os .kt) · ui_vocab
  (+os .kt) · jni_parity (11 nativos, +byte[])) · c33_virtual 1113/0
  com a bridge integrada · a versão sobe a 1.0.0/139 (o gate
  release-identity aferra o tripé artifact==build==RELATORIO).

### Não verificado nesta etapa
- O checklist no device real (C33) — fica para o dono com o APK
  assinado do CI (o costume da casa: o artefacto do CI é o que se
  instala).
- Os 2 testes pesados de recursos (r039/streaming paralelo) correm NO
  CI (o veredicto autoritativo — as provas da sensibilidade da sandbox
  estão na MIGRATION.md §2-b desde a ETAPA 0).

## [ILLUSION-0] — 2026-11-28 — a migração (ETAPA 0)

O repo ativo passa a ser `criandojogodenovo-sketch/Illusion` — a
evolução do G.One VV. Registo completo das provas em `MIGRATION.md`.

### Feito
- Migração íntegra por mirror git: 5 ramos, 7555 objetos, histórico
  completo preservado (402 commits no `main`), destino inspecionado
  vazio antes do push, sem force-push, repo de origem intocado
  (verificado ref-a-ref depois).
- Verificação local da build inalterada (g++ 14.2): `test_core`
  0 falhas / exit 0 (1271 casos) · `c33_virtual` 1113 checks / 0 falhas ·
  `check_main.sh` OK · os 10 gates de documentação VERDE.
- Verificação no CI do repo novo (dispatch no `main` b7ea826): o
  C33 virtual VERDE; o core-tests vermelho por desvio do runner —
  o `ubuntu-latest` saltou de GCC 13.3 (out/2026, baseline verde)
  para GCC 15.2 (nov/2026) e dois testes de exatidão FP viraram
  (provas completas: MIGRATION.md §3-a).
- Pin `ubuntu-24.04` nos jobs `core-tests` e `c33-virtual`
  (repõe o compilador GNU 13.3.0 do baseline verde; zero linhas de
  produto mudaram — reversível, decisão D-0).
- O FECHO CONFIRMADO no CI do repo novo (commit f249af1):
  `core-tests` VERDE (a suíte completa no compilador do baseline) ·
  `c33-virtual` VERDE · `APK release` VERDE (unsigned) · o
  `verify-entry-symbols` vermelho SÓ no apksigner (a pendência D-6).
  No caminho, o sentinela ctx_state_curto apanhou o §0 novo do
  STATE.md acima do teto de 300 linhas (326) — comprimido ao estilo
  denso da casa (298) no mesmo fecho: o gate a funcionar como
  desenhado.
- Abertura da documentação da era nova: `MIGRATION.md`,
  `docs/ROADMAP-ILUSION.md` (o plano da reconstrução do editor em
  Kotlin/Compose — etapas 1..8, tudo PLANEADO), `CHANGELOG.md`,
  a secção §0 do `STATE.md` e o banner do `README.md`.

### Pendente (decisão do dono)
- D-6: os 4 secrets de assinatura no repo novo (o
  `verify-entry-symbols` fica vermelho sem eles — MIGRATION.md §3-b).
- D-0: endurecer os 2 testes de exatidão FP para reabrir o
  `ubuntu-latest` (MIGRATION.md §3-a).

### Não verificado nesta etapa
- O checklist no device real (C33) — não há APK novo assinado sem os
  secrets (D-6); a validação no device fica para o fecho da D-6 e as
  etapas do ROADMAP.
- Os ramos `estudo/primeiro-passo` e `proof/mutacao-R005/R006` não
  foram corridos no CI do repo novo (o GitHub só disparou workflow
  para o `forensics-087` no push em lote — MIGRATION.md §3-c).

## [G.One VV e anteriores]

O registo das versões 0.6.7 .. 0.12-W-1 (até `b7ea826`, vc 138)
continua em `docs/DIARIO.md` e `docs/arquivo/` — intocado.
