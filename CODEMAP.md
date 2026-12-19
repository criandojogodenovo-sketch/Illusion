# CODEMAP.md — onde vive o quê

Atualizado: 2026-12-20 · vc: 142 · UI2-INTEGRAÇÃO FECHADA

> REDESIGN UX/UI (mobile-first): a identidade 2.0 — o TRIÂNGULO por
> ordem do briefing (TriangleBackground.kt VECTORIAL, paleta
> #00A8FF/#0066FF/#1A1F2E, launcher/identity triangulares pelos
> scripts/illusion_triangle_gen.py + ils_triangle_icon_gen.py; os PNGs
> do olho arquivados em docs/arquivo/identidade-olho/) e a ARQUITECTURA
> pela ÁREA ÚTIL (`EditorAdaptive`: telemóvel<600dp folha+navegação
> inferior · tablet gavetas · desktop≥840 dock) + os painéis
> Debugger/Performance NOVOS com dados REAIS; o MODELO 1.2.1 segue.

> 1.2.1: A REPARAÇÃO DO OVERLAY NO C33 REAL — o OverlayDiagnostics.kt
> (a instrumentação da cadeia de medida no logcat ILLUSION/OVERLAY), o
> tema NÃO-flutuante da janela do overlay (app/src/main/res/values*/
> styles.xml + o decorFitsSystemWindows(false) do OverlayHost.kt), o
> MODELO DE MEDIDA EditorMeasure (hier 20%/160dp · insp 24%/280dp ·
> viewport NUNCA <50%; gavetas sem scrim) e o hub em DUAS COLUNAS com o
> olho 1,8× a dimensão menor (a íris inteira); o gate
> scripts/overlay_layout_check.py aferra o contrato no CI.

> 1.2.0 (STAGE 1.2): o MODELO DE MEDIDA AUTORITÁTIVO — a UI Compose
> publica o rect do buraco pela bridge (`viewportRect`, protocolo 2
> ADITIVO com o eco) e o main.cpp recorta o pass 3D por ELE.

> 0.12-W-1: a FONTE ÚNICA WE→params (SkyRenderer.h
> Params::fromEnvironment) + a LUA/estrelas + `precision highp int;`
> no FS (o achado GPU) + o clima por NOME (AmbientEnvironment.h
> targetEmitter) + a grelha na janela GL EXATA (Grid.cpp).
> 0.12-V: a composição parent∘local tem FONTE ÚNICA no TransformSystem.h
> (composeWorld + worldToLocalPos); a geometria do gizmo vive no
> gizmoAnchor do main; pins: test_012v_viewport.
> 0.12-E (E-1): o SDF/vidro/fogo DORMENTES — ZERO chamadores
> (app/src/main/cpp/ui/Sdf.h · app/src/main/cpp/render/SdfBatch.h ·
> app/src/main/cpp/ui/Glass.h · app/src/main/cpp/ui/Fire.h). VIVEM o
> desenho SIMPLES 2D (Y-1), os EFEITOS 2.5D (app/src/main/cpp/ui/
> Noise2D.h) e o LOGO (app/src/main/cpp/ui/Brand.h).
>
> Convenção de paths: TODOS os caminhos deste ficheiro são relativos à
> RAIZ do repo (exemplo: o registo da linguagem vive em
> app/src/main/cpp/voni/VoniRegistry.cpp) — nunca relativo à pasta cpp/,
> nunca só o nome da camada. O índice é ÍNDICE, não é a verdade — se
> divergir do código, investiga, reporta, corrige. Nunca inventa.

## §1 Quero... (mapa rápido)

| Quero... | Onde | Símbolos-chave |
|---|---|---|
| mexer na PONTE do editor Compose | app/src/main/cpp/editor-bridge/ (o EditorBridge.h é o contrato) | `bridge::install` / `frameTick` / `enqueueCommand` / `viewportRect` / os ADITIVOS `assignMesh`/`assignTex`/`importHdri` (o Host liga-os ao applyAssetPick/importHdriToEnv do main.cpp — a ATRIBUIÇÃO da UI2-INTEGRAÇÃO) |
| mexer na UI COMPOSE (o hub/os painéis) | app/src/main/java/vv/goni/editor/ + vv/goni/hub/ + ProjectManagerActivity.kt | `EditorClient` / `EditorOverlayScreen` / `TriangleBackground` |
| A INSTRUMENTAÇÃO do overlay (os logs de medida) | app/src/main/java/vv/goni/editor/OverlayDiagnostics.kt | `OverlayDiag` (janela/insets/origem/enviado/eco; tag ILLUSION/OVERLAY) |
| A JANELA do overlay (fullscreen/transparente) | app/src/main/java/vv/goni/editor/OverlayHost.kt + app/src/main/res/values*/styles.xml | `Illusion.EditorOverlay` / `setDecorFitsSystemWindows(false)` |
| O MODELO DE MEDIDA + a CLASSE + o PLAY (1.2.1 + REDESIGN + FASE 15) | app/src/main/java/vv/goni/editor/EditorOverlay.kt | `EditorMeasure` (hier 20%/160 · insp 24%/280 · viewport ≥50%) · `EditorAdaptive` (telemóvel<600 pós-insets / tablet / desktop≥840) · o ramo `playing` (o jogo exclusivo — docs/AUDITORIA-REDESIGN-FASE-15.md) |
| o rect USADO pela engine (o log pós-clamp) | app/src/main/cpp/platform/main.cpp | `viewport USADO` (on-change) |
| os gates do contrato do overlay no CI (1.2.1 + FASE 15 + UI2-INTEGRAÇÃO) | scripts/overlay_layout_check.py + scripts/fase15_check.py + scripts/ui2_integracao_check.py | a janela + o modelo + a cadeia + o hub · AS CURAS da FASE 15 (agora por RUN) · A ATRIBUIÇÃO (3 comandos + o fluxo do Inspector + os alvos) |
| mexer no TRIÂNGULO ANIMADO do hub | app/src/main/java/vv/goni/hub/TriangleBackground.kt (vectorial — zero PNGs) | `TriangleBackground` / `HubMotion` |
| mexer no ÍCONE da app (triangular) | scripts/ils_triangle_icon_gen.py — o ils_icon_gen.py é história | `foreground` / `monochrome` / `legacy_icon` |
| a IDENTIDADE estática (o eco no vazio) | scripts/illusion_triangle_gen.py | `illusion_identity*.png` |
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
| o NÚCLEO UI 2.0 (o novo) | app/src/main/cpp/ui2/ (FASES 1–6) | `UIRenderer`/`UIComponents`/`UIApp` |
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
- **app/src/main/cpp/ui/** — a apresentação: EditorUi, EditorLayout.h (as
  constantes — InspRow, as faixas k*Base; **0.12-C C-1**: hierHeaderRects
  — a FONTE ÚNICA da geometria do cabeçalho da hierarquia: o título com
  budget que ELIPSA + o ⋮ e o + à direita, o draw e os pins partilham;
  **0.12-C C-2**: menuSheetLayout — a FONTE ÚNICA do sheet do menu
  principal: a altura máxima + o maxOffset do scroll + a âncora 8dp com
  clamp; **0.12-C C-4**: browserSheetLayout — a FONTE ÚNICA da folha do
  NAVEGADOR (a linha 48dp, a ordem breadcrumb→pesquisa→raízes→Subir
  FIXO→lista, o card 92%/900dp dentro da safe-area) + hierEmptyInvite —
  a LADDER do convite do vazio da hierarquia),
  UiContext (as primitivas do cristal da 0.11-Y + os Sdf.h/Fire.h/
  Brand.h da 0.12-D DORMENTES — o sdfWidget e o CHOKE POINT
  drawButtonVisual emitiam por aqui), UiEditor (as ops de árvore PURAS
  + o navegador COMPACTO + o drawAutosaveDialog), Theme.h (as ÚNICAS
  cores — a ESCADA 0.12-C; o border dos INATIVOS #24242A),
  que os cards/sheets/toast consomem; **0.12-QoL A**: o border dos
  INATIVOS #24242A — o âmbar só no ativo/selecionado — e o divisor do
  UiContext lê o border), ViewportChrome
  (o chrome do viewport — o TOOLTIP do gizmo 0.12-A: legendTimer/
  legendArm no EditorState; o draw ganhou `dt, in` trailing),
  SafeArea.h (os rects puros — `scissor3dRect()` NOVO na 0.12-A: o
  scissor do pass 3D no modo UI; **0.12-C C-1**: kHierPct=0.20 — a
  hierarquia 20% e o viewport ≥60% por defeito),
  ViewportChrome **0.12-C C-2**: o GIZMO 40dp do canto REMOVIDO (o
  duplicado do Mover — o kVpGizmoId fica APOSENTADO como o kVpAddTicId do
  D21; os rects do layout são ZERO e o pin mover_unico aferra),
  BottomPanel (com o emptyStateIcon(tab) da **0.12-C C-4** — a FONTE
  ÚNICA do ícone do estado vazio por tab: o vazio usa o glifo da
  PRÓPRIA função; o IMPORTAR do vazio dos Assets liga o
  Actions::importPressed e o main abre o navegador na Download),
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
  drawUiViewport) e o Inspector de CONTROLO (0.12-B B-2: as 3 secções
  colapsáveis Transform/Aparência/Comportamento em
  uiInspectorPlanControl; os campos da base — margens/pivô/rotação/
  esticar/opacidade; os campos por tipo — texto/letra p/ Label e Button,
  raio/zona morta/sens p/ Joystick; os botões de RESET por campo, o
  EditorState::inspUiCollapsed guarda o colapso; SEM "remover
  joystick" — o apagar é do TIC).
  **0.12-B B-4 (as ações de cena)**: app/src/main/cpp/ui/EditorUi.h tem as FONTES PURAS
  (sceneRenamePath — o caminho do renomear com o filtro do addScene;
  sceneUniqueName — «main.001» Godot-style, a variante DUPLICAR;
  sceneDeleteAction — a decisão do 2-tap; sceneActionPick/kScenesAct*
  — os picks de ação) + o estado (EditorState::sceneDelArm — a linha
  com o apagar armado; textScene — o alvo do propósito 8); o
  drawScenesMenu desenha as 3 ZONAS de ação de 40 dp por linha
  (lápis/duplicar/lixeira) e despacha pelo tap re-despachado do scroll
  — o apagar só sai CONFIRMADO pelo 2.º toque.
- **app/src/main/cpp/ui2/** — ILLUSION UI 2.0, as FASES 1–7(+inspector) ao lado do sistema antigo (intocado): UIDocument/UIHierarchy (F1), UIViewport+UILayoutEngine (F2), UITransformEngine (F3, matrizes por UID), UIRenderer+UIAsset (F4; zero GL em ui2/), UIComponents (F5 — os 17 visuais, tabela lateral por UID), UIApp (F6 — init/feed/draw/term na app; F7 — a interacção: o claim persiste nos frames do gesto, o gesto no espaço LOCAL pelo picking da F3, o clip do scroll no hit-test, o joystick do composto segue o dedo) e UIInspector (F7c — o modelo de inspecção/edição pelas tabelas REAIS: a selecção pelo press, o painel TextInput+Enter-COMMIT, a raiz-bancada; RELATORIO-UI2-FASE7-INSPECTOR.md) e UIHierarchyView+UILibrary (F8 — a hierarquia: a vista achatada da árvore VIVA + as operações da F1 com a limpeza das tabelas + a biblioteca do catálogo REAL com a validação da F4; o pan do scroll GENERALIZADO; RELATORIO-UI2-FASE8.md) — a FASE 9 fechou a campanha com os pins de estabilização (tests/test_ui2_stabilization.cpp: o ciclo com reentrada, os 17 na cadeia, a edição integrada, a varredura orfã, o repouso; RELATORIO-UI2-FASE9.md) — e a AUDITORIA FORENSE CONTÍNUA das FASES 1–9 (docs/AUDITORIA-FORENSE-UI2-FASES-1-9.md: a expansão por UID integral sem colisões D1, a remoção de subárvores sem tecto D2, a janela virtual da hierarquia/biblioteca alcançável pelo arrasto D3, a pré-ordem com >72 filhos D17, o realce estável D15, as alocações instrumentadas com mallinfo2 D4 — tests/test_ui2_auditoria.cpp).- **app/src/main/cpp/components/** — os componentes do TIC: MeshRenderer
  (+ `impostorDistance`), CameraComp, Body3D, RigidBody3D, AudioPlayer,
  **Environment** (o WorldEnvironment: o céu é o clear, o HDRI pela MÉDIA
  CPU, o piso 0.25; **0.12-Y**), **ParticleEmitter** (0.12-Y-F1: as
  partículas GPU — a física no VS), **WindTIC** (0.12-Y-F2: o vento
  GLOBAL — windVector é a fonte pura) + **AmbientEnvironment**
  (0.12-Y-F2: o clima — applyWeatherPreset configura o PE do MESMO TIC;
  updateStorm gere o flash; o runtime NUNCA serializa), ScriptComp,
  AnimationPlayer, UI*, Input*. **0.12-B (a árvore de UI)**:
  app/src/main/cpp/components/Control.h (a BASE 2D dos elementos de UI —
  pos2D/tamanho/âncoras 9+esticar/margens/pivô/rotação/visível/opacidade;
  o payload por tipo é o UiElement por valor no campo `elem`; os 10 kinds
  incluem Joystick; o kind tem a FONTE no Control e o elem.kind fica
  espelhado) + app/src/main/cpp/components/UIRoot.h (o marcador da
  raiz). O app/src/main/cpp/components/UiCanvas.h é DEPRECATED — só lê
  (a compat: migrateUiCanvasToTree no SceneSerializer converte para a
  árvore no load).
- **app/src/main/cpp/platform/** — Android: main.cpp (a despachante —
  ANativeActivity, o ciclo por frame, drawTics), EngineLog, JNI glue,
  FileApi **0.12-C C-4**: o listDirEntries OCULTA as pastas ponto
  (as DIRETORIAS que começam por ponto saem; os ficheiros ponto ficam —
  a decisão 0.8.5 intacta).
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
  da PONTE — fila/snapshot/fs com a CAUSA/defesas), test_fase15_console.cpp (FASE 15: o contrato da consola — o prefixo "X/GONI", o contador global, a janela do tail, a fronteira >= do «limpar vista»), os test_fase_y* (ícone/tema/layout/cristal), os test_012* (a..w1 — os pins por
  campanha), test_voni.cpp, test_bench.cpp, test_gmeshv3.cpp, voni_refgen.cpp (o gerador), c33_virtual.cpp (o dispositivo virtual),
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
  vpchrome C++)/HierarchyPanel/InspectorPanel (a EDIÇÃO REAL + a ATRIBUIÇÃO mesh/tex/hdri da UI2-INTEGRAÇÃO — AssignPropRow+AssetAssignDialog+HdriImportDialog)/
  CreateTicDialog+AddComponentDialog (a DESCOBERTA)/AssetsPanel/
  ConsolePanel — os gates aferram tudo) · **1.2.0: o pacote
  vv/goni/hub/** (REDESIGN: o TriangleBackground VECTORIAL — o molde
  FloatState/paralaxe/giroscópio/partículas de sempre, SEM PNGs; o
  ON_PAUSE e o modo reduzido do HubMotion — os 9 PNGs do olho vivem
  ARQUIVADOS em docs/arquivo/identidade-olho/) · os
  scripts/illusion_triangle_gen.py + ils_triangle_icon_gen.py (os
  geradores — os assets são ASSADOS, o runtime só transforma).
- **ci/** + **scripts/** — os gates: scope_check.py (ci/scope.txt),
  docs_lint_check.py (ci/forbidden_docs_patterns.txt), docs_lint_state.sh
  (a regra STATE.md do §1.2 da 0.11-CTX), release_identity_check.py,
  y0_gen_icons.py (o gerador dos PNGs do launcher da 0.11-Y a partir de
  docs/iconegonevv.png — a escala do Y-0-fix: o G SÓLIDO a 65 % da
  zona segura),
  gmesh_docs_check.py, ui_vocab_check.py, theme_hex_check.py,
  hierarchy_check.py, jni_parity.py, link_parity.sh, check_main.sh,
  glyph_source_check.py, reload_concurrency_check.py, projects_ui_check.py,
  gizmo_camera_medidas.py.
- **docs/** — os y-*.png (os 13 ecrãs da 0.11-Y), REGRESSOES.md (as sentinelas
  R-NNN), GMESH_formato.md e GTEX_formato.md (a fonte de verdade dos formatos),
  LAYOUT_HIERARCHY.md, FASE3.5-PIN.md, os RELATORIO-0.12-* (as campanhas + o
  INVEST-RAM), RELATORIO-0.11-W-*.md, SAF_EXCEPTION.md, AUDIT_SAF_JNI.md,
  HANDSHAKE_AUDIT.md. (O arquivo das campanhas fechadas organiza-se na CTX-3.)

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
   vocabulário em controlKindName/controlKindFromName; o .goni partilha).
2. app/src/main/cpp/components/UiCanvas.cpp — o tamanho/cor/texto
   default em defaultSize/defaultColor/elementDefaultText (a FONTE ÚNICA
   da criação).
3. app/src/main/cpp/ui/UiRuntime.cpp — o draw no drawElement (por kind)
   e o hit-test se for interativo; a vista da árvore (collectUiTree)
   deriva o que for preciso (o padrão do joystick).
4. app/src/main/cpp/ui/Icons.h + hierIconFor
   (app/src/main/cpp/ui/EditorUi.cpp) — o ícone por tipo.
5. O Inspector: uiInspectorPlanControl (app/src/main/cpp/ui/UiEditor.cpp)
   — as linhas do tipo novo nas secções certas.
6. Pins em tests/test_012b_uitree.cpp (o round-trip + o draw).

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
