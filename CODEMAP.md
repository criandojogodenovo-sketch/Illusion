# CODEMAP.md — onde vive o quê

Atualizado: 2026-12-13 · vc: 197
> 1.3.2 (A PARIDADE DO EDITOR C++ + O CÉU COM DONO): o kNoEnvCoverage
> (a FONTE ÚNICA da cobertura sem dono) em
> app/src/main/cpp/components/Environment.h (o SkyRenderer.h referencia-
> -a) + o STARTER PROCEDURAL em app/src/main/cpp/core/Project.cpp + a
> MIGRAÇÃO DO «AMBIENTE» (ensureSceneAmbienteTic no
> app/src/main/cpp/platform/main.cpp · o passo 2.5 do
> postLoadMigrateAndFixup · o createSceneNamed semeia a cena nova) + os
> ops de paridade na bridge (setPanMode/alignCamToView/pasteTic em
> app/src/main/cpp/editor-bridge/EditorBridge.cpp — os hooks em
> bh.* no main.cpp; o eco "panMode"/"clip" no snapshot) + o HDRI pela
> bridge (o NÚCLEO PARTILHADO hdriImportApply no main.cpp · o op «envHdri»
> · o botão EnvHdriActions no InspectorPanel.kt) + as ENTRAS
> Collider/RopeComp no kCompMeta + o drag-reparent/multi-seleção/Colar em
> app/src/main/java/vv/goni/editor/HierarchyPanel.kt + a mãozinha/align na
> EditorTopBar.kt · pins em tests/test_editor_bridge.cpp + a FASE 1.3.2 do
> tests/c33_virtual.cpp.
> 1.3.1 (O CharacterBody DE JOGO): os 11 parâmetros POR CORPO em
> app/src/main/cpp/components/BodyComp.h (defaults = o de sempre; o
> round-trip no app/src/main/cpp/core/SceneSerializer.cpp grava SÓ o
> não-default) + o tick do CHARACTER refeito (a..g: aceleração/coyote/
> salto variável/slope limit + deslize/degrau/probe da normal/faceMove)
> em app/src/main/cpp/physics/PhysicsSystem.cpp + os props na tabela
> app/src/main/cpp/editor-bridge/ComponentProps.cpp (kBodyComp 18) ·
> pins em tests/test_charbody131.cpp + a FASE 1.3.1 do
> tests/c33_virtual.cpp.
> 1.3.0 (O FLUXO DE NÍVEIS + OS GLIFOS): os 5 ops de CENA por ÍNDICE + o
> campo "scenes"/o ask "autosave" no snapshot em
> app/src/main/cpp/editor-bridge/EditorBridge.cpp (os hooks apontam aos
> motores do app/src/main/cpp/platform/main.cpp; o núcleo do auto-save
> em autosavePerformRecovery/Discard) + o glifo do SOM e o losango
> drawFieldIconGlyph no ramo COMPOSE (a session «icons») + o menu
> «Cenas» em app/src/main/java/vv/goni/editor/SceneManagerDialog.kt ·
> pins em tests/test_editor_bridge.cpp + a FASE 1.3.0 do
> tests/c33_virtual.cpp.
> 1.2.31 (OS COLISORES VISÍVEIS + A ANIMAÇÃO POR CANAIS): o gizmo em
> app/src/main/cpp/ui/ColliderGizmo.h NOVO (o collect PURO: caixa/OBB
> 12 · esfera 72 · cápsula 52; o world do Transform3D traz o PAI) + o
> clipLine FONTE ÚNICA no app/src/main/cpp/ui/Gizmo.h (o LightGizmo
> delega) + os tokens collider* no app/src/main/cpp/ui/Theme.h + a
> session «colliders» no app/src/main/cpp/platform/main.cpp (o eco na
> EditorBridge.cpp) + a caixa default do attach no REGISTO do
> app/src/main/cpp/core/ComponentStore.cpp (o R-078 intacto; o NPC
> pelo add-with-init no Presets.cpp) + os chips P/R/E no
> AnimationWorkspace.kt (as prefs no AppSettings.kt) · pins em
> tests/test_colliders1231.cpp + a FASE 1.2.31 do c33_virtual.cpp.
> 1.2.30 (O FIX DO PRINT 1.2.29 · R-088): o buraco TRANSPARENTE da
> janela de Play + o scrim em FAIXAS (playScrimBands:
> app/src/main/cpp/ui/PlayWindow.h ↔ EditorHeightBudget.kt) + o
> CONTORNO de diagnóstico (g_playWindowDiag em
> app/src/main/cpp/platform/main.cpp · playDiag em
> app/src/main/cpp/ui/Theme.h) + o DOCK (o ESPELHO em
> app/src/main/cpp/ui/DockBudget.h ↔ dockClamp/dockApplied; o dock só
> sob a viewport no EditorOverlay.kt; a pref editor_dock_height_dp em
> AppSettings.kt) + o aviso a 1×/TIC (app/src/main/cpp/render/DrawDiag.cpp
> reason 256) e a Consola INTEIRA (app/src/main/cpp/platform/EngineLog.h
> kViewerLineMax 512) · pins em tests/test_fix1230.cpp + a FASE 1.2.30
> do tests/c33_virtual.cpp.
> 1.2.29 (O PLAY EM JANELA): a matemática PURA em
> app/src/main/cpp/ui/PlayWindow.h (o ESPELHO do playWindowFit) + o
> canal PRÓPRIO playWindowRect em
> app/src/main/cpp/editor-bridge/EditorBridge.cpp (o eco "play.window")
> + a PlayWindowOverlay no EditorOverlay.kt · pins em
> tests/test_playwindow1229.cpp + a FASE 1.2.29 do c33_virtual.
> 1.2.8–1.2.28 (OS ADRs + A PARIDADE + O HOTFIX DO BOOT): a TABELA DE
> REFLEXÃO em app/src/main/cpp/editor-bridge/ComponentProps.h/.cpp (o
> gate R-078) · os DIÁLOGOS/NPC (DialogComp.h + DialogsTab.kt) · o
> Canva/Áudio (UiWorkspace.kt) · o SafDispatch.h · o Ambiente implícito
> (Project.cpp) · ÁGUA/VEGETAÇÃO/VENTO/CORDA (WaterComp.h e irmãos) · as
> CAMADAS ESTACIONADAS (Parked.h) + o TRAÇO (BootTrace.h).
> ANIM-IMPORT F4/F2/F1: a timeline em app/src/main/cpp/editor-bridge/AnimationBridge.cpp · a UI em app/src/main/java/vv/goni/editor/AnimationWorkspace.kt · o FBX (FbxImporter.cpp) · a PELE (GmeshV3Stream.cpp).
> 1.2.1/1.2.0: A REPARAÇÃO DO OVERLAY — o MODELO DE MEDIDA (`viewportRect`). 0.12-W-1: a FONTE ÚNICA WE→params (app/src/main/cpp/render/SkyRenderer.h). 0.12-V: a composição parent∘local tem FONTE ÚNICA no app/src/main/cpp/core/TransformSystem.h; a fórmula do gizmo no app/src/main/cpp/ui/Gizmo.h.
> 0.12-E: o SDF/vidro/fogo DORMENTES (app/src/main/cpp/ui/Sdf.h + app/src/main/cpp/render/SdfBatch.h — ZERO chamadores). VIVEM os 2.5D (app/src/main/cpp/ui/Noise2D.h) e o LOGO (Brand.h/.cpp).
> Convenção de paths: TODOS os caminhos são relativos à RAIZ do repo
> (exemplo: app/src/main/cpp/voni/VoniRegistry.cpp). O índice é ÍNDICE,
> não é a verdade — se divergir do código, investiga, reporta, corrige.

## §1 Quero... (mapa rápido)

| Quero... | Onde | Símbolos-chave |
|---|---|---|
| mexer na PONTE do editor Compose | app/src/main/cpp/editor-bridge/ (o EditorBridge.h é o contrato) | `bridge::install` / `frameTick` / `enqueueCommand` / `viewportRect` |
| mexer na UI COMPOSE (o hub/os painéis) | app/src/main/java/vv/goni/editor/ + vv/goni/hub/ + ProjectManagerActivity.kt | `EditorClient` / `EditorOverlayScreen` / `EyeBackground` |

| o rect USADO pela engine (o log pós-clamp) | app/src/main/cpp/platform/main.cpp | `viewport USADO` (on-change) |
| o gate do contrato do overlay no CI | scripts/overlay_layout_check.py | a janela + o modelo + a cadeia + o hub |
| o OLHO do hub (1.2.10: só o asset estático) | app/src/main/java/vv/goni/hub/EyeBackground.kt (não invocado) + scripts/illusion_eye_hub_gen.py | `EyeBackground` / `HubMotion` |
| mexer no ÍCONE da app | scripts/ils_icon_gen.py — o y0_gen_icons.py é história | `build_foreground` / `build_monochrome` |
| mexer no editor de script | app/src/main/cpp/ui/ScriptEditor.cpp | (UI da 0.9.2) |
| mexer na linguagem V.ONI | app/src/main/cpp/voni/VoniRegistry.cpp | `kEntries` |
| mexer no runtime V.ONI | app/src/main/cpp/voni/VoniVm.cpp | `kCommands` |
| mexer nos linker/tyker | app/src/main/cpp/voni/VoniTykers.cpp | o motor dos tykers |
| serializar a cena (.goni) | app/src/main/cpp/core/SceneSerializer.cpp | `dump` / `loadText` |
| mexer no formato .gmesh | app/src/main/cpp/assets/GOwnFormats.cpp | `writeGMesh` / `readGMeshV3Meta` |
| mexer no import streaming | app/src/main/cpp/assets/GmeshV3Stream.cpp | conversor v3 |
| render por blocos | app/src/main/cpp/render/BlockMesh.cpp | `open` / `materializeBlock` / `draw` |
| impostores (3.75b) | app/src/main/cpp/assets/ImpostorIndex.cpp + app/src/main/cpp/render/Impostor.h | `ensureImpostor` / `relFor` |
| instancing de blocos (3.5b) | app/src/main/cpp/render/BlockMesh.cpp | draw por assinatura, teto 64 |
| a despachante principal | app/src/main/cpp/platform/main.cpp | drawTics, ordem por frame |
| adicionar um TU novo | DOIS CMakeLists (ver §3) | — |
| a sentinela R-NNN | tests/test_sentinels.cpp | `regress_*` |

## §2 Mapa por camada

- **app/src/main/cpp/voni/** — a linguagem V.ONI: VoniRegistry (a fonte
  única dos metadados + as FUNÇÕES da 0.12-U — o Kind::Funcao: abs/min/
  clamp/…/distance, UMA linha cada com Docs/argc), VoniCompile,
  VoniVm (o runtime, `kCommands` + o evalFuncao — despacho pelo REGISTO,
  sin/cos em GRAUS, View P universal), VoniTykers, VoniEngineHost (a
  ponte com o motor), VoniHighlight/VoniDocs (editor + docs). A referência gerada é
  VONI_referencia.md (+ llms.txt/llms-full.txt) — regenerada pelo alvo
  `voni_refgen` de tests/CMakeLists.txt.
- **app/src/main/cpp/core/** — o motor puro: Scene/Tic (a unidade é TIC),
  SceneSerializer (`.goni`: `dump`/`loadText`), ProjectStorage/FsStorage/
  SafStorage (SAF; **0.12-QoL D**: o `modifiedTime` — o default −1 é o
  desconhecido honesto), **0.12-QoL D**: AutoSave.h (as DECISÕES PURAS —
  o kPeriodSec 180, o due, o decide) + o Project::saveAutosave/
  loadAutosave (o autosave.goni NA RAIZ), Tick.h (o `TickGroup` +
  `TickGroups::add`), UndoStack, VoniSystem, Bench (R-017), AssetPersist,
  SceneTic.h (TIC + Transform3D), **0.12-V**: TransformSystem.h (o
  composeWorld é a FONTE ÚNICA da composição parent∘local).
- **app/src/main/cpp/render/** — o desenho: Renderer, Mesh, Camera, Grid,
  Cube/Primitives, Material (+ o PBR-LITE pela FONTE ÚNICA **Pbr.h**),
  Texture, GpuAssets (+ `impostorTexture`), BlockMesh (por BLOCOS do
  .gmesh v3), Impostor.h, QuadBatch, DrawStats, ThumbPng,
  SkyRenderer.{h,cpp} (o CÉU PROCEDURAL + o uThunderFlash),
  ParticleRenderer + ParticleShader (as partículas GPU + o uWind
  GLOBAL), GlDebug.h (toggles POR PASSE), GlResources.h e a
  sonda/recuperação contextEnsureAlive/contextRecover no main,
  **0.12-D (DORMENTE)**: o SdfBatch.h + o Glass.h (o KAWASE dual).
- **app/src/main/cpp/assets/** — importadores e formatos GL-free:
  GOwnFormats (.gmesh/.gtext/.gm), GmeshV3Stream (o streaming do
  conversor), GltfImporter/GltfAnim/GltfTextures/GltfInstantiate (os
  **5 SLOTS** na PASTA assets/<stem>/textures/ + o bind auto),
  ObjImporter, PngLoader, TexturePipeline/TexturePolicy/TextureCache,
  MipGen, ThumbRender/ThumbIndex, ImpostorIndex (o pico de RAM é UM
  bloco, R-041), AstcCompressor/Etc2Compressor + vendor/.
  **1.2.2 ANIM-IMPORT F3**: o glTF SEM malhas entra (a recusa fica para
  o ficheiro vazio) — o AssetConverter tem o helper gltfWriteGanim (o
  MESMO escritor do .gm para o glTF, o só-animações E o FBX) e o
  attachGAnim (GltfAnim) retargeta POR NOME de joint com o aviso
  honesto dos que não mapeiam (out-param com a contagem).
- **app/src/main/cpp/ui/** — a apresentação: EditorUi, EditorLayout.h (as
  constantes + as FONTES ÚNICAS da 0.12-C: hierHeaderRects do cabeçalho,
  menuSheetLayout do sheet, browserSheetLayout da folha do navegador),
  UiContext (as primitivas do cristal + os Sdf.h/Fire.h/Brand.h
  DORMENTES), UiEditor (as ops de árvore PURAS + o navegador COMPACTO),
  Theme.h (as ÚNICAS cores — a ESCADA 0.12-C; o border dos inativos
  #24242A), ViewportChrome (o TOOLTIP do gizmo; o GIZMO 40dp do canto
  REMOVIDO na C-2 — o kVpGizmoId APOSENTADO), SafeArea.h (os rects
  puros; kHierPct=0.20 — a hierarquia 20% e o viewport ≥60%),
  BottomPanel (emptyStateIcon(tab) — a FONTE ÚNICA do ícone do vazio),
  SettingsPage, ScriptEditor, DocsScreen, Gizmo, hierarquia.
  **0.12-B (a árvore de UI)**: app/src/main/cpp/ui/UiRuntime.h/.cpp tem
  a VISTA da árvore (UiTreeView + collectUiTree — o espelho UiCanvas
  alimenta o draw/hit/layout de 0.7.x; o joystick tem rect DERIVADO do
  TouchControls) + drawUiTree/hitTestUiTree/uiElementFromHit (o Play) +
  controlRect (os 9 cantos delegam no elementRect; o esticar = pai −
  margens) + findElementAnywhere procura TICs de UI por NOME;
  app/src/main/cpp/ui/UiEditor.h/.cpp tem a CRIAÇÃO da árvore
  (ensureUiRoot/uiAddTreeElement/uiAddTreeJoystick + uniqueNewTicName —
  a variante criação; o uniqueTicName do duplicate sempre sufixa), o
  MODO ÁRVORE do viewport (espelho + sincronização de volta no fim do
  drawUiViewport) e o Inspector de CONTROLO (B-2: 3 secções colapsáveis
  em uiInspectorPlanControl; os campos da base + os por tipo — texto p/
  Label/Button, raio/zona morta p/ Joystick; o RESET por campo; o
  inspUiCollapsed guarda o colapso; SEM "remover joystick" — o apagar é
  do TIC).
  **0.12-B B-4 (as ações de cena)**: app/src/main/cpp/ui/EditorUi.h tem as
  FONTES PURAS (sceneRenamePath/sceneUniqueName/sceneDeleteAction) + o
  drawScenesMenu (o apagar só sai CONFIRMADO pelo 2.º toque).
  **1.2.7 (os widgets de jogo)**: app/src/main/cpp/ui/PlayWidgets.cpp —
  o INPUT em Play do InputText/ScrollVert (o foco, o hook onInput, o
  pre-claim que NÃO rouba o joystick, o drag ScrollMath).
  **1.2.12 (o painel de diálogo)**: app/src/main/cpp/ui/DialogRuntime.cpp — a máquina + o feed + o draw em Play (o molde PlayWidgets: só reclama os dedos que nascem DENTRO).
- **app/src/main/cpp/components/** — os componentes do TIC: MeshRenderer
  (+ `impostorDistance`), CameraComp, Body3D, RigidBody3D, AudioPlayer,
  **Environment** (o WorldEnvironment: o céu é o clear, o HDRI pela MÉDIA
  CPU, o piso 0.25; **0.12-Y**), **ParticleEmitter** (0.12-Y-F1: as
  partículas GPU — a física no VS), **WindTIC** (0.12-Y-F2: o vento
  GLOBAL — windVector é a fonte pura) + **WaterComp**/**VegetationComp** (1.2.9: a água e o plantio puro) +
  **DialogComp**/**NpcComp** (1.2.12: as falas e o NPC) + **AmbientEnvironment**
  (0.12-Y-F2: o clima — applyWeatherPreset configura o PE do MESMO TIC;
  updateStorm gere o flash; o runtime NUNCA serializa), ScriptComp,
  AnimationPlayer, UI*, Input*. **0.12-B (a árvore de UI)**:
  app/src/main/cpp/components/Control.h (a BASE 2D dos elementos de UI —
  pos2D/tamanho/âncoras 9+esticar/margens/pivô/rotação/visível/opacidade;
  o payload por tipo é o UiElement por valor no campo `elem`; 12 kinds
  (Joystick + InputText/ScrollVert da 1.2.7 — o espelho do setKind é
  EXPLÍCITO a partir do 10) + app/src/main/cpp/components/UIRoot.h (o
  marcador da raiz). O UiCanvas.h é DEPRECATED — só lê (a compat: o
  migrateUiCanvasToTree do SceneSerializer converte p/ a árvore no load).
- **app/src/main/cpp/platform/** — Android: main.cpp (a despachante —
  ANativeActivity, o ciclo por frame, drawTics), EngineLog, JNI glue,
  FileApi **0.12-C C-4**: o listDirEntries OCULTA as pastas ponto
  (as DIRETORIAS que começam por ponto saem; os ficheiros ponto ficam —
  a decisão 0.8.5 intacta).
  FileApi **1.2.2 ANIM-IMPORT · Perna 3 (0.11-T-FIX)**: o
  `rangeIsFileBacked` TEM GERAÇÃO — `gMapGeneration` sobe em cada
  `unmapFile64` e o cache thread-local só responde com a geração IGUAL
  (o registro «file-backed» MORRE com o mapeamento; a reciclagem do
  malloc não o faz mentir) e o `dropRange` confina o madvise às páginas
  INTEIRAS do range (céu/floor — nunca fora de [addr, addr+len)).
  **0.12-B**: o "+" em modo UI cria pela ÁRVORE (uiAddTreeElement/
  uiAddTreeJoystick); o Play arma/aplica os botões da árvore
  (hitTestUiTree/uiElementFromHit) e desenha a árvore + TODOS os
  TouchControls. **0.12-B B-4 (as ações de cena)**: main.cpp tem
  renameSceneInProject (copia → escreve → remove o velho → o manifesto
  aponta o novo; a ativa continua), duplicateSceneInProject (o MESMO
  conteúdo num nome único) e deleteSceneInProject (o ficheiro/linha
  saem; a ATIVA recusa); o RENOMEAR usa o teclado in-app no
  PROPÓSITO 8 (o buffer pré-carregado; o alvo em textScene).
- **tests/** — a suíte do core (C++17, GL-free): test_main.cpp (o
  runner, GONI_ONLY/GONI_SKIP), TestFramework.h (TEST/EXPECT),
  test_sentinels.cpp (as sentinelas regress_*), test_ctx_pines.cpp (os
  pins dos índices), test_editor_bridge.cpp (ILLUSION 1.0.0: os 13 pins
  da PONTE — fila/snapshot/fs com a CAUSA/defesas), os test_fase_y*
  (ícone/tema/layout/cristal), os test_012* (a..w1 — os pins por
  campanha), test_voni.cpp, test_bench.cpp, test_gmeshv3.cpp,
  voni_refgen.cpp (o gerador), c33_virtual.cpp (o dispositivo virtual),
  bench_ram_curve.cpp (A-4), CMakeLists.txt, stub/glstub_fb.h (o
  rasterizador honesto), fixtures/.
- **app/src/main/cpp/editor-bridge/** — A PONTE editor↔engine (o par
  EditorBridge.h/EditorBridge.cpp: comandos assíncronos drenados no
  frameTick + snapshots JSON ≤10 Hz + blobs de thumbs; o main.cpp
  instala o Host com ponteiros às MESMAS funções dos botões C++; o
  overlay esconde os painéis C++). ILLUSION 1.1.0: o protocolo 2 com O
  CATÁLOGO (os presets do PresetKind + o especial Camera + CADA
  ComponentRegistry com label/desc/categoria/regras — a fonte única é a
  ENGINE, a UI NUNCA hardcodifica listas), a EDIÇÃO POR COMPONENTE
  (attachComponent pela FACTORY do registo · detachComponent pelo
  storage do tipo (o Transform3D recusado) · setComponentProp com a
  LISTA BRANCA dos MESMOS campos do Inspector C++ e as MESMAS clamps —
  o clima RE-APLICA pela FONTE ÚNICA applyWeatherToTarget), os comandos
  undo/redo/duplicateTic/saveScene/reparentTic/setSnap, o DIRTY do
  título (mutação OU arrasto do gizmo pelo eco do transform; o save
  apaga) e os METADADOS das props do inspector (id/tipo/w/min/max/hex).
  ILLUSION 1.2.0: o comando `viewportRect` (a UI publica o rect do
  buraco em px da superfície; a sanidade na bridge + o clamp PURO
  clampViewportToContent) + O ECO no snapshot ("viewport":{ok,x,y,w,h})
  — o MODELO DE MEDIDA AUTORITÁTIVO do espaço de trabalho (o main.cpp
  recorta o pass 3D/aspect/gizmo/orbit/pick pelo rect da UI; o fallback
  panelsRect mantém-se). Pins em tests/test_editor_bridge.cpp (os 13
  da 1.0.0 + os 7 da 1.1.0 + os 3 da 1.2.0).
- **app/src/main/java/vv/goni/** — a casca: VvActivity (JNI + o host do
  overlay Compose), ReloadGate (R-005), ProjectsFormat/VvProjects/UiIcons
  + o KOTLIN da era ILLUSION: ProjectManagerActivity.kt (o HUB 1.2.0:
  o OLHO ANIMADO é o FUNDO em ecrã inteiro e a UI vive por CIMA nos
  PAINÉIS DE VIDRO; o toggle «Animação reduzida» nas Definições) · o
  pacote editor/ (IllusionTheme/Icons/OverlayHost/EditorClient (o
  decode do protocolo 2 + O ECO viewportRect)/EditorOverlay (o LAYOUT
  1.2.0 com o MODELO DE MEDIDA AUTORITÁTIVO: os insets UMA vez, as
  larguras PROPORCIONAIS, o ViewportGeometry que PUBLICA o rect do
  buraco em coords do ECRÃ com o REPUBLISH)/EditorTopBar (a SUA região
  + os toggles CEDO) + a ViewportToolbar FLUTUANTE (o molde do
  vpchrome C++)/HierarchyPanel/InspectorPanel (a EDIÇÃO REAL)/
  CreateTicDialog+AddComponentDialog (a DESCOBERTA)/AssetsPanel/
  ConsolePanel — os gates aferram tudo) · **1.2.0: o pacote
  vv/goni/hub/** (EyeBackground — as 7 animações A..G do olho com o
  loop a escrever SÓ em FloatState lido na fase de desenho, o
  ON_PAUSE e o modo reduzido do HubMotion) · os
  scripts/illusion_eye_hub_gen.py + ils_icon_gen.py (os geradores —
  os assets são ASSADOS, o runtime só transforma).
- **ci/** + **scripts/** — os gates: scope_check.py (ci/scope.txt),
  docs_lint_check.py, docs_lint_state.sh (a regra STATE.md),
  release_identity_check.py (build.gradle ↔ workflow ↔ RELATORIO),
  gmesh_docs_check.py, ui_vocab_check.py, theme_hex_check.py,
  hierarchy_check.py, jni_parity.py, link_parity.sh, check_main.sh,
  glyph_source_check.py, reload_concurrency_check.py, projects_ui_check.py
  (1.2.10: o contrato do hub de sidebar), overlay_layout_check.py (1.2.10:
  a secção D do hub novo), gizmo_camera_medidas.py (1.2.10: 56..144dp).
- **docs/** — os y-*.png (os 13 ecrãs da 0.11-Y), REGRESSOES.md (as
  sentinelas R-NNN), GMESH_formato.md e GTEX_formato.md (a fonte de
  verdade dos formatos), LAYOUT_HIERARCHY.md, FASE3.5-PIN.md, os
  RELATORIO-0.12-* (as campanhas + o INVEST-RAM), RELATORIO-0.11-W-*.md,
  SAF_EXCEPTION.md, AUDIT_SAF_JNI.md, HANDSHAKE_AUDIT.md. (O arquivo das
  campanhas fechadas organiza-se na CTX-3.)

## §3 Pontos de extensão (receitas)

### Adicionar um COMANDO V.ONI novo
1. app/src/main/cpp/voni/VoniRegistry.cpp — entrada em `kEntries`
   (o registo é a FONTE ÚNICA: docs, sintaxe e validação nascem daí).
2. app/src/main/cpp/voni/VoniVm.cpp — handler em `kCommands`.
3. app/src/main/cpp/voni/VoniEngineHost.h/.cpp — se o comando precisa do
   motor (os hosts que não têm motor devolvem «indisponível» honesto).
4. Regenerar a referência: construir e correr o alvo `voni_refgen`
   (tests/CMakeLists.txt) — VONI_referencia.md + llms*.txt regenerados; a
   bijeção é vigiada pela sentinela R-013.
5. Pin em tests/test_voni.cpp (ou test_voni_* novo na suíte).
6. docs/REGRESSOES.md — se for estrutural, sentinela nova com a mutação
   colada no relatório.

### Adicionar um COMPONENTE de tyker
1. app/src/main/cpp/voni/VoniRegistry.cpp — a entrada do componente nos
   metadados do registo central (o kComponents e o argc/min-max vivem NO
   REGISTO — VoniRegistry.h —, não no Tykers; UMA fonte alimenta tudo).
2. app/src/main/cpp/voni/VoniTykers.cpp — o handler (o MOTOR executa; a
   tabela do registo aponta para ele).
3. Regenerar com `voni_refgen`.
4. Pin na suíte (o ciclo do linker, o find obrigatório, os args na
   ativação).
5. docs/REGRESSOES.md — sentinela se estrutural.

### Adicionar um ELEMENTO DE UI novo (0.12-B)
1. app/src/main/cpp/components/Control.h — o KIND novo no enum (o
   vocabulário em controlKindName/controlKindFromName; o .goni partilha;
   a partir do 10 o Control::Kind DIVERGE do UiElement::Kind — o setKind
   mapeia EXPLÍCITO, nunca por cast).
2. app/src/main/cpp/components/UiCanvas.cpp — o tamanho/cor/texto
   default em defaultSize/defaultColor/elementDefaultText (a FONTE ÚNICA
   da criação).
3. app/src/main/cpp/ui/UiRuntime.cpp — o draw no drawElement (por kind)
   e o hit-test se for interativo; a vista da árvore (collectUiTree)
   deriva o que for preciso (o padrão do joystick).
4. app/src/main/cpp/ui/Icons.h + hierIconFor
   (app/src/main/cpp/ui/EditorUi.cpp) — o ícone por tipo.
5. O Inspector: uiInspectorPlanControl (app/src/main/cpp/ui/UiEditor.cpp)
   — as linhas do tipo novo; o INPUT de Play em PlayWidgets.cpp (o molde
   da 1.2.7); pins em tests/test_widgets127.cpp.

### Adicionar um CAMPO no .goni
1. app/src/main/cpp/components/<Component>.h — campo com default
   explícito (o default é o contrato de compat).
2. app/src/main/cpp/core/SceneSerializer.cpp — o `dump` escreve e o
   `loadText` lê; campo NOVO só viaja no ficheiro quando != default
   (os .goni antigos ficam byte a byte).
3. Pin de compat byte a byte: ficheiro antigo lê igual; round-trip não
   cria «edit» fantasma.

### Adicionar um CAMPO no .gmesh
1. app/src/main/cpp/assets/GOwnFormats.h — flag nova ou cauda opcional
   (o padrão GTB1/GTB2: cauda encadeada, CRC, ficheiro novo abre em build
   antiga SEM saber).
2. app/src/main/cpp/assets/GOwnFormats.cpp — `writeGMesh` +
   `readGMeshV3Meta` (e os leitores encadeados com out-param opcional —
   os chamadores antigos ficam byte a byte).
3. app/src/main/cpp/assets/GmeshV3Stream.cpp — se o streaming também
   transporta o campo.
4. app/src/main/cpp/render/BlockMesh.cpp — ler no `open`.
5. Pins: o .gmesh antigo SEM a flag lê igual; CRC podre = erro legível;
   docs/GMESH_formato.md atualizado (o gate gmesh-docs aferra).

### Adicionar um SISTEMA (por frame)
1. app/src/main/cpp/core/Tick.h — a ordem é o `TickGroup` (enum + 
   `TickGroups::add`); escolher o grupo certo (o UI desenha DEPOIS, não é
   um TickGroup).
2. app/src/main/cpp/platform/main.cpp — registar o sistema e chamá-lo na
   despachante (a ordem real por frame vive aqui — drawTics incluído).
3. Considerar a posição face a Transform/Animation/Physics (o frame é
   colheita → grupos → submissão).

### Adicionar um FICHEIRO .cpp NOVO ← CRÍTICA
1. Criar <nome>.h e <nome>.cpp na camada correta (app/src/main/cpp/<camada>/).
2. Adicionar <nome>.cpp em tests/CMakeLists.txt (para os pins).
3. Adicionar <nome>.cpp em app/src/main/cpp/CMakeLists.txt (para o APK —
   o sítio onde o bug «undefined symbol no CI» vive).
4. Verificar que AMBOS os CMakeLists têm o ficheiro:
   `git grep "<nome>.cpp" -- '*CMakeLists.txt'` → 2 resultados.
5. Se só der 1 resultado: falta um. Corrigir ANTES de commitar.

JUSTIFICAÇÃO (a ferida real): a 3.75b (1524148) adicionou
app/src/main/cpp/assets/ImpostorIndex.cpp só ao tests/CMakeLists.txt —
o APK morreu no link (undefined symbol). O fix foi UMA linha (caaef02).
Os test_*.cpp são só da suíte — a regra dos DOIS CMakeLists é para TU
do core.

### Adicionar uma SENTINELA
1. tests/test_sentinels.cpp — função `regress_<nome>` (o nome é o
   CONTRATO em docs/REGRESSOES.md).
2. docs/REGRESSOES.md — entrada R-NNN nova (categoria, origem, comando,
   declaração).
3. Mutação OBRIGATÓRIA colada no relatório (quebrar o fix → vermelho →
   repor → verde).

### Mexer no render de blocos
- app/src/main/cpp/render/BlockMesh.h — o contrato.
- app/src/main/cpp/render/BlockMesh.cpp `open` — abrir (header + tabela
  de blocos + materiais; ZERO bytes de dados).
- app/src/main/cpp/render/BlockMesh.cpp `materializeBlock` — carregar UM
  bloco (o pico de RAM é o span da faixa + o MeshData, R-041).
- app/src/main/cpp/render/BlockMesh.cpp `draw` — desenhar (culling + LOD
  + instancing por assinatura + ordem BLEND longe→perto).
- app/src/main/cpp/render/BlockMesh.cpp `ensureBlock`/evict — a cache LRU.

## §4 Padrões de leitura

- O header ANTES do .cpp (o contrato está no header).
- `git grep -n "símbolo"` e ler ±20 linhas — nunca ficheiros >1000 linhas
  por inteiro.
- Seguir o call chain: main → system → component → primitive.
- Procurar TABELAS (`kEntries`, `kCommands`, InspRow) — o registo central
  alimenta docs e validação.
- Ler os pins ANTES de tocar no código (o teste diz o contrato real).

## §5 Onde NÃO tocar sem ler primeiro

- app/src/main/cpp/platform/main.cpp — a despachante (a ordem por frame).
- app/src/main/cpp/core/SceneSerializer.cpp — a compat do .goni.
- app/src/main/cpp/assets/GOwnFormats.cpp — a compat do .gmesh.
- app/src/main/cpp/ui/EditorLayout.h — as constantes do editor (as leis
  de desenho/toque).
- app/src/main/cpp/voni/VoniRegistry.cpp — a fonte única da linguagem.
- tests/CMakeLists.txt — a lista de fontes dos pins.
- app/src/main/cpp/CMakeLists.txt — a lista de fontes do APK (a causa
  raiz do bug ImpostorIndex da 3.75b foi o desalinhamento entre ESTES
  DOIS ficheiros — ver a receita CRÍTICA do §3).

## §6 Atualização

Atualizar quando o código mudar. Se o CODEMAP não reflete o código, é
dívida — corrigir antes de fechar a próxima sub-fase (a receita que
falhar na prática corrige-se no MESMO commit que a usa).
