// platform/main.cpp — android_main (glue) da G.One VV — F3.
// Fluxo: glue → EGL/GLES3 (depth 24) → loop de timestep fixo
//        → TickGroups (Pre→Up→Post→Render; TransformSystem no Update)
//        → pass 3D (todos os TICs com MeshRenderer + grid, depth test)
//        → pass UI (toolbar F1 + Hierarchy/Inspector/menus F3, sem depth).
#include <android_native_app_glue.h>
#include <android/configuration.h>   // 0.9.6.1 (PASSO 0): AConfiguration_getDensity
#include <GLES3/gl3.h>
#include <algorithm>   // 0.11-W (3.5b): stable_sort/find do batch instanciado
#include <atomic>   // 0.8.10: progresso do import entre threads
#include <cmath>
#include <cstdio>
#include <cstdlib>   // 0.8.11: atof do settings.goni
#include <cstring>   // 0.8.11: strcmp do probe
#include <ctime>   // 0.8.11: nome do clip gravado (rec-<unix>.gi)
#include <map>   // 0.8.11: cache de clipes .gi
#include <memory>
#include <mutex>   // 0.8.11: PCM da gravação entre worker e frame
#include <thread>   // 0.8.10: import job fora do frame loop

#include "assets/AssetConverter.h"   // 0.8.10: import streaming + formatos próprios
#include "assets/ZipExtract.h"       // 0.8.10: archives (extrair ≠ importar)
#include "assets/GiFormat.h"         // 0.8.11: clips .gi (ADPCM/OGG/MP3)
#include "components/AudioPlayer.h"  // 0.8.11: o TIC de áudio
#include "core/AudioEngine.h"        // 0.8.11: misturador
#include "platform/AudioOut.h"       // 0.8.11: backend AAudio/AudioTrack
#include "ui/AudioWorkspace.h"      // 0.8.11: o workspace modo ÁUDIO
#include "assets/GOwnFormats.h"       // 0.8.10: .gmesh/.gtext/.gm
#include "assets/ObjExporter.h"
#include "assets/TextureCache.h"
#include "assets/TexturePipeline.h"
#include "assets/TexturePolicy.h"   // 0.10-M (5A): o perfil do projeto
#include "components/CameraComp.h"   // 0.7.7: câmara de cena
#include "components/HealthComp.h"   // 1.3.4 (a linha TPS): o passo da vida
#include "components/MeshRenderer.h"
#include "components/TouchControls.h"
#include "components/Transform3D.h"
#include "components/AnimationPlayer.h"   // 0.8.0 (F7): animação
#include "components/SkeletonComp.h"   // 0.8.2 (F7): skinning
#include "components/UiCanvas.h"   // 0.8.0: tracks de UI
#include "components/TerrainComp.h"   // fase/terreno T1: o heightmap
#include "assets/GltfAnim.h"   // 0.8.1 (F7): clips de animação do glTF
#include "assets/GltfImporter.h"     // 0.9.6 (G6): parse do GLB do bench
#include "assets/GltfInstantiate.h"  // 0.9.6 (G6): TIC do mesh importado
#include "core/Bench.h"              // 0.9.6 (G6 · R-017): benchmarks reais
#include "core/AnimationSystem.h"   // 0.8.0: avanço em Play
#include "core/VoniSystem.h"   // 0.9.2: a "central" da V.ONI (spec §3)
#include "voni/Voni.h"
#include "editor-bridge/VoniReflect.h"   // 1.2.25: a reflexão tic.COMP.campo
#include "voni/VoniRegistry.h"   // 0.9.5: a referência p/ o clipboard
#include "core/AssetPersist.h"
#include "core/FsStorage.h"
#include "core/PlaySnapshot.h"
#include "core/Presets.h"
#include "core/Project.h"
#include "core/AutoSave.h"
#include "core/SafStorage.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/Tick.h"
#include "core/Time.h"
#include "core/TransformSystem.h"
#include "core/CameraUtil.h"   // 0.7.7: uma câmara ativa por cena
#include "physics/InputSource.h"
#include "physics/PhysicsSystem.h"
#include "platform/Log.h"
#include "platform/EngineLog.h"
#include "platform/BuildInfo.h"   // 0.8.10: identidade (banner/dumps)
#include "platform/CrashHandler.h"
#include "platform/EglContext.h"
#include <EGL/egl.h>   // 0.12-Z F3: as sondas (eglGetCurrentContext/surface)
#include "render/GlDebug.h"   // 0.12-Z F0: o diagnóstico do contexto GL
#include "render/GlResources.h"  // 0.12-Z F1: o GLResourceManager
#include "render/ViewportFbo.h"
#include "platform/FileApi.h"
#include "platform/InputState.h"
#include "platform/BlackBox.h"   // F4-Z2: a caixa negra
#include "platform/BootTrace.h"   // 1.2.28: o traço PASSIVO do boot (átomicos + boot-trace.txt)
#include "core/Parked.h"   // 1.2.28: as camadas estacionadas (água/vegetação/corda)
#include <sys/stat.h>   // F4-Z2: o mkdir do fallback da caixa
// F4-Z2: o stub GLES do CI não traz estes 3 (o padrão do #define
// local 7381) — a caixa negra usa-os nas linhas ~1354
#ifndef GL_RENDERER
#define GL_RENDERER 0x1F01
#endif
#ifndef GL_VERSION
#define GL_VERSION 0x1F02
#endif
#ifndef GL_PACK_ALIGNMENT
#define GL_PACK_ALIGNMENT 0x0D05
#endif

// F4-Z2: as declaracoes antecipadas da caixa negra (a definicao fica em
// baixo ~5800; os usos comecam em cameraEnsureSane ~1100) - LINKAGE
// INTERNO (o padrao 1-TU; ver platform/BlackBox.h)
namespace vv { namespace blackbox {
static void arm(const char* why);
static std::string buildText();
static bool waitIdle(int timeoutMs);
static const char* hostDir();
}}
#include "platform/StorageBridge.h"
#include "platform/StoragePerm.h"
#include "platform/ImeQueue.h"   // 0.9.1: fila do IME do sistema + orientação
// ILLUSION 1.0.0 (STAGE 1): a ponte do editor Compose — comandos assíncronos
// + snapshots de estado (o contrato vive no header; a UI reconstruída fala
// SÓ com ela, o ciclo de vida deste main.cpp segue intocado)
#include "editor-bridge/EditorBridge.h"
#include "editor-bridge/AnimationBridge.h"
#include "render/BlockMesh.h"   // 0.10-M (PASSO 4): render por blocos
#include "render/Camera.h"
#include "render/Cube.h"
#include "render/Grid.h"
#include "render/GpuAssets.h"
#include "render/Impostor.h"   // 0.11-W (3.75b): a decisão/matriz/quad do impostor
#include "render/Mesh.h"
#include "render/Primitives.h"   // 0.8.0 (F7): primitivas procedurais
#include "render/Renderer.h"
#include "render/SkyRenderer.h"   // 0.12-Y (3.Y-D): o céu procedural
#include "render/ParticleRenderer.h"  // 0.12-Y-F1: as partículas GPU
#include "render/RopeRender.h"       // 1.2.8 (ADR-011): a corda por linha
#include "render/DrawDiag.h"       // 1.2.14 (Bloco B): o porquê de não desenhar
#include "render/WaterRender.h"      // 1.2.9 (ADR-006): a água (nível SIMPLES)
#include "render/VegetationRender.h" // 1.2.9 (ADR-006): a vegetação instanciada
#include "components/RopeComp.h"     // 1.2.8 (ADR-011): o RopeComp do TIC
#include "components/WaterComp.h"    // 1.2.9 (ADR-006): o AguaComp do TIC
#include "components/VegetationComp.h" // 1.2.9 (ADR-006): o VegetationComp do TIC
#include "components/DialogComp.h"   // 1.2.12 (ADR-008 P3): o diálogo
#include "components/NpcComp.h"      // 1.2.12 (ADR-008 P1): o NPC
#include "render/ParticleShader.h"   // 0.12-Y-F1: as puras fx:: (o M-Yf1)
#include "render/ThumbPng.h"    // 0.9.0: miniatura do projeto (thumb.png)
#include "render/TerrainMesh.h"  // fase/terreno T1: a malha pura do chunk
#include "ui/TerrainSculpt.h"    // fase/terreno T2: a escultura (feed/undo/anel)
#include "core/SceneBounds.h"   // 0.8.9: AABB da cena → far dinâmico editor+Play
#include "core/UndoStack.h"    // 0.9.0: undo/redo por snapshot
#include "ui/EditorUi.h"
#include "ui/PlayWindow.h"   // 1.2.29: a matemática pura da janela de Play
#include "ui/Strings.h"   // 0.9.6.18 (D4a): a tabela localizada (o locale do device)
#include "ui/Toolbar.h"   // 0.9.0: top bar 56 + tab bar de modo 48 (spec D)
#include "ui/ViewportChrome.h"   // 0.9.0: stack/toolbar inferior/triad (spec D)
#include "ui/BottomPanel.h"     // 0.9.0: painel de baixo + status 24dp (spec E/K)
#include "ui/SettingsPage.h"   // 0.9.0: página de Settings (spec I)
#include "ui/CamGizmo.h"   // 0.7.7: frustum/handles/câmara de jogo
#include "ui/LightGizmo.h"
#include "ui/ColliderGizmo.h"   // 1.2.31: os colisores visíveis no editor
#include "ui/Gizmo.h"
#include "ui/Timeline.h"   // 0.8.0 (F7): editor de timeline da animação
#include "ui/FontAtlas.h"
#include "ui/UiContext.h"
#include "ui/UiEditor.h"   // 0.7.0: editor de UI dedicado (viewport 2D,
                            // teclado in-app, menu contextual, diálogos)
#include "ui/UiRuntime.h"  // 0.7.0: runtime da UI criável (draw/hit/ações)
#include "ui/PlayWidgets.h"   // 1.2.7: o input dos widgets de jogo (ADR-005 P1/P2)
#include "ui/DialogRuntime.h"   // 1.2.12 (ADR-008): o painel de diálogo
#include "ui/SceneFx.h"   // 0.7.1: transições de cena (fade/slide)

using namespace vv;

namespace {

EglContext g_egl;
Renderer   g_renderer;
FontAtlas  g_font;
FontAtlas  g_fontMono;   // FASE UI H: o 2.º atlas — o MONO do código
UiContext  g_ui;
InputState g_input;
// A Compose pointer lives in the Dialog, not the native AInputQueue. Keep
// its slots separate so a late cancellation cannot release classic input.
ViewportTouchStream g_viewportTouches;
using TouchAction = ViewportTouchStream::Action;
struct ReceivedViewportTouch {
    f32 x = 0, y = 0;
    bool pending = false;
    double lastLog = -1.0;
};
ReceivedViewportTouch g_receivedViewportTouch[kMaxPointerSlots][4];

Scene      g_scene;
Time       g_time;
bool       g_ready = false;

// ---- 1.2.28 (HOTFIX DO BOOT · R-086): O BOOT PASSIVO -----------------------
// O print do dono 1.2.27/190 no C33: o boot pára DEPOIS do áudio (a
// última linha é «áudio oboe ATIVO»; nunca chega ao 6/6 nem diz
// FALHOU — duas aberturas no MESMO ponto, viewport preta). A 1.2.25
// arrancava: a regressão está no que a 1.2.26/1.2.27 mexeram no
// caminho crítico. A CURA DO HOTFIX: o arranque volta ao nível da
// 1.2.25 — SEM watchdog, SEM sonda glcaps, SEM o anel EngineLoopDiag,
// SEM o publishBootState (a thread da engine NÃO toma o mutex da
// bridge durante o boot). O DIAGNÓSTICO fica PASSIVO (BootTrace.h):
//   · os marcadores BOOT n/N no engine.log (a Consola lê o tail — o
//     dono vê o ponto exacto sem adb);
//   · o boot-trace.txt (fwrite+fflush por passo — sobrevive a um
//     travamento a meio do passo seguinte);
//   · os ATÓMICOS step/fail/frames (o snapshot mínimo do boot nasce
//     na THREAD DO POLL — bridge::snapshotCopy — nunca na engine).

// o marcador BOOT n/N — CADA passo do arranque diz OK|FALHOU(motivo)
// no engine.log (passivo) E no boot-trace.txt (fwrite+fflush) E nos
// átomicos do BootTrace (o poll da UI lê o passo em tempo real).
static void bootMark(int n, const char* nome, bool ok,
                     const char* motivo = "") {
    if (ok) {
        elog::info("BOOT %d/6 %s OK", n, nome);
    } else {
        elog::info("BOOT %d/6 %s FALHOU (%s)", n, nome,
                   (motivo && motivo[0]) ? motivo : "motivo no log acima");
    }
    boottrace::mark(n, nome, ok, motivo);   // 1.2.28: o traço passivo
}

// ---- F2: viewport 3D -------------------------------------------------------
Camera g_camera;              // orbit: 1 dedo = yaw/pitch, pinch = zoom (FIXA — F8)
Mesh   g_cubeMesh;            // cubo procedural (PLACEHOLDER — F5 importa mesh)
Grid   g_grid;                // grid de chão: quad 4 vértices + shader (F3.1; F8 pode virar gizmo)
// 0.12-Y (3.Y-D): O CÉU PROCEDURAL — o quad fullscreen desenhado PRIMEIRO
// quando o WorldEnvironment pede skyType == 1 (o 0 = o clear de sempre,
// byte a byte). g_skyTime é o relógio das NUVENS (frame real — a pausa
// congela o céu; a mesma honra do sdf::g_time).
SkyRenderer g_sky;
f32         g_skyTime = 0.0f;
bool        g_authoredLightingEnabled = true;
f32         g_authoredLightingCpuMs = -1.0f;  // sem medição neste frame
u32         g_authoredLightingSubmitted = 0;

// 0.12-Y-F1: AS PARTÍCULAS GPU — um ParticleRenderer para a cena (o MESMO
// programa para todos os emissores; o buffer de seeds nasce UMA VEZ).
// g_fxTime é o relógio das PARTÍCULAS (frame real — a pausa congela, a
// MESMA honra do g_skyTime/sdf::g_time).
ParticleRenderer g_particles;

// 1.2.8 (ADR-011) — A CORDA POR LINHA: um RopeRender para a cena (o MESMO
// programa para todas as cordas; o buffer dinâmico reutiliza-se por draw)
RopeRender g_ropes;

// 1.2.9 (ADR-006) — A ÁGUA E A VEGETAÇÃO: os renderers da FASE 2 (a água
// desenha no passe BLEND da geometria; a vegetação no OPAQUE com discard)
WaterRender g_water;
VegetationRender g_veg;

f32              g_fxTime = 0.0f;



// 0.12-Z2 F3: O ORÇAMENTO DO CLIMA — a EMA do frame real degrada o COUNT
// dos emissores de CLIMA (com AmbientEnvironment ativo) abaixo de 50 fps
// e recupera acima de 58 (o histerético). Os emissores do UTILIZADOR
// nunca são tocados. O mecanismo é pin-aferrado com dt sintético; os
// números do Mali GE8320 entram na VERIFICAÇÃO NO DISPOSITIVO.
fx::WeatherBudget g_weatherBudget;

// ---- F3: editor ------------------------------------------------------------
editor::EditorState g_editor;        // seleção + overlays
TickGroups          g_systems;       // runner (não-dono)
TransformSystem     g_transformSystem;

// ---- 0.8.0 (F7): ANIMAÇÃO ---------------------------------------------------
// Sistema no grupo Update (ANTES do TransformSystem: escreve pos/rot/scale
// e chama updateWorld; o Transform reconfirma). Gate `enabled` como a
// física — só avança em Play; o preview do editor vive na timeline.
AnimationSystem     g_animSystem;
timeline::State     g_timeline;      // scrub/keys/preview entre frames

// ---- 0.8.10 (F8): TROCA DETERMINÍSTICA DE PRIMITIVA — SEM CACHE ----------
// História (a fonte da intermitência do C33): 0.8.0 criou um cache de
// meshes GL por assinatura (1 assinatura = 1 objeto partilhado por TODOS
// os TICs); 0.8.7 deu-lhe cap+evicção+negative-cache; 0.8.9 validou antes
// do upload. A intermitência SOBREVIVEU ("cubo funciona quase sempre,
// esfera e cilindro só às vezes") porque TODAS as trocas partilhavam O
// MESMO caminho de cache — evicção/release/rebind em qualquer ponto podia
// mexer no mesh de OUTRO TIC. DECISÃO DO DONO (0.8.10): o cache MORRE.
//
// Nova regra — um mesh POR MeshRenderer com primOn, um SÓ caminho:
//   • PEDIDO (pick do seletor, params no Inspector, load, preset):
//     mr->primOn=true + mr->prim=<assinatura> + mr->mesh=null (PENDENTE);
//   • PONTO SEGURO do frame (início, ANTES de qualquer submissão GL):
//     primFlushPending() → primUploadOne(mr) por pendente:
//       passo=gerador   → makePrimMesh (dados)
//       passo=validacao → verts>0/idx>0, coords finitas, AABB não degen.
//       passo=upload    → Mesh::create + SELF-CHECK (contagens pós-upload)
//       passo=bind      → troca atómica do ponteiro; o ANTIGO vai p/ COVA
//   • DEFERRED FREE: a cova (g_primGrave) morre no INÍCIO do frame
//     SEGUINTE (primGraveDig) — os comandos do frame corrente ainda podem
//     referenciar os buffers antigos; NUNCA se apaga no mesmo frame.
//   • FALHA em qualquer passo: o mesh ANTERIOR fica (render continua),
//     seleção intacta, primNeg=true (backoff — o rebind por frame NÃO
//     insiste: anti retry-storm), log `mesh: troca <de>→<para>
//     passo=<p> ERRO(<razão>)` + toast no ecrã.
std::vector<std::unique_ptr<Mesh>> g_primOwners;   // posse: meshes VIVOS
std::vector<std::unique_ptr<Mesh>> g_primGrave;    // deferred free (1 frame)
u32  g_primSwapOk  = 0;   // contadores — stress no CI, diagnóstico do dono
u32  g_primSwapErr = 0;

// ---- F4: física + modo Play ------------------------------------------------
phys::PhysicsSystem g_physics;       // TickGroup::Physics (só avança em Play)

// 0.9.2 — A CENTRAL V.ONI: dispatcher dos scripts (TickGroup::Update; os
// runs automáticos só em Play, os do editor vivem até stop). O hook de
// transição liga às cenas ABAIXO (só depois de g_scenes existir).
VoniSystem g_voni;
// F4.2/B3: sandbox do Play — pose de editor capturada ao ENTRAR, restaurada
// ao SAIR (a simulação é descartada; a física continua a correr só no Play)
// 0.6.8: o MODO (editor↔play) vive em g_editor.playMode (EditorState) — a
// transição completa é testável na suíte; o snapshot continua aqui.
PlaySnapshot        g_playSnap;

// 1.2.29 — O PLAY EM JANELA SOBREPOSTA (o pedido do dono: o jogo corre
// numa janela POR CIMA do editor; o editor por baixo fica PAUSADO; o
// Stop repõe TUDO). O rect é o publicado pela UI Compose (playWindowRect
// pela bridge — o MESMO modelo do buraco do viewport do editor); SEM
// publicação (o harness c33_virtual, a UI C++ clássica, a bridge velha)
// o g_playWindow.valid fica FALSE e o Play é o de ecrã inteiro de sempre
// BYTE A BYTE. g_playAspect é ATÓMICO porque o snapshot da bridge o lê
// na thread do POLL (o molde dos átomos do BootTrace).
struct PlayWindowState {
    bool valid = false;
    f32  x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
PlayWindowState    g_playWindow;
std::atomic<i32>   g_playAspect{0};   // id da tabela playwin (0=auto)

// 1.3.5 (o print do dono 1.3.4: «em Play o jogo via-se COM a grelha à
// volta»): A GRELHA MORRE EM PLAY — o passe 3D do editor nunca entra na
// janela do jogo. A camada é SESSION-ONLY (o MESMO modelo do colliders):
// default OFF; o toggle EXPLÍCITO do chrome da janela de Play liga-a
// (setViewportLayer "playGrid") — a escolha do dono, não um regresso
// calado. O estado clássico (sem overlay) segue o MESMO interruptor (o
// ecrã inteiro é do jogo; a grelha é chrome de EDIÇÃO).
bool g_playGridOn = false;
// 1.3.5 — a PROVA do harness: as DrawStats da grelha do ÚLTIMO frame
// (o MESMO molde do g_st3dLast — a FASE 1.3.5 do c33_virtual afere que
// em Play a grelha desenha 0 e que o toggle explícito a devolve).
DrawStats g_stGridLast{};

// 1.2.30 (R-088 · O PRINT DO DONO 1.2.29): o CONTORNO DE DIAGNÓSTICO da
// janela de Play — um traço fino VERDE-LIMA (theme::PLAY_DIAG) desenhado
// PELA ENGINE no rect publicado (em coords da SUPERFÍCIE, POR CIMA do
// jogo e POR BAIXO do Compose). O dono distingue NO PRINT:
//   · contorno VISÍVEL + interior com o clearColor do jogo → a engine
//     desenhou o rect — se o dono ainda vê azul-escuro é o COMPOSE a
//     tapar (o buraco não é transparente);
//   · contorno INVISÍVEL → o rect NUNCA chegou a C++ (a rota
//     playWindowRect morreu — a bridge/eco);
//   · contorno visível + interior PRETO (sem clear) → o 3D não corre
//     (a cena/câmara — outro diagnóstico, não o layout).
// g_playWindowDiag guarda o rect do ÚLTIMO contorno desenhado (o harness
// FASE 1.2.30 afere o par rect→draw SEM GPU real; o campo drawn volta a
// false a cada frame — o draw é por frame, nunca um estado pendurado).
struct PlayWindowDiagState {
    bool drawn = false;
    f32  x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
PlayWindowDiagState g_playWindowDiag;

// 1.2.31 — OS COLISORES VISÍVEIS: o toggle da camada «colliders» da
// barra do viewport (session na ENGINE — o MESMO modelo session-only
// do grid/gizmos; o DEFAULT ligado e a PERSISTÊNCIA são da UI Compose:
// a pref editor_show_colliders empurra o valor ao LIGAR o overlay e o
// botão grava a escolha). O DRAW é estruturalmente SÓ do editor 3D
// (nunca em Play — o contrato do lightgizmo; «desligado no Play» de
// graça).
bool g_showColliders = true;

// 1.3.0 (AUDITORIA-TPS §0/§1) — OS GLIFOS DE ÍCONES: o altifalante do
// TIC de Som (+ esfera do raio posicional) e o losango pequeno dos TICs
// de campo sem desenho próprio (Vento/Diálogo/Clima; luz NÃO selecionada)
// voltam ao ramo COMPOSE (a perda-tipo da migração: o glifo de áudio só
// corria no caminho clássico e o Som movia-se ÀS CEGAS pelo gizmo). O
// MESMO modelo do g_showColliders: session na ENGINE, default ligado,
// a pref editor_show_icons da UI Compose empurra o valor ao acordar.
bool g_showIcons = true;


// ---- F5-A: projeto .goni + storage -----------------------------------------
// F5.4 (Gestor de Projetos): a raiz é a PASTA ESCOLHIDA pelo utilizador no
// ecrã inicial (SafStorage sobre o URI de árvore SAF com permissão
// persistente — cada projeto na sua pasta, sem All Files Access). Sem
// projeto SAF (lançamento direto/timeout/handshake em baixo) cai no
// FsStorage app-private (getExternalFilesDir — comportamento 0.6.x).
// O I/O de FICHEIROS do utilizador (import/export) continua pelo fluxo
// All Files Access (F5.2) com File API direta — COEXISTE com o SAF.
std::unique_ptr<ProjectStorage> g_storage;
Project    g_project;
bool       g_projectReady = false;   // storage + projeto com cena válida

// ---- F5.2: All Files Access — fluxo de permissão + File API direta ---------
storage::PermFlow g_perm;                  // máquina de estado (GL-free)
std::vector<fileapi::Candidate> g_importCands;  // candidatos de Download/Documents
std::vector<std::string> g_logLines;            // tail do engine.log p/ o viewer
std::vector<std::string> g_logDumps;            // crash-*.dump p/ o viewer

// ---- F5-E: assets de runtime (cache CPU → cache GPU) ------------------------
// Refs relativas ("meshes/x.obj#0", "textures/y.png") → MeshData/RawImage no
// ResourceManager (CPU, 1 parse) → Mesh*/Texture* no GpuAssets (GL, 1 upload).
// TICs que partilham a mesma ref partilham o MESMO objeto de GPU.
ResourceManager g_resources;
GpuAssets       g_gpu;

// fase/terreno T1 — o espelho GPU do terreno vive com os assets de GPU
// ---- fase/terreno T1: O ESPELHO GPU DO TERRENO ------------------------------
// Um Mesh POR CHUNK por TerrainComp (o VAO/VBO/EBO de sempre; o dirty do
// componente decide o re-upload dos VÉRTICES; a distância decide o LOD —
// só os ÍNDICES re-sobem quando o nível MUDA). O espelho é PODADO cada
// sync (a entrada cujo handle já não tem TerrainComp vivo morre — a troca
// de cena/destroy limpa sozinho, sem cova diferida: a poda corre ANTES do
// draw que a usaria).
struct TerrainGpu {
    std::vector<Mesh> meshes;    // um por chunk (chunksX*chunksZ)
    std::vector<u8>   lod;       // o nível CORRENTE por chunk (o re-upload)
    u32 chunksX = 0, chunksZ = 0;
};
std::map<u64, TerrainGpu> g_terrainGpu;   // chave = (generation<<32)|index

// ---- fase/terreno T2 — A ESCULTURA ------------------------------------------
// O MODO vive NA ENGINE (o padrão gizmoMode): a toolbar Compose fala SÓ pela
// bridge (comando "sculptSet" + o objeto "sculpt" no snapshot); o feed é a
// máquina pura do ui/TerrainSculpt.h; o undo é o stack POR RECT com o seq
// partilhado do core/UndoStack (o dispatcher de baixo desfecha o MAIS
// RECENTE dos dois topos — o interleaving honesto com os TICs).
terrain::SculptParams g_sculptParams;   // off de fábrica (a T2 liga na toolbar)
terrain::SculptFeed   g_sculptFeed;
terrain::SculptUndoStack g_sculptUndo;

// o TIC de terreno ESCULPÍVEL deste frame (ferramenta ligada + editor 3D +
// sem overlays + sem Play + seleção com TerrainComp ativo/visível com
// Transform). nullptr = a escultura não age (e o gizmo segue dono do dedo).
static Tic* sculptActiveTic() {
    if (g_sculptParams.tool == terrain::SculptTool::Off ||
        g_editor.playMode || g_editor.uiMode || g_editor.audioMode ||
        editor::anyOverlayOpen(g_editor)) {
        return nullptr;
    }
    Tic* t = g_scene.get(g_editor.selected);
    if (!t || !t->active || !t->visible) {
        return nullptr;
    }
    TerrainComp* tc = t->getComponent<TerrainComp>();
    if (!tc || !tc->active || !t->getComponent<Transform3D>()) {
        return nullptr;
    }
    return t;
}

// o SYNC do espelho de UM TerrainComp (por frame, no draw): cria o que
// falta, sobe os chunks sujos, troca os índices do LOD que mudou. Devolve
// false se nada há para desenhar (sem GL criado).
// a chave canónica do handle no espelho (a MESMA fórmula da bridge:
// generation<<32 | index — o RC4 da 1.2.2)
static inline u64 terrainKey(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}

static bool terrainGpuSync(Handle h, TerrainComp& tc) {
    TerrainGpu& g = g_terrainGpu[terrainKey(h)];
    const u32 count = tc.chunkCount();
    if (g.meshes.size() != count) {
        // a estrutura mudou (criou/redimensionou) — recomeça o espelho
        g.meshes.clear();
        g.lod.assign(count, 0xFF);
        g.chunksX = tc.chunksX;
        g.chunksZ = tc.chunksZ;
        tc.markAllDirty();
        g.meshes.resize(count);
    }
    static std::vector<Vertex> verts;
    static std::vector<u16> idx;
    static std::vector<f32> splat;   // fase/terreno T3 (3 floats/vértice)
    for (u32 cz = 0; cz < tc.chunksZ; ++cz) {
        for (u32 cx = 0; cx < tc.chunksX; ++cx) {
            const u32 c = cz * tc.chunksX + cx;
            Mesh& m = g.meshes[c];
            // fase/terreno T3 — QUER splat? (camadas de textura definidas:
            // o mesh nasce/renasce com o VBO do atributo 5; sem camadas o
            // mesh de sempre — o lit nem lê o loc 5)
            const bool wantSplat = tc.anyLayerTexSet();
            if (m.ok() && m.splat() != wantSplat) {
                m.destroy();   // o contrato do splat mudou — renasce
            }
            if (tc.chunkDirty(c)) {
                // os vértices do chunk (as normais CASAM com o vizinho — a
                // grelha é global) + o índice do nível 0 (o LOD corrige já
                // já se estiver longe)
                if (!terrain::chunkVertices(tc, cx, cz, verts)) {
                    tc.clearChunkDirty(c);
                    continue;   // grelha inválida — o chunk fica INVISÍVEL
                }
                const u32 lvl0 = terrain::lodLevelFor(0.0f, tc.lod1, tc.lod2);
                terrain::chunkIndices(lvl0, idx);
                if (!m.ok()) {
                    if (wantSplat) {
                        // fase/terreno T3: os PESOS por vértice (w1,w2,w3)
                        splat.resize(verts.size() * 3u);
                        for (u32 v = 0; v < verts.size(); ++v) {
                            const u32 gx = cx * TerrainComp::kQuads + v % TerrainComp::kVertsSide;
                            const u32 gz = cz * TerrainComp::kQuads + v / TerrainComp::kVertsSide;
                            splat[v * 3u + 0u] = tc.weightAt(1, gx, gz);
                            splat[v * 3u + 1u] = tc.weightAt(2, gx, gz);
                            splat[v * 3u + 2u] = tc.weightAt(3, gx, gz);
                        }
                        if (!m.createSplat(verts.data(),
                                           static_cast<u32>(verts.size()),
                                           idx.data(),
                                           static_cast<u32>(idx.size()),
                                           splat.data())) {
                            tc.clearChunkDirty(c);
                            continue;
                        }
                    } else if (!m.create(verts.data(),
                                         static_cast<u32>(verts.size()),
                                         idx.data(),
                                         static_cast<u32>(idx.size()))) {
                        tc.clearChunkDirty(c);
                        continue;   // o GL recusou (logado no Mesh) — tenta
                                    // de novo no próximo dirty
                    }
                    g.lod[c] = static_cast<u8>(lvl0);
                } else {
                    m.updateVertices(verts.data(),
                                     static_cast<u32>(verts.size()));
                    m.updateIndices(idx.data(),
                                    static_cast<u32>(idx.size()));
                    if (wantSplat) {
                        // fase/terreno T3: os pesos re-sobem (a pintura só
                        // mexe neles — os vértices ficam como estão)
                        splat.resize(verts.size() * 3u);
                        for (u32 v = 0; v < verts.size(); ++v) {
                            const u32 gx = cx * TerrainComp::kQuads + v % TerrainComp::kVertsSide;
                            const u32 gz = cz * TerrainComp::kQuads + v / TerrainComp::kVertsSide;
                            splat[v * 3u + 0u] = tc.weightAt(1, gx, gz);
                            splat[v * 3u + 1u] = tc.weightAt(2, gx, gz);
                            splat[v * 3u + 2u] = tc.weightAt(3, gx, gz);
                        }
                        m.updateSplat(splat.data(),
                                      static_cast<u32>(verts.size()));
                    }
                    g.lod[c] = static_cast<u8>(lvl0);
                }
                tc.clearChunkDirty(c);
            }
        }
    }
    return !g.meshes.empty();
}

// o DRAW dos chunks de UM TerrainComp (depois do sync; cull por frustum
// por chunk + o LOD pela distância ao AABB). Devolve as stats somadas.
static DrawStats terrainGpuDraw(TerrainComp& tc, TerrainGpu& g,
                                const Mat4& model, const Mat4& vp,
                                const Vec3& camEye) {
    DrawStats st{};
    // a textura do terreno ("" = o tint só — o lit desenha sem sample)
    const Texture* tex = tc.texPath.empty()
                             ? nullptr
                             : g_gpu.texture(tc.texPath);
    f32 planes[6][4];
    BlockMesh::frustumPlanes(vp, planes);
    static std::vector<u16> idx;
    for (u32 cz = 0; cz < tc.chunksZ; ++cz) {
        for (u32 cx = 0; cx < tc.chunksX; ++cx) {
            const u32 c = cz * tc.chunksX + cx;
            Mesh& m = g.meshes[c];
            if (!m.ok()) {
                continue;   // o sync não conseguiu criar (logado)
            }
            // o AABB local do chunk → MUNDO (o cull honesto por chunk)
            f32 mn[3], mx[3];
            terrain::chunkAabb(tc, cx, cz, mn, mx);
            const Vec3 wmn{
                model.m[0] * mn[0] + model.m[4] * mn[1] +
                    model.m[8] * mn[2] + model.m[12],
                model.m[1] * mn[0] + model.m[5] * mn[1] +
                    model.m[9] * mn[2] + model.m[13],
                model.m[2] * mn[0] + model.m[6] * mn[1] +
                    model.m[10] * mn[2] + model.m[14]};
            const Vec3 wmx{
                model.m[0] * mx[0] + model.m[4] * mx[1] +
                    model.m[8] * mx[2] + model.m[12],
                model.m[1] * mx[0] + model.m[5] * mx[1] +
                    model.m[9] * mx[2] + model.m[13],
                model.m[2] * mx[0] + model.m[6] * mx[1] +
                    model.m[10] * mx[2] + model.m[14]};
            if (!BlockMesh::worldAabbVisible(model, wmn, wmx, planes)) {
                continue;   // fora do frustum — nem LOD nem draw
            }
            // o LOD: a distância do OLHO ao ponto MAIS PRÓXIMO do AABB
            const Vec3 clamped{
                camEye.x < wmn.x ? wmn.x
                                 : (camEye.x > wmx.x ? wmx.x : camEye.x),
                camEye.y < wmn.y ? wmn.y
                                 : (camEye.y > wmx.y ? wmx.y : camEye.y),
                camEye.z < wmn.z ? wmn.z
                                 : (camEye.z > wmx.z ? wmx.z : camEye.z)};
            const f32 dx = camEye.x - clamped.x;
            const f32 dy = camEye.y - clamped.y;
            const f32 dz = camEye.z - clamped.z;
            const f32 dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const u32 lvl = terrain::lodLevelFor(dist, tc.lod1, tc.lod2);
            if (g.lod[c] != static_cast<u8>(lvl)) {
                terrain::chunkIndices(lvl, idx);   // SÓ os índices re-sobem
                m.updateIndices(idx.data(),
                                static_cast<u32>(idx.size()));
                g.lod[c] = static_cast<u8>(lvl);
            }
            if (m.splat()) {
                // fase/terreno T3 — o draw com as CAMADAS (o splat; a base
                // no unit 0, as camadas nos 3/4/5 — uma sem textura entra
                // com a base: o peso pinta o albedo de sempre)
                const Texture* lt[3] = {nullptr, nullptr, nullptr};
                for (u32 k = 1; k < TerrainComp::kTexLayers; ++k) {
                    lt[k - 1] = tc.texLayer[k - 1].empty()
                                    ? nullptr
                                    : g_gpu.texture(tc.texLayer[k - 1]);
                }
                st = st + g_renderer.drawMeshSplat(m, model, vp, tex,
                                                    lt[0], lt[1], lt[2],
                                                    tc.tint);
            } else {
                st = st + g_renderer.drawMesh(m, model, vp, tex, tc.tint,
                                              nullptr, 0);
            }
        }
    }
    return st;
}

// F5.1-A: compressão + cache de texturas (o HardwareCompressor decide
// ASTC vs ETC2 conforme a extensão detectada no boot; o cache em disco
// evita re-comprimir o mesmo PNG entre arranques)
HardwareCompressor g_hwCompressor;
std::unique_ptr<TextureCache>    g_texCache;
std::unique_ptr<TexturePipeline> g_pipeline;

// F5-E: catálogo de assets p/ os seletores do Inspector (refresh ao abrir)
editor::AssetCatalog g_catalog;
int                  g_prevAssetMenu = 0;

char g_selectedName[40] = "";   // nome do TIC p/ o ficheiro de export

// 0.8.10 — SETTING "largar a fonte": false = source/<nome> é REMOVIDO
// depois do import converter com sucesso (o projeto fica só com assets/).
// Persistido por projeto em settings.goni ("keepSource=0/1").
// 0.8.11: + "audioMaster=<0..1>" (o volume geral — as DEFINIÇÕES vivem
// junto do áudio, mais abaixo, porque lêem o misturador global)
// 0.10-M (EXT): + "expandNodes=0/1" — o import EXPANDIDO (BACKLOG
// 0.10-M-ext feito): false (default) = o FUNDIDO de sempre por
// performance mobile; true = um TIC por nó com mesh (peças editáveis)
// 0.10-M (PASSO 5A): + "texPerfil=0/1/2" — o PERFIL de texturas do projeto
// (0=Qualidade sem redução [default] · 1=Equilibrado · 2=Mobile; a tabela
// vive em TexturePolicy; override por asset em textures/overrides.goni —
// o override VENCE o perfil)
bool g_keepSource = true;
bool g_expandNodes = false;
TexPerfil g_texPerfil = TexPerfil::Qualidade;
void loadProjectSettings();   // definido após o bloco de áudio (usa o mixer)
void saveProjectSettings();

// 0.6.8: estado do gesto de orbit ENTRE frames — extraído para editor::
// (OrbitState puro, afervel no CI; a lógica vive em EditorUi.cpp)
editor::OrbitState g_orbit;

void handleTouch(TouchAction action, f32 x, f32 y, i32 pid) {
    // Compose sends stable, dense slots while a pointer is down; never alias
    // out-of-range IDs onto the last active pointer.
    if (pid < 0 || pid >= static_cast<i32>(kMaxPointerSlots)) return;
    const u32 slot = static_cast<u32>(pid);
    auto& sample = g_receivedViewportTouch[slot][static_cast<u32>(action)];
    sample.x = x;
    sample.y = y;
    sample.pending = true;
    if (!bridge::composeOverlayActive()) return;
    if (!g_editor.playMode && !g_editor.uiMode) {
        g_viewportTouches.enqueue(action, slot, x, y);
        return;
    }
    // The Dialog stays up in Play. Preserve its legacy route into the
    // gameplay/2D input; only write slots owned by the bridge.
    // 1.2.29 — A JANELA DE PLAY: o toque nasce em coords da SUPERFÍCIE e
    // a UI de jogo hit-testa no espaço LOCAL da janela (o ScopedScreen
    // desenha lá) — a conversão é AQUI, no ÚNICO ponto de entrada. Um
    // toque FORA da janela não é do jogo (o chrome Compose — Stop/Pausa
    // — fica com ele; nunca chega a injectar).
    if (g_editor.playMode && g_playWindow.valid) {
        f32 lx = 0.0f, ly = 0.0f;
        if (!playwin::toLocal(g_playWindow.x, g_playWindow.y,
                              g_playWindow.w, g_playWindow.h,
                              x, y, lx, ly)) {
            return;
        }
        x = lx;
        y = ly;
    }
    if (action == TouchAction::Down) {
        if (!g_input.down(slot)) g_input.injectDown(slot, x, y);
    } else if (g_input.isInjected(slot)) {
        if (action == TouchAction::Cancel) {
            g_input.injectCancel(slot);
        } else {
            g_input.injectMove(slot, x, y);
            if (action == TouchAction::Up) g_input.injectUp(slot);
        }
    }
}

// ---- 0.6.9: gizmos de transformação ------------------------------------------
// Só no TIC selecionado, SÓ EM EDITOR (nunca em PLAY). O hit-test 3D corre
// ANTES do orbit (o slot que apanha o gizmo NÃO orbita); o drag escreve no
// Transform3D com âncoras (pose final = âncora + delta) e updateWorld().
// 0.7.9 — GRAB-LOCK: o press edge captura o ALVO + o RAIO (base da câmara
// no grab) + o PLANO FIXO (⟂ à câmara no grab, pela pos do TIC NO ARRANQUE)
// + as âncoras todas (hit no plano, ângulo, distância). Durante o move NÃO
// há hit-test: o delta do dedo é projetado no plano FIXO — o gizmo move-se
// com o objeto mas o drag nunca depende do dedo estar sobre ele (fim da
// oscilação/"fuga" do C33). Touch up liberta o lock.
editor::toolbar::GizmoModeState g_gizmoMode;   // 0.7.6: vive na Toolbar

// 0.9.0 — UNDO/REDO (scope funcional: "stack de operações ligada à stack
// da viewport"): snapshot por operação; o drag do gizmo empurra no FIM
// (press captura before, release empurra with after); picks/criar/apagar/
// renomear idem. ÁREA DE TRANSFERÊNCIA (copy/paste): snapshot do TIC.
editor::UndoStack g_undo;
editor::TicSnap   g_clipSnap;
bool              g_clipValid = false;
editor::TicSnap   g_gizmoBefore;   // captura no ARM do grab
bool              g_gizmoBeforeValid = false;
f32               g_snapValue = 0.5f;   // 0.9.0: o valor do chip [snap: N]

// fase/terreno T2 — O DESFACHER UNIFICADO (os botões da toolbar C++ e os
// da bridge chamam AQUI): o MAIS RECENTE entre o topo do UndoStack dos TICs
// e o do SculptUndoStack (o seq partilhado decide — o interleaving honesto)
static Handle editorUndoAny() {
    const u64 ticSeq = g_undo.canUndo()
                          ? g_undo.ops[g_undo.cursor - 1].seq
                          : 0;
    if (g_sculptUndo.canUndo() &&
        (!g_undo.canUndo() || g_sculptUndo.topUndoSeq() > ticSeq)) {
        return g_sculptUndo.undo(g_scene);
    }
    return g_undo.undo(g_scene);
}
static Handle editorRedoAny() {
    const u64 ticSeq = g_undo.canRedo()
                          ? g_undo.ops[g_undo.cursor].seq
                          : 0;
    if (g_sculptUndo.canRedo() &&
        (!g_undo.canRedo() || g_sculptUndo.topRedoSeq() > ticSeq)) {
        return g_sculptUndo.redo(g_scene);
    }
    return g_undo.redo(g_scene);
}

// 0.9.0 (spec E/G) — PAINEL DE BAIXO: tabs Ficheiros/Consola/Animação +
// drawer (240 default, pega 160..400) + estado PERSISTENTE (layout.json)
editor::bottom::BottomState g_bottom;

// 0.9.0 (spec I) — modo IMERSIVO (JNI: window flags) + mic concedido;
// PERSISTEM (layout.json / runtime check)
bool g_immersive = false;
bool g_micGranted = false;
std::string g_lastLayoutSaved;   // o layout.json da última escrita
// altura do drawer ABERTO neste frame (0 = fechado) — todos os rects do
// viewport central/painéis passam por AQUI (safe::centerRect com drawerH)
// P-08 (0.9.6.12 · GRUPO J1 · R-022): a FONTE ÚNICA da altura efetiva —
// o MESMO safe::effectiveDrawerH que o bottom::layout usa para DESENHAR o
// drawer. Antes este getter lia o drawer CRU e o draw tapava: no device
// (drawer 240 persistido, viewport 208dp) o viewRect colapsava a ZERO e a
// transform toolbar desenhou-se 56dp POR CIMA da top bar (defeitos 1+2).
static f32 currentDrawerH() {
    if (g_bottom.bottomTab <= 0) {
        return 0.0f;
    }
    const safe::Insets in = g_ui.safeArea();
    // FASE UI F: o cap da tab (a Animação abre a ~40% — kDrawerMaxPctAnim;
    // as outras ficam nos 35%) e o PISO (a Animação cresce até caber a
    // timeline kTimelineH + a pega + a fila de tabs)
    const f32 maxPct = g_bottom.bottomTab == 4 ? safe::kDrawerMaxPctAnim
                                               : safe::kDrawerMaxPct;
    const f32 minHp = g_bottom.bottomTab == 4
                          ? theme::dp(timeline::kTimelineH +
                                      editor::bottom::kDrawerHandleH +
                                      editor::bottom::kTabRowH)
                          : 0.0f;
    return safe::effectiveDrawerH(
        g_bottom.drawerH,
        safe::viewportRect(g_ui.screenWidth(), g_ui.screenHeight(), in).h,
        g_ui.screenHeight() - in.top - in.bottom, maxPct, minHp);
}

void showToast(const char* msg);   // fwd (definido abaixo)
// 0.9.0 (spec G) — LAYOUT PERSISTENTE: layout.json na raiz do projeto
// (bottom/drawer/inspector/secções colapsadas).
//
// FASE 9 (G1-5 — o log mostrava 4 writes em ~40 s): a versão antiga chamava
// saveLayoutNow() a CADA FRAME — cada passo de 8dp do drag do painel de
// baixo gravava UM ficheiro. AGORA: DEBOUNCE — grava 1,5 s após a ÚLTIMA
// alteração (o timer RECOMEÇA a cada mudança — o drag inteiro = 1 write),
// e na saída para segundo plano (flush imediato). NÃO grava se o conteúdo
// não mudou. UMA linha de log: "layout guardado (motivo)".
static f32 g_layoutSaveTimer = 0.0f;         // >0 = pendente (contagem 1,5 s)
static char g_layoutSaveReason[48] = {0};
// sombra do estado (para o MOTIVO da linha de log — qual campo mudou)
static int g_layoutShadowTab = -1;
static int g_layoutShadowDrawer = -1;
static int g_layoutShadowInsp = -1;
static u32 g_layoutShadowCollapsed = 0xFFFFFFFFu;
// P2-bis: a sombra do PIN do inspector (o toggle do trilho/seta grava)
static int g_layoutShadowPinned = -1;
// GRUPO D: sombra das larguras dos divisores (hierW/inspW — px)
static int g_layoutShadowHierW = -1;
static int g_layoutShadowInspW = -1;

static void saveLayoutNow(const char* reason) {
    if (!g_storage) {
        return;
    }
    const std::string data = editor::bottom::serializeLayout(
        g_bottom, g_editor.showInspector,
        g_editor.inspCollapsed | (g_editor.settingsCollapsed << 8),
        g_editor.hierW, g_editor.inspW, g_editor.inspPinned,
        g_editor.hierCollapsed);   // 0.11-H: a lista das TICs recolhidas
    if (data == g_lastLayoutSaved) {
        return;   // nada mudou — NÃO grava (a regra de sempre)
    }
    g_lastLayoutSaved = data;
    g_storage->writeText("layout.json", data);
    elog::info("layout guardado (%s)",
               (reason && *reason) ? reason : "alteração");
}

// (re)agenda o save — cada alteração RECOMEÇA os 1,5 s (coalesce)
static void scheduleLayoutSave(const char* reason) {
    std::snprintf(g_layoutSaveReason, sizeof(g_layoutSaveReason), "%s",
                  reason ? reason : "");
    g_layoutSaveTimer = 1.5f;
}

// o TICK por frame: deteta a mudança (contra a SOMBRA — o último estado
// VISTO, não o último escrito: com uma mudança pendente o timer conta SEM
// parar), agenda com o MOTIVO do campo que mexeu e dispara o write quando
// o debounce vence (o write em si só corre se o conteúdo diferir do disco)
static void layoutSaveTick(f32 dt) {
    if (!g_storage) {
        return;
    }
    // 0.11-H (FASE 1): o draw da hierarquia ARMA o dirty no toggle do
    // chevron — o save entra no MESMO debounce do layout (G1-5)
    if (g_editor.hierCollapsedDirty) {
        g_editor.hierCollapsedDirty = false;
        scheduleLayoutSave("árvore recolhida/expandida");
    }
    const int tab = g_bottom.bottomTab;
    const int drawer = static_cast<int>(g_bottom.drawerH);
    const int insp = g_editor.showInspector ? 1 : 0;
    const int pinned = g_editor.inspPinned ? 1 : 0;   // P2-bis
    const u32 collapsed = g_editor.inspCollapsed |
                          (g_editor.settingsCollapsed << 8);
    // GRUPO D: as larguras EFETIVAS (a gangorra pode arredondar — a sombra
    // acompanha o que o dono VÊ, não o que o estado cru diz)
    const safe::PanelBudget pb = editor::resolveEditorPanels(
        g_editor, g_ui.contentWidthPx());
    const int hierW = static_cast<int>(pb.hier);
    const int inspW = static_cast<int>(pb.insp);
    const bool seen = tab == g_layoutShadowTab &&
                      drawer == g_layoutShadowDrawer &&
                      insp == g_layoutShadowInsp &&
                      pinned == g_layoutShadowPinned &&
                      collapsed == g_layoutShadowCollapsed &&
                      hierW == g_layoutShadowHierW &&
                      inspW == g_layoutShadowInspW;
    if (!seen) {
        // o MOTIVO: qual campo mudou desde o último VISTO
        const char* why = "alteração";
        if (tab != g_layoutShadowTab || drawer != g_layoutShadowDrawer) {
            why = "painel de baixo";
        } else if (insp != g_layoutShadowInsp) {
            why = "inspector";
        } else if (pinned != g_layoutShadowPinned) {
            why = "pin do inspector";
        } else if (hierW != g_layoutShadowHierW ||
                   inspW != g_layoutShadowInspW) {
            why = "divisores dos painéis";
        } else {
            why = "secções recolhidas";
        }
        scheduleLayoutSave(why);
        g_layoutShadowTab = tab;
        g_layoutShadowDrawer = drawer;
        g_layoutShadowInsp = insp;
        g_layoutShadowPinned = pinned;
        g_layoutShadowCollapsed = collapsed;
        g_layoutShadowHierW = hierW;
        g_layoutShadowInspW = inspW;
    }
    if (g_layoutSaveTimer > 0.0f) {
        g_layoutSaveTimer -= dt;
        if (g_layoutSaveTimer <= 0.0f) {
            g_layoutSaveTimer = 0.0f;
            saveLayoutNow(g_layoutSaveReason);
        }
    }
}

// 0.9.0 (spec I/G) — carregar o layout no OPEN (defaults se ilegível)
static void loadLayoutNow() {
    g_lastLayoutSaved.clear();
    if (g_storage) {
        std::string text;
        if (g_storage->readText("layout.json", text)) {
            bool insp = true;
            bool pin = false;   // P2-bis
            u32 collapsed = 0;
            if (editor::bottom::parseLayout(text, g_bottom, insp, collapsed,
                                             &g_editor.hierW,
                                             &g_editor.inspW, &pin,
                                             &g_editor.hierCollapsed)) {
                g_editor.showInspector = insp;
                g_editor.inspPinned = pin;
                g_editor.inspCollapsed = collapsed & 0xFFu;
                g_editor.settingsCollapsed = (collapsed >> 8) & 0x3Fu;
                g_lastLayoutSaved = text;
                // FASE 9 (G1-5): a SOMBRA acompanha o estado carregado —
                // sem isto o arranque agendava um write espúrio (a sombra
                // nascia vazia e o 1º tick "via" mudança)
                g_layoutShadowTab = g_bottom.bottomTab;
                g_layoutShadowDrawer = static_cast<int>(g_bottom.drawerH);
                g_layoutShadowInsp = g_editor.showInspector ? 1 : 0;
                g_layoutShadowPinned = g_editor.inspPinned ? 1 : 0;
                g_layoutShadowCollapsed = g_editor.inspCollapsed |
                                          (g_editor.settingsCollapsed << 8);
                // GRUPO D: a sombra das larguras (a RESOLUÇÃO efetiva — o
                // clamp da gangorra conta; se o ecrã mudou desde o save, o
                // re-clamp silencioso não agenda write espúrio)
                const safe::PanelBudget pb = editor::resolveEditorPanels(
                    g_editor, g_ui.contentWidthPx());
                g_layoutShadowHierW = static_cast<int>(pb.hier);
                g_layoutShadowInspW = static_cast<int>(pb.insp);
                LOGI("layout: carregado (tab=%d drawer=%d insp=%d pin=%d "
                     "hierW=%d inspW=%d)",
                     g_bottom.bottomTab, static_cast<int>(g_bottom.drawerH),
                     g_editor.showInspector ? 1 : 0,
                     g_editor.inspPinned ? 1 : 0, g_layoutShadowHierW,
                     g_layoutShadowInspW);
            } else {
                LOGI("layout: ilegivel — defaults");
            }
        }
    }
}

// 0.9.0 (spec I) — IMERSIVO: esconde as barras do sistema (JNI pela
// VvActivity; sem ponte = no-op logado — o editor segue)
static void applyImmersiveMode() {
    if (storage::jniSetImmersive(g_immersive)) {
        elog::info("ui: imersivo aplicado (%s)", g_immersive ? "on" : "off");
    } else {
        elog::warn("ui: imersivo sem ponte JNI — ignorado");
    }
}

// o viewer de logs de sempre usa g_logDumps — refresh da lista
static void refreshLogDumps() {
    g_logDumps.clear();
    elog::listDumps(g_logDumps);
}

// encaminhamentos das ações de Settings (os corpos existem)
void audioProbeRun();   // definido abaixo (o probe de áudio da 0.8.11)
static void runAudioProbe() { audioProbeRun(); }
static void reconvertAllAssets() {
    // o MESMO caminho do "reconverter assets" de sempre: cada ficheiro de
    // source/ volta pelo reconvertFile (0.8.10 — a fonte é a cópia própria)
    int converted = 0, failed = 0;
    std::vector<std::string> sources;
    g_storage->listDir("source", sources);
    for (const std::string& rel : sources) {
        convert::Output out;
        convert::Stats stats;
        std::string err;
        // 0.10-M (EXT): a reconversão honra o setting «expandir em sub-TICs» —
        // quem importou fundido re-converte fundido; quem mudou o
        // setting, re-converte no modo novo (o log do import diz qual)
        if (convert::reconvertFile("source/" + rel, *g_storage, nullptr, out,
                                   stats, err, nullptr, nullptr,
                                   g_expandNodes)) {
            ++converted;
        } else {
            ++failed;
            elog::error("import: reconverter %s FALHOU — %s", rel.c_str(),
                        err.c_str());
        }
    }
    char msg[80];
    std::snprintf(msg, sizeof(msg), "reconvertido: %d (%d falhas)", converted,
                  failed);
    showToast(msg);
}

// empurra UMA operação (antes/depois) — helper de 1 linha por call-site
static void pushUndo(editor::TicSnap before, const Tic* tic) {
    if (!tic) {
        return;
    }
    g_undo.push(before, editor::snapTic(g_scene, tic->handle), tic->handle);
}

// 0.9.0 — CRIAÇÃO com undo (a op CREATE: before vazio + after = o TIC novo;
// o undo re-cria pelo snapshot — mesmo após o delete da cena)
static Handle createTicUndoable(PresetKind kind) {
    // 1.2.4.3 — o GUARD do WorldEnvironment (o pedido do dono: «impede um
    // segundo, ou mostra aviso claro»): é um SINGLETON LÓGICO da cena (o
    // 1.º Environment ativo manda — Presets.cpp). A defesa em profundidade:
    // o CATÁLOGO marca a linha com o motivo (a UI desativa) E a engine
    // RECUSA aqui (o comando às escuras nunca cria o segundo). O elog é a
    // linha E/ que a consola da UI mostra — nunca silêncio.
    if (kind == PresetKind::WorldEnvironment &&
        g_scene.components().environments().size() > 0) {
        elog::error("createTic: WorldEnvironment recusado — já existe um na "
                    "cena (o 1.º ativo manda); remova-o primeiro");
        return Handle::invalid();
    }
    editor::TicSnap empty;
    // 1.2.20 (Bloco A · o print do dono: «Água, Vegetação e NPC aparecem
    // na Hierarquia, draws 0, nada se vê»): o TIC NASCE À FRENTE DA
    // CÂMARA — o XZ do ALVO da órbita (o sítio para onde o dono olha; a
    // origem de sempre só quando a câmara nunca mexeu), assente no chão
    // do preset; o snap da barra alinha à grelha quando ligado (0 = livre).
    Vec3 birthPos = g_camera.target;
    if (g_snapValue > 0.0f) {
        birthPos.x = std::round(birthPos.x / g_snapValue) * g_snapValue;
        birthPos.z = std::round(birthPos.z / g_snapValue) * g_snapValue;
    }
    const Handle h = createTicFromPreset(g_scene, kind, &g_cubeMesh,
                                         g_renderer.litMaterial(),
                                         &birthPos);
    if (h.valid()) {
        g_undo.push(empty, editor::snapTic(g_scene, h), h);
    }
    return h;
}
gizmo::GizmoState       g_gizmo;
gizmo::Grab             g_grab;   // 0.7.9: o lock do drag em curso

// 0.7.7 — drag dos HANDLES do frustum da câmara: 1..4 = canto do far
// (fovY). 0.9.6.19 (D17-c): o handle do CENTRO/far MORREU (o far edita-se
// no Inspector) e os handles correm DEPOIS do gizmo (a ordem do dono:
// gizmo de mover > handles de canto > frustum intocável). Âncoras: pose
// final = âncora + delta. 0.7.9 — o CENTRO projetado é capturado NO GRAB
// — a orbit pode mexer com outro dedo que o delta do handle não salta.
struct CamHandleDrag {
    bool active = false;
    u32  slot = 0;
    int  handle = 0;          // 1..4 = canto i-1 (o 5/centro morreu no D17)
    f32  anchorFov = 0.0f;
    f32  anchorDist = 0.0f;   // |dedo − olho projetado| no arranque (fov)
    f32  anchorOx = 0.0f;     // centro projetado (olho) NO GRAB (fov)
    f32  anchorOy = 0.0f;
} g_camHandle;
// âncoras do gizmo ESCALAR numa câmara (o fator escala fov/orthoSize —
// nunca o transform, que não tem significado numa câmara)
f32 g_camScaleFov = 0.0f;
f32 g_camScaleOrtho = 0.0f;

// direção do mundo de um eixo/plano do gizmo (main-side)
Vec3 axisDirLocal(gizmo::Axis a) {
    switch (a) {
        case gizmo::Axis::X: return {1.0f, 0.0f, 0.0f};
        case gizmo::Axis::Y: return {0.0f, 1.0f, 0.0f};
        case gizmo::Axis::Z: return {0.0f, 0.0f, 1.0f};
        default:             return {0.0f, 0.0f, 0.0f};
    }
}

// 0.12-V — A GEOMETRIA ÚNICA DO GIZMO (o hit-test e o desenho partilham):
// a ORIGEM é a TRANSLAÇÃO do world (o MESMO sítio onde o mesh desenha —
// o pass 3D consome tr->world; o gizmo em tr->pos ficava no local-as-world
// dos TICs com pai) e o COMPRIMENTO é tamanho de ecrã constante pela
// fórmula do dono — distância DO OLHO ATÉ AO GIZMO · tan(fov/2) · k
// (kScreenLen; nunca g_camera.dist da órbita nem a escala do objeto).
Vec3 gizmoAnchor(const Transform3D& tr, f32 tanHalfFov, f32& lenOut) {
    const Vec3 pos{tr.world.m[12], tr.world.m[13], tr.world.m[14]};
    const Vec3 delta = g_camera.eye() - pos;
    lenOut = gizmo::gizmoLength(length(delta), tanHalfFov);
    return pos;
}

void applyGizmoDrag(const gizmo::Grab& grab, const gizmo::ViewBasis& basis,
                    f32 sw, f32 sh, f32 px, f32 py);

// aplica o drag do handle de CANTO do frustum (0.7.9: o centro do raio é
// o do GRAB — nunca re-ancora na geometria atual). D17: só os cantos
// (fov); o far edita-se no Inspector.
void applyCamHandleDrag(const Mat4& vp, const gizmo::ViewBasis& basis,
                        f32 sw, f32 sh, f32 px, f32 py) {
    (void)vp;
    (void)basis;   // o drag usa o LOCK do grab, não a base atual
    (void)sw;
    (void)sh;
    Tic* t = g_scene.get(g_editor.selected);
    if (!t) {
        return;
    }
    CameraComp* cc = t->getComponent<CameraComp>();
    if (!cc) {
        return;
    }
    // CANTO do far: fator radial do dedo em torno do olho projetado —
    // o CENTRO é o do GRAB (nunca o projetado atual)
    const f32 d = std::sqrt((px - g_camHandle.anchorOx) *
                                (px - g_camHandle.anchorOx) +
                            (py - g_camHandle.anchorOy) *
                                (py - g_camHandle.anchorOy));
    cc->fovY = camgizmo::dragFov(g_camHandle.anchorFov,
                                 g_camHandle.anchorDist, d,
                                 g_gizmoMode.snap);
}

// GRUPO D: o feed do gizmo recebe o RECT da viewport (hierarquia|
// viewport|inspector — larguras dos divisores): TODA a matemática do
// gizmo/handles corre RETO-LOCAL (px−view.x, py−view.y; NDC→view.w×view.h)
// — coerente com a projeção de aspect DO RECT e com o draw (que soma a
// origem de volta). O gate do press usa as coords de ECRÃ (o dedo é do
// mundo; o rect é que é o mapa).
u32 feedGizmo(const Mat4& vp, const Vec3& origin, f32 len,
              const UiRect& view, const gizmo::ViewBasis& basis,
              const InputState& input) {
    const f32 mw = view.w;
    const f32 mh = view.h;
    if (!gizmo::visible(g_editor.playMode, true)) {
        g_gizmo.active = gizmo::Axis::None;
        g_gizmo.hovered = gizmo::Axis::None;
        g_gizmo.dragSlot = -1;
        g_grab = gizmo::Grab{};   // 0.7.9: sem gizmo não há lock
        g_camHandle.active = false;
        return 0;
    }
    // 0.7.7 — drag de HANDLE do frustum em curso: segue o MESMO slot
    if (g_camHandle.active) {
        const u32 slot = g_camHandle.slot;
        if (input.down(slot) && !input.pressed(slot)) {
            f32 px, py;
            input.pos(slot, px, py);
            applyCamHandleDrag(vp, basis, mw, mh, px - view.x, py - view.y);
            return 1u << slot;
        }
        g_camHandle.active = false;   // dedo levantado — lock libertado
    }
    // 0.7.9 — drag em curso (GRAB-LOCK): segue o MESMO slot SEM hit-test;
    // o delta do dedo é projetado no plano FIXO do grab (o gizmo move-se
    // com o objeto — o drag não depende do dedo estar sobre ele)
    if (g_grab.valid()) {
        const u32 slot = static_cast<u32>(g_grab.slot);
        if (input.down(slot) && !input.pressed(slot)) {
            f32 px, py;
            input.pos(slot, px, py);
            applyGizmoDrag(g_grab, basis, mw, mh, px - view.x, py - view.y);
            return 1u << slot;
        }
        // touch up — o lock é LIBERTADO (o próximo press volta ao hit-test)
        // 0.9.0 — UNDO: o drag ACABOU → empurra a operação (no-op não entra)
        if (g_gizmoBeforeValid) {
            if (const Tic* t = g_scene.get(g_editor.selected)) {
                g_undo.push(g_gizmoBefore, editor::snapTic(g_scene, t->handle),
                            t->handle);
            }
            g_gizmoBeforeValid = false;
        }
        g_grab = gizmo::Grab{};
        g_gizmo.active = gizmo::Axis::None;
        g_gizmo.dragSlot = -1;
        g_gizmo.hovered = gizmo::Axis::None;
    }
    // press edge → GRAB (hit-test com alvo GENEROSO, âncoras capturadas;
    // só se o gesto nasce no viewport central — em coords de ECRÃ)
    for (u32 slot = 0; slot < kMaxPointerSlots; ++slot) {
        if (!input.pressed(slot)) {
            continue;
        }
        f32 px, py;
        input.pos(slot, px, py);
        if (px < view.x || px >= view.x + view.w || py < view.y ||
            py >= view.y + view.h) {
            continue;   // nasceu fora do viewport (painéis/toolbar)
        }
        // GRUPO D: daqui para dentro é RETO-LOCAL
        const f32 lx = px - view.x;
        const f32 ly = py - view.y;
        // 0.9.6.19 (D17-e) — A ORDEM DO DONO: GIZMO DE MOVER > HANDLES DE
        // CANTO > frustum (intocável). O gizmo corre PRIMEIRO no press
        // edge: com a câmara selecionada, um drag que começa no gizmo (no
        // glifo) MOVE a câmara — nunca é capturado por um handle.
        // 0.7.9 — GRAB-LOCK: captura alvo (raio generoso kGrabPx) + raio +
        // plano FIXO + âncoras — tudo medido NO ARRANQUE
        const gizmo::Grab grab =
            gizmo::beginGrab(g_gizmo.mode, vp, origin, len, mw, mh, lx, ly,
                             static_cast<i32>(slot), basis);
        if (grab.valid()) {
            g_grab = grab;
            g_gizmo.active = grab.target;
            g_gizmo.hovered = grab.target;
            g_gizmo.dragSlot = static_cast<i32>(slot);
            // 0.9.0 — UNDO: captura o BEFORE no ARM (o release empurra a op)
            g_gizmoBefore = editor::snapTic(g_scene, g_editor.selected);
            g_gizmoBeforeValid = g_scene.get(g_editor.selected) != nullptr;
            if (const Tic* tc = g_scene.get(g_editor.selected)) {
                if (const Transform3D* trc =
                        tc->getComponent<Transform3D>()) {
                    // 0.12-V — a âncora do MOVER é a TRANSLAÇÃO do world (o
                    // drag corre no mundo; sem pai, world == local — byte a
                    // byte). Rotate/Scale continuam com as âncoras LOCAIS.
                    g_gizmo.anchorPos = Vec3{trc->world.m[12],
                                             trc->world.m[13],
                                             trc->world.m[14]};
                    g_gizmo.anchorRot = trc->rot;
                    g_gizmo.anchorScale = trc->scale;
                    // 0.7.7 — o ESCALAR numa câmara escala o FRUSTUM (fov/
                    // orthoSize), não o transform: âncoras dos parâmetros
                    if (const CameraComp* ccc =
                            tc->getComponent<CameraComp>()) {
                        if (g_gizmo.mode == gizmo::Mode::Scale) {
                            g_camScaleFov = ccc->fovY;
                            g_camScaleOrtho = ccc->orthoSize;
                        }
                    }
                }
            }
            applyGizmoDrag(g_grab, basis, mw, mh, lx, ly);
            return 1u << slot;
        }
        // 0.7.7 — HANDLES DE CANTO (SÓ depois do gizmo — D17-e): com uma
        // CÂMARA selecionada, um toque perto de um canto do far é DELE
        Tic* t = g_scene.get(g_editor.selected);
        if (t) {
            const CameraComp* cc = t->getComponent<CameraComp>();
            const Transform3D* tr = t->getComponent<Transform3D>();
            if (cc && tr) {
                // o ASPECTO do frustum é o do JOGO (o ecrã todo — em Play
                // a câmara renderiza a superfície); o cap é o PREVIEW do
                // D20 (0.9.6.19b): clamp(12%·dist(olho→câmara), 48..120dp)
                // — o MESMO do draw (os handles vivem nos cantos DELE)
                // D20: o MESMO cone canónico do draw (aspect 1) — os
                // handles vivem nos cantos DESENHADOS
                const camgizmo::Frustum f = camgizmo::computeFrustum(
                    *tr, *cc, 1.0f,
                    camgizmo::previewCapWorld(vp, mw, mh, g_camera.eye(),
                                              tr->pos));
                const int h = camgizmo::pickHandle(vp, mw, mh, f, lx, ly);
                if (h != 0) {
                    g_camHandle.active = true;
                    g_camHandle.slot = slot;
                    g_camHandle.handle = h;
                    g_camHandle.anchorFov = cc->fovY;
                    f32 ox = 0.0f, oy = 0.0f;
                    if (gizmo::projectPoint(vp, tr->pos, mw, mh, ox, oy)) {
                        g_camHandle.anchorOx = ox;
                        g_camHandle.anchorOy = oy;
                        g_camHandle.anchorDist =
                            std::sqrt((lx - ox) * (lx - ox) +
                                      (ly - oy) * (ly - oy));
                    } else {
                        g_camHandle.anchorOx = lx;
                        g_camHandle.anchorOy = ly;
                        g_camHandle.anchorDist = 0.0f;
                    }
                    applyCamHandleDrag(vp, basis, mw, mh, lx, ly);
                    return 1u << slot;
                }
            }
        }
    }
    // hover (sem press): destaque do alvo sob o dedo (feedback visual —
    // raio FINO, o alvo generoso é só do grab)
    for (u32 slot = 0; slot < kMaxPointerSlots; ++slot) {
        if (input.down(slot)) {
            f32 px, py;
            input.pos(slot, px, py);
            g_gizmo.hovered = gizmo::pickAxis(g_gizmo.mode, vp, origin, len,
                                               mw, mh, px - view.x,
                                               py - view.y);
            break;
        }
    }
    return 0;
}

// aplica o drag do gizmo ao Transform3D do TIC selecionado (âncoras).
// 0.7.9 — GRAB-LOCK: os hits de move/escalar-eixo vêm do PLANO FIXO do
// grab (grabHit — raio da base do GRAB contra o plano pela pos de ARRANQUE);
// rotate/escalar-uniforme medem contra o CENTRO projetado do GRAB. Nada
// aqui re-ancora na pos ATUAL do gizmo (a causa da oscilação/fuga).
void applyGizmoDrag(const gizmo::Grab& grab, const gizmo::ViewBasis& basis,
                    f32 sw, f32 sh, f32 px, f32 py) {
    Tic* t = g_scene.get(g_editor.selected);
    if (!t || !grab.valid()) {
        return;
    }
    Transform3D* tr = t->getComponent<Transform3D>();
    if (!tr) {
        return;
    }
    // 0.7.7 — CÂMARA: o ESCALAR ajusta fovY/orthoSize (o frustum escala;
    // a escala do transform NÃO tem significado numa câmara — fica intacta).
    // mover/rodar seguem o caminho normal do Transform3D (abaixo).
    // 0.7.9: o fator é medido contra o CENTRO do GRAB (nunca o atual).
    const bool snapCam = g_gizmoMode.snap;   // (antes do uso — o resto da
                                             // função declara o seu depois)
    if (g_gizmo.mode == gizmo::Mode::Scale) {
        if (CameraComp* cc = t->getComponent<CameraComp>()) {
            const f32 d = std::sqrt((px - grab.anchorOx) *
                                        (px - grab.anchorOx) +
                                    (py - grab.anchorOy) *
                                        (py - grab.anchorOy));
            const bool ortho =
                cc->projection == CameraComp::Projection::Orthographic;
            const f32 v = camgizmo::dragScaleToFov(
                g_camScaleFov, g_camScaleOrtho, ortho, grab.anchorDist, d,
                snapCam);
            if (ortho) {
                cc->orthoSize = v;
            } else {
                cc->fovY = v;
            }
            return;   // NUNCA escreve no transform da câmara
        }
    }
    const gizmo::Axis a = grab.target;
    const bool snap = g_gizmoMode.snap;
    // 0.12-V — O PAI do TIC selecionado: o drag corre NO MUNDO (o dedo vê
    // o mundo); o Transform3D guarda o TRS LOCAL. O pai é resolvido UMA vez
    // por frame de drag (evento — nunca no caminho quente do render).
    const Transform3D* parentTr =
        TransformSystem::parentTransformOf(g_scene, t->parent);

    if (g_gizmo.mode == gizmo::Mode::Move) {
        // 0.7.9 — hit AGORA no plano FIXO do grab (o raio é o do grab):
        // o delta é estável mesmo com a câmara a orbitar noutro dedo
        bool ok1 = false;
        const Vec3 h0 = grab.anchorHit;
        const Vec3 h1 = gizmo::grabHit(grab, px, py, sw, sh, ok1);
        if (!ok1) {
            return;
        }
        // 0.12-V — o alvo do drag é NO MUNDO (a âncora é a TRANSLAÇÃO do
        // world capturada no grab); sem pai, mundo == local (byte a byte).
        Vec3 worldTarget{0.0f, 0.0f, 0.0f};
        if (a == gizmo::Axis::X || a == gizmo::Axis::Y || a == gizmo::Axis::Z) {
            worldTarget = gizmo::dragMoveAxis(g_gizmo.anchorPos,
                                              axisDirLocal(a), h0, h1, snap);
        } else {
            // plano de drag (XY/XZ/YZ) — normal FIXA do grab
            worldTarget = gizmo::dragMovePlane(g_gizmo.anchorPos,
                                               grab.planeNormal, h0, h1,
                                               snap);
        }
        tr->pos = parentTr
                      ? TransformSystem::worldToLocalPos(*parentTr,
                                                         worldTarget)
                      : worldTarget;
    } else if (g_gizmo.mode == gizmo::Mode::Rotate) {
        const Vec3 axis = axisDirLocal(a);
        // ângulo do dedo em torno do CENTRO do GRAB (estável sob orbit)
        const f32 ang = std::atan2(py - grab.anchorOy, px - grab.anchorOx);
        tr->rot = gizmo::dragRotate(g_gizmo.anchorRot, axis, basis.fwd,
                                    grab.anchorAngle, ang, snap);
    } else {
        if (a == gizmo::Axis::Center) {
            const f32 d = std::sqrt((px - grab.anchorOx) *
                                        (px - grab.anchorOx) +
                                    (py - grab.anchorOy) *
                                        (py - grab.anchorOy));
            tr->scale = gizmo::dragScaleUniform(g_gizmo.anchorScale,
                                                grab.anchorDist, d, snap);
        } else {
            bool ok1 = false;
            const Vec3 h0 = grab.anchorHit;
            const Vec3 h1 = gizmo::grabHit(grab, px, py, sw, sh, ok1);
            if (!ok1) {
                return;
            }
            tr->scale = gizmo::dragScaleAxis(g_gizmo.anchorScale, a,
                                             axisDirLocal(a), h0, h1, snap);
        }
    }
    // 0.12-V — O FEEDBACK IMEDIATO NO CONTRATO DO TICK: o cache compõe com
    // o PAI (world = parentWorld ∘ TRS — a FONTE ÚNICA composeWorld), não
    // mais o updateWorld() local-as-world que teleportava o mesh durante o
    // arrasto (o TransformSystem reconfirma no próximo passo de sempre).
    TransformSystem::composeWorld(*tr, parentTr ? &parentTr->world : nullptr);
}

DrawStats g_lastUiStats;   // métricas do pass UI (disponíveis 1 frame depois)
// ILLUSION 1.0.0: as métricas do pass 3D do frame para a bridge (a FONTE
// ÚNICA DrawStats — a mesma que a statusLine consome; a bridge publica no
// snapshot para a barra de estado Compose)
DrawStats g_st3dLast;

// 0.10-M (PASSO 4) — as métricas de BLOCOS do frame corrente (o HUD e o
// log espelham ISTO: totais/visíveis/desenhados por frame, somados por
// todos os BlockMesh desenhados; coerente com o DrawStats do drawTics)
struct BlockFrameStats {
    u32 total = 0;     // blocos na(s) tabela(s) desenhada(s) neste frame
    u32 visible = 0;
    u32 drawn = 0;
    u32 drawCalls = 0;    // == dc dos blocos (já somados no st3d)
    u32 drawnVerts = 0;   // == índices desenhados (já somados no st3d)
    u32 loaded = 0;       // lazy: carregados neste frame
    u32 instancesMerged = 0;  // 0.11-W (3.5b): blocos fundidos em draws
                              // instanciados neste frame (o log espelha)
    u32 pending = 0;      // 0.11-W (3.75a): visíveis à espera de vaga do
                          // stream (não desenhados neste frame — o log
                          // espelha «a transmitir» até a vaga secar)
    u64 ramBytes = 0;
    u64 vramBytes = 0;
    bool any = false;
};
BlockFrameStats g_blockFrame;
BlockFrameStats g_blockFramePrev;   // o log throttled compara contra este

// 0.11-T (FASE 3.5a) — as métricas do SKINNED CULL do frame (o HUD e o
// log espelham ISTO). O contador é o do LADO DO DRAW (os TICs skinados
// que este frame NÃO desenhou por estarem fora do frustum — funciona em
// editor E play, e é o número que a cena do pin mostra). O contador do
// LADO DA ANIMAÇÃO (g_animSystem.skinnedCulled) fica para os pins do
// test_core (fase35a_skinned_cull) — somá-los aqui DUPLICAVA (5+5) o
// mesmo TIC culled nos dois lados. O TIPO vive no DrawStats.h (a fonte
// única — o harness do c33 lê o MESMO struct).
SkinFrameStats g_skinFrame;

// 0.11-W (3.75b) — as métricas do IMPOSTOR do frame (o MESMO padrão do
// SkinFrameStats: o HUD/log espelham ISTO). O contador é o nº de TICs que
// este frame desenhou como PNG alfa (o billboard) — os blocos deles
// DESCANSARAM (o bl da status line conta só o caminho dos blocos).
struct ImpostorFrameStats {
    u32 drawn = 0;   // billboards desenhados neste frame
    bool any = false;
};
ImpostorFrameStats g_impFrame;

// 0.11-W (3.75b) — o QUAD unitário do impostor (4 verts, uv v=0 no topo).
// O upload é UMA vez por contexto GL (o lazy no 1.º draw) e o TERM_WINDOW
// destrói-o com o resto (o MESMO contrato do g_cubeMesh — nenhum id GL
// sobrevive ao term).
static Mesh g_impQuad;
static void impostorQuadEnsure() {
    if (!g_impQuad.ok()) {
        MeshData md;
        impostor::quadMesh(md);
        g_impQuad.create(md.vertices.data(),
                         static_cast<u32>(md.vertices.size()),
                         md.indices.data(),
                         static_cast<u32>(md.indices.size()));
    }
}

// ---- 0.12-Z F1 — O GLResourceManager: AS CAMADAS (a FONTE ÚNICA da
// lista de invalidação/recriação — a mesma ordem da 0.6.7). Os wrappers
// estáticos existem porque o registo leva PONTEIROS DE FUNÇÃO puros.
static bool layerInvalidateFont(void*) {
    g_font.destroy();
    return true;
}
static bool layerRecreateFont(void*) {
    if (!g_font.loadFromPaths(kSystemFontPaths, kSystemFontPathCount,
                              28.0f)) {
        return false;
    }
    g_ui.setFont(&g_font);
    return true;
}
static bool layerInvalidateFontMono(void*) {
    g_fontMono.destroy();
    return true;
}
static bool layerRecreateFontMono(void*) {
    if (!g_fontMono.loadFromPaths(kMonoFontPaths, kMonoFontPathCount,
                                  28.0f)) {
        return false;   // o mono é OPCIONAL no device — o boot loga e segue
    }
    g_ui.setMonoFont(&g_fontMono);
    return true;
}
static bool layerInvalidateCube(void*) {
    g_cubeMesh.destroy();
    return true;
}
static bool layerRecreateCube(void*) {
    const CubeMeshData cube = makeCube(1.0f);
    return g_cubeMesh.create(cube.vertices.data(),
                             static_cast<u32>(cube.vertices.size()),
                             cube.indices.data(),
                             static_cast<u32>(cube.indices.size()));
}
static bool layerInvalidateImpQuad(void*) {
    g_impQuad.destroy();
    return true;
}
static bool layerRecreateImpQuad(void*) {
    impostorQuadEnsure();
    return g_impQuad.ok();
}
static bool layerInvalidateRenderer(void*) {
    g_renderer.shutdown();
    return true;
}
static bool layerRecreateRenderer(void*) {
    return g_renderer.init();
}
static bool layerInvalidateGrid(void*) {
    g_grid.destroy();
    return true;
}
static bool layerRecreateGrid(void*) {
    return g_grid.init();
}
static bool layerInvalidateSky(void*) {
    g_sky.destroy();
    return true;
}
static bool layerRecreateSky(void*) {
    return g_sky.init();
}
static bool layerInvalidateParticles(void*) {
    g_particles.destroy();
    return true;
}
static bool layerRecreateParticles(void*) {
    return g_particles.init();
}
static bool layerInvalidateRopes(void*) {   // 1.2.8 (ADR-011)
    g_ropes.destroy();
    return true;
}
static bool layerRecreateRopes(void*) {
    return g_ropes.init();
}
static bool layerInvalidateWater(void*) {   // 1.2.9 (ADR-006)
    g_water.destroy();
    return true;
}
static bool layerRecreateWater(void*) {
    return g_water.init();
}
static bool layerInvalidateVeg(void*) {   // 1.2.9 (ADR-006)
    g_veg.destroy();
    return true;
}
static bool layerRecreateVeg(void*) {
    return g_veg.init();
}
GLResourceManager g_glResources;   // o registo corre UMA vez no arranque
ViewportFbo g_viewportFbo;
int g_viewportRenderMode = 100;
scene_scale::Meter g_viewportRenderMeter;

// 0.12-Z F1: o REGISTO das camadas (a ORDEM da 0.6.7 — o term corre
// nesta ordem com o contexto AINDA corrente; a partícula que FALTAVA na
// lista manual entra na sua posição — entre o sky e o renderer)
void glResourcesRegister() {
    static bool done = false;
    if (done) {
        return;
    }
    done = true;
    g_glResources.registerLayer("font", nullptr, layerInvalidateFont,
                                layerRecreateFont);
    // 0.12-Z2-F1BIS (auditoria, achado 5): o mono é OPCIONAL no gestor —
    // a device sem nenhuma mono da lista não pode tornar a recuperação
    // infinita (o recreateAll abortava na camada 2 com cooldown de 30)
    g_glResources.registerLayer("font-mono", nullptr,
                                layerInvalidateFontMono,
                                layerRecreateFontMono, true);
    g_glResources.registerLayer("gpu-cube", nullptr, layerInvalidateCube,
                                layerRecreateCube);
    g_glResources.registerLayer("gpu-imp-quad", nullptr,
                                layerInvalidateImpQuad,
                                layerRecreateImpQuad);
    g_glResources.registerLayer("grid", nullptr, layerInvalidateGrid,
                                layerRecreateGrid);
    g_glResources.registerLayer("sky", nullptr, layerInvalidateSky,
                                layerRecreateSky);
    g_glResources.registerLayer("particles", nullptr,
                                layerInvalidateParticles,
                                layerRecreateParticles);
    // 1.2.28 (R-086 · AS CAMADAS ESTACIONADAS): as camadas da corda/água/
    // vegetação NÃO SE REGISTAM enquanto estacionadas — nem o boot nem
    // o contextRecover as tocam (o registo é o interruptor do gestor).
    // O código fica COMPILADO (os renderers, os componentes, os
    // serializers — intocados); as cenas antigas carregam sem crash e o
    // DrawDiag avisa «componente estacionado» no 1.º draw. A reativação
    // troca os flags no core/Parked.h.
    if (!parked::kCorda) {
        g_glResources.registerLayer("ropes", nullptr, layerInvalidateRopes,
                                    layerRecreateRopes);   // 1.2.8 (ADR-011)
    }
    if (!parked::kAgua) {
        g_glResources.registerLayer("agua", nullptr, layerInvalidateWater,
                                    layerRecreateWater);   // 1.2.9 (ADR-006)
    }
    if (!parked::kVegetacao) {
        g_glResources.registerLayer("vegetacao", nullptr, layerInvalidateVeg,
                                    layerRecreateVeg);   // 1.2.9 (ADR-006)
    }
    g_glResources.registerLayer("renderer", nullptr,
                                layerInvalidateRenderer,
                                layerRecreateRenderer);
    g_glResources.registerLayer("viewport-fbo", nullptr, [](void*) {
        g_viewportFbo.invalidate();
        g_viewportRenderMeter.reset();
        return true;
    }, nullptr); // lazily reallocate for the first genuine measured viewport
    elog::info("glresources: %u camadas registadas (a recriação do "
               "contexto tem DONO)",
               static_cast<unsigned>(g_glResources.count()));
}

// 0.12-Z F1 — A CÂMARA SÃ (o dono: após cada resume/resize validar a
// câmara — sem NaN, distância nos limites; se inválida, repor o padrão
// SEM apagar a cena). O zoomBy/pan/orbit do input podem ter deixado o
// estado degenerado num term a meio do gesto; o resume SANA.
// 0.12-Z2 F2 (o pedido do dono): o «Repor câmara» — a órbita volta ao
// PADRÃO (o MESMO caminho do cameraEnsureSane; o botão ⌖ da barra e o
// DUPLO TOQUE no vazio da viewport chegam aqui; o aviso vai à Consola)
void cameraResetToDefault(const char* origem) {
    const Camera fresh;
    g_camera.target = fresh.target;
    g_camera.yaw = fresh.yaw;
    g_camera.pitch = fresh.pitch;
    g_camera.dist = fresh.dist;
    g_camera.fovY = fresh.fovY;
    elog::info("camera: reposta ao padrão (%s)", origem);
    showToast("câmara reposta");
}

void cameraEnsureSane() {
    const bool bad = !std::isfinite(g_camera.target.x) ||
                     !std::isfinite(g_camera.target.y) ||
                     !std::isfinite(g_camera.target.z) ||
                     !std::isfinite(g_camera.yaw) ||
                     !std::isfinite(g_camera.pitch) ||
                     !std::isfinite(g_camera.dist) ||
                     !std::isfinite(g_camera.fovY) || g_camera.dist <= 0.0f ||
                     g_camera.fovY <= 0.05f || g_camera.fovY >= 3.0f;
    if (!bad) {
        // sã: SÓ os clamps de sempre (o float degenerado não passa daqui)
        g_camera.pitch = g_camera.pitchClamped(g_camera.pitch);
        g_camera.dist = g_camera.distClamped(g_camera.dist);
        return;
    }
    // F4-Z2: o AUTO-SAVE da caixa negra na CÂMARA INVÁLIDA (o dono: «o
    // snapshot com a câmara inválida») — o estado PRÉ-reposição fica no
    // snapshot (a câmara ainda está má AQUI; o texto leva os valores crus)
    {
        char bbw[96];
        std::snprintf(bbw, sizeof(bbw),
                      "câmara inválida (yaw %.3f pitch %.3f dist %.3f)",
                      (double)g_camera.yaw, (double)g_camera.pitch,
                      (double)g_camera.dist);
        blackbox::arm(bbw);
    }
    elog::warn("camera: estado inválido (NaN/fora dos limites) detetado "
               "no lifecycle — a câmara repõe o PADRÃO (a cena fica)");
    const Camera fresh;
    g_camera.target = fresh.target;
    g_camera.yaw = fresh.yaw;
    g_camera.pitch = fresh.pitch;
    g_camera.dist = fresh.dist;
    g_camera.fovY = fresh.fovY;
    g_camera.setClips(Camera::kDefaultNear, Camera::kDefaultFar);
}


// os 6 planos do VP do frame (a MESMA fonte do render por blocos) —
// escritos no frame() depois do vp e consumidos PELO AnimationSystem no
// frame seguinte (o vp nasce DEPOIS dos systems — a ordem do Tick; o
// inchamento conservativo do AABB cobre a diferença de um frame)
f32 g_skinFrustum[6][4];
bool g_skinFrustumValid = false;

// 0.10-M (PASSO 4) — o INTERVALO do log de métricas (1 s no device — o
// orbit produz a linha quando o culling muda; o harness põe 0 para
// determinismo nos frames acelerados)
f32 g_blockLogIntervalSecs = 1.0f;

// 0.10-M (PASSO 4) — a STRING EXATA da status line do frame (o harness
// afera o HUD «bl desenhados/totais» contra o que o device DESENHOU; o
// diagnóstico do dono também a lê no crash dump)
char g_statusLine[160] = "";

// toast (mensagem transitória acima da status line — feedback Save/Load/criação)
char g_toast[96] = "";
f32  g_toastT = 0.0f;
void showToast(const char* msg);   // fwd: usada pelo feedCanvasPlay (abaixo)

// 0.9.0 (spec F) — MINIATURA DO PROJETO: todo o SAVE arma a captura; o FIM
// do frame DEPOIS de desenhar (antes do swap) lê a viewport central do
// backbuffer, faz crop 16:9 + downsample e escreve thumb.png na raiz do
// projeto. A tela de projetos (Java) lê-o para o card (default = logo G).
// 0.9.6.18 (HOTFIX D7) — A CAPTURA DA MINIATURA FORA DO HOT PATH.
// O dono: «No save do projeto, captura o viewport (glReadPixels num target
// downscaled ~256×144, encode PNG assíncrono, FORA do frame, no thread de
// jobs já existente; orçamento: ≤~50ms off-thread, PNG ≤~60KB, gravado
// como thumb.png dentro do projeto). Nunca no hot path do render.»
//
// O PADRÃO DA CASA é o ImportJob (std::thread + atómicos + join no main —
// o MESMO da extração de arquivos). O corte:
//   • GL thread (fim do frame, o ponto seguro de SEMPRE — endFrame,
//     antes do swap): UM glReadPixels da viewport central → buffer RGBA;
//     é o único trabalho no frame (ms, sem encode);
//   • o thread de jobs: flip + crop 16:9 + downsample a 256×144 (o alvo
//     da spec — era ≤480) + encode PNG + escrita no storage + o log do
//     orçamento; NUNCA toca em estado da UI;
//   • o main junta (join) o job terminado no fim do frame seguinte.
// O save NUNCA bloqueia (b): o frame do save só lê píxeis; a falha de
// captura é WARN no log (o fallback de iniciais é do lado Java — o card
// sem thumb.png desenha as iniciais, nunca o ícone da app).
struct ThumbJob {
    std::thread worker;
    std::atomic<bool> active{false};   // job a correr (o buffer é dele)
    std::atomic<bool> done{false};     // worker terminou (join no main)
    std::vector<u8> rgba;              // o frame capturado (dono: o worker)
    u32 rw = 0, rh = 0;                // dims do buffer RGBA (bottom-up)
    u64 msOff = 0;                     // o orçamento off-thread MEDIDO
    // F4-Z2 (o aviso 74ms): o relógio DIVIDIDO — o orçamento de 50ms da
    // spec D7 é de CPU (flip+crop+downsample+encode); a ESCRITA no
    // storage (SAF no device, IPC do MediaStore) corre no MESMO thread
    // mas NÃO é o trabalho do thumb — contava no mesmo msOff e o aviso
    // disparava com a I/O lenta do provider, não com o thumb.
    u64 msCpu = 0;                     // flip+crop+downsample+encode
    u64 msIo = 0;                      // open+write+close no storage
    size_t pngBytes = 0;               // o tamanho do PNG escrito
    u32 tw = 0, th = 0;                // as dims do PNG
    bool ok = false;
} g_thumbJob;

// o corpo do job (thread de jobs): RGBA cru → thumb.png no projeto
static void thumbJobWorker(ThumbJob& j) {
    const auto t0 = std::chrono::steady_clock::now();
    j.ok = false;
    j.pngBytes = 0;
    // flip vertical IN PLACE (glReadPixels é bottom-up)
    thumb::flipVerticalRgba(j.rgba.data(), j.rw, j.rh);
    const thumb::CropRect c = thumb::crop169(j.rw, j.rh);
    const u32 tw = thumb::targetWidth(c.w);   // o ALVO ~256 (a spec D7)
    if (tw == 0 || c.w == 0) {
        // 0.9.6.19 (D16): o formato do dono — ok/falhou COM o motivo
        elog::warn("thumb: captura falhou (crop degenerado %ux%u) — save "
                   "ok, fallback de iniciais no card",
                   j.rw, j.rh);
        j.msOff = static_cast<u64>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0)
                .count());
        j.done.store(true);
        return;
    }
    const u32 th = static_cast<u32>((u64)c.h * tw / c.w);
    if (th == 0) {
        j.done.store(true);
        return;
    }
    j.tw = tw;
    j.th = th;
    std::vector<u8> rgb(static_cast<size_t>(tw) * th * 3u);
    thumb::downsampleRgb(j.rgba.data() + ((size_t)c.y * j.rw + c.x) * 4u,
                         c.w, c.h, tw, th, rgb.data());
    const std::vector<u8> png = thumb::encodePngRgb(rgb.data(), tw, th);
    if (png.empty()) {
        elog::warn("thumb: captura falhou (encode PNG %ux%u) — save ok, "
                   "fallback de iniciais no card",
                   tw, th);
        j.msOff = static_cast<u64>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0)
                .count());
        j.done.store(true);
        return;
    }
    // F4-Z2: o corte do relógio — aqui acaba o TRABALHO de CPU do thumb
    const auto tCpu = std::chrono::steady_clock::now();
    j.msCpu = static_cast<u64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(tCpu - t0)
            .count());
    const int hs = g_storage->openWriteStream("thumb.png");
    if (hs <= 0) {
        elog::warn("thumb: captura falhou (openWriteStream thumb.png) — "
                   "save ok, fallback de iniciais no card");
        j.done.store(true);
        return;
    }
    if (!g_storage->writeStreamChunk(hs, png.data(), png.size())) {
        elog::warn("thumb: captura falhou (escrita %zu B) — save ok, "
                   "fallback de iniciais no card",
                   png.size());
        g_storage->closeWriteStream(hs);
        j.done.store(true);
        return;
    }
    g_storage->closeWriteStream(hs);
    // F4-Z2: a I/O do storage medida À PARTE (o orçamento 50ms NÃO é dela)
    j.msIo = static_cast<u64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - tCpu)
            .count());
    j.pngBytes = png.size();
    j.ok = true;
    j.msOff = static_cast<u64>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0)
            .count());
    j.done.store(true);
}

// junta o job anterior SE terminado (chamado do main — o frame NUNCA
// espera por um thumb)
static void thumbJobReap() {
    if (g_thumbJob.active.load() && g_thumbJob.done.load()) {
        if (g_thumbJob.worker.joinable()) {
            g_thumbJob.worker.join();
        }
        g_thumbJob.active.store(false);
        // o LOG DO ORÇAMENTO (a spec: ≤~50ms off-thread, PNG ≤~60KB) —
        // 0.9.6.19 (D16): o formato do dono «thumb: captura ok/falhou»
        if (g_thumbJob.ok) {
            // F4-Z2: o aviso do orçamento passa a medir SÓ a CPU (msCpu) —
            // a I/O do storage (msIo) é do provider, não do thumb; o log
            // mostra os TRÊS tempos para o dono ver a repartição
            elog::info("thumb: captura ok (%ux%u PNG %zu B, %llums "
                       "off-thread (cpu %llums + io %llums); orçamento "
                       "50ms)%s",
                       g_thumbJob.tw, g_thumbJob.th, g_thumbJob.pngBytes,
                       (unsigned long long)g_thumbJob.msOff,
                       (unsigned long long)g_thumbJob.msCpu,
                       (unsigned long long)g_thumbJob.msIo,
                       g_thumbJob.pngBytes > 60u * 1024u
                           ? " — AVISO: PNG acima do orçamento"
                           : "");
            if (g_thumbJob.pngBytes > 60u * 1024u) {
                elog::warn("thumb: PNG %zu B > 60KB — o alvo 256×144 devia "
                           "manter o PNG pequeno (verificar conteúdo)",
                           g_thumbJob.pngBytes);
            }
            if (g_thumbJob.msCpu > 50ull) {
                elog::warn("thumb: %llums de CPU > orçamento 50ms (a I/O "
                           "do storage, %llums, não é do thumb)",
                           (unsigned long long)g_thumbJob.msCpu,
                           (unsigned long long)g_thumbJob.msIo);
            }
        }
    }
}

// ===== F4-Z2: A CAIXA NEGRA (o contrato vive em platform/BlackBox.h) ====
std::atomic<bool> g_blackboxPending{false};
char g_blackboxWhy[96] = {0};
char g_bbGlRenderer[128] = {0};   // capturados no PONTO SEGURO (thread GL)
char g_bbGlVersion[128] = {0};
UiRect g_bbVpRect{0.0f, 0.0f, 0.0f, 0.0f};
bool  g_bbVpValid = false;

struct BlackBoxJob {
    std::thread worker;
    std::atomic<bool> active{false};
    std::atomic<bool> done{false};
    std::vector<u8> rgba;      // o backbuffer cru (dono: o main até ao spawn)
    u32 rw = 0, rh = 0;
    std::vector<u8> png;       // o PNG encoded (dono: o worker)
    std::string txt;           // o snapshot (nascido na thread GL)
    std::string why;           // o gatilho
    bool ok = false;
    std::string err;
} g_blackboxJob;


// o corpo do job (thread de jobs): flip + encode PNG + a ESCRITA
static void blackboxWorker(BlackBoxJob& j) {
    j.ok = false;
    j.err.clear();
    thumb::flipVerticalRgba(j.rgba.data(), j.rw, j.rh);
    j.png = thumb::encodePngRgba(j.rgba.data(), j.rw, j.rh);
    if (j.png.empty()) {
        j.err = "encode PNG vazio";
        return;
    }
#ifdef __ANDROID__
    int copied = 0;
    if (!storage::jniExportBlackBoxToDownloads(j.txt, j.png, &copied) ||
        copied < 2) {
        j.err = "JNI export falhou (copiado=" + std::to_string(copied) + ")";
        return;
    }
    j.ok = true;
#else
    const char* d = elog::dir();
    std::string dir = (d && d[0]) ? std::string(d) : "/tmp/goni_blackbox";
    if (dir.rfind("/tmp/goni_blackbox", 0) == 0) {
        ::mkdir("/tmp/goni_blackbox", 0755);   // o fallback do hospedeiro
    }
    char selo[32];
    std::snprintf(selo, sizeof(selo), "%lld",
                  static_cast<long long>(::time(nullptr)));
    const std::string base = dir + "/blackbox-" + selo;
    FILE* f = ::fopen((base + ".txt").c_str(), "wb");
    if (!f) {
        j.err = "fwrite txt falhou (errno " +
                std::to_string(errno) + ")";
        return;
    }
    ::fwrite(j.txt.data(), 1, j.txt.size(), f);
    ::fclose(f);
    f = ::fopen((base + ".png").c_str(), "wb");
    if (!f) {
        j.err = "fwrite png falhou (errno " +
                std::to_string(errno) + ")";
        return;
    }
    ::fwrite(j.png.data(), 1, j.png.size(), f);
    ::fclose(f);
    j.ok = true;
#endif
}

// o PONTO SEGURO (thread GL, fim do frame antes do swap): strings GL +
// glReadPixels do backbuffer INTEIRO + spawn do worker (o padrão ImportJob)
static void blackboxCaptureIfPending(f32 w, f32 h) {
    if (!g_blackboxPending.load()) {
        return;
    }
    g_blackboxPending.store(false);
    if (g_blackboxJob.active.load()) {
        elog::warn("blackbox: snapshot anterior ainda a correr — este perde-se");
        return;
    }
    const u32 rw = static_cast<u32>(w), rh = static_cast<u32>(h);
    if (rw == 0 || rh == 0) {
        return;
    }
    if (!g_bbGlRenderer[0]) {
        const GLubyte* r = glGetString(GL_RENDERER);
        const GLubyte* v = glGetString(GL_VERSION);
        if (r) std::strncpy(g_bbGlRenderer, (const char*)r,
                            sizeof(g_bbGlRenderer) - 1);
        if (v) std::strncpy(g_bbGlVersion, (const char*)v,
                            sizeof(g_bbGlVersion) - 1);
    }
    g_blackboxJob.rgba.resize(static_cast<size_t>(rw) * rh * 4u);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE,
                 g_blackboxJob.rgba.data());
    if (glGetError() != GL_NO_ERROR) {
        elog::warn("blackbox: glReadPixels falhou — snapshot abortado");
        return;
    }
    g_blackboxJob.rw = rw;
    g_blackboxJob.rh = rh;
    g_blackboxJob.txt = vv::blackbox::buildText();
    g_blackboxJob.why = g_blackboxWhy;
    g_blackboxJob.ok = false;
    g_blackboxJob.done.store(false);
    g_blackboxJob.active.store(true);
    g_blackboxJob.worker = std::thread([] {
        blackboxWorker(g_blackboxJob);
        g_blackboxJob.done.store(true);
    });
    elog::info("blackbox: capturado (%s) — %ux%u; encode+escrita off-thread",
               g_blackboxWhy, rw, rh);
}

// o join no main (o frame NUNCA espera pelo encode)
static void blackboxReap() {
    if (g_blackboxJob.active.load() && g_blackboxJob.done.load()) {
        if (g_blackboxJob.worker.joinable()) {
            g_blackboxJob.worker.join();
        }
        g_blackboxJob.active.store(false);
        if (g_blackboxJob.ok) {
            elog::info("blackbox: snapshot OK (%s) — PNG %zu B, txt %zu B",
                       g_blackboxJob.why.c_str(), g_blackboxJob.png.size(),
                       g_blackboxJob.txt.size());
        } else {
            elog::warn("blackbox: snapshot FALHOU — %s",
                       g_blackboxJob.err.c_str());
        }
    }
}

bool g_thumbPending = false;
// 0.9.6.19 (D16): o frame DO GESTO nunca é capturado — o save pelo menu
// (Guardar cena/Sair) arma a captura NUM frame em que o sheet do menu
// (e o backdrop opaco dos modais) está no backbuffer: o thumb saía com o
// MENU desenhado por cima. O ARM põe 1 frame de CALMO: a captura corre
// no fim do frame SEGUINTE (o menu já fechou) e SÓ num frame SEM overlay
// modal (o guard no captureThumbIfPending re-arma).
u32 g_thumbArmDelay = 0;

// o ÚNICO ponto de armação da captura (todos os saves passam aqui — o
// harness também: o mesmo caminho do device)
void armThumbCapture() {
    g_thumbPending = true;
    g_thumbArmDelay = 1;
}

// a variante BLOQUEANTE (só no teardown/reboot da engine — quando o
// storage vai ser destruído o worker NÃO pode sobreviver a ele)
static void thumbJobWait() {
    if (g_thumbJob.active.load()) {
        if (g_thumbJob.worker.joinable()) {
            g_thumbJob.worker.join();
        }
        g_thumbJob.active.store(false);
        // 0.9.6.19 (D16): o destino do job fica no log (o worker logou o
        // ok/falhou com o motivo; aqui fica o aceno do teardown)
        elog::info("thumb: job do teardown colhido (%s)",
                   g_thumbJob.ok ? "captura ok"
                                 : "captura falhou — o card usa o fallback "
                                   "de iniciais");
    } else if (g_thumbPending) {
        // a captura armada não chegou a correr (o destroy chegou antes do
        // primeiro frame limpo) — a honestidade do D16: o card usa as
        // iniciais e o log diz porquê
        g_thumbPending = false;
        elog::warn("thumb: captura falhou (teardown antes do frame limpo — "
                   "o card usa o fallback de iniciais)");
    }
}

// a captura armada AGUARDA frame limpo (o detalhe do mecanismo vive na
// declaração de g_thumbPending, acima)

// 0.9.6.5 (GRUPO B · FERRAMENTAS DE VERIFICAÇÃO) — O LAYOUT EXPORTADO:
// o pedido arma AQUI (Diagnóstico ou harness), o PRÓXIMO frame desenha
// com o audit ligado (cada widget regista o rect real) e o ponto de swap
// escreve layout/<ecrã>.png (backbuffer inteiro, full-res) + .json (as
// entradas) [+ auditoria-<ecrã>.txt com o veredito do validador]. O dono
// obtém a VARA DE MEDIR: o que o ecrã TEM de verdade, em px.
bool g_layoutExportPending = false;
bool g_layoutAuditPending = false;
// o audit correu NESTE frame? (o pedido armado A MEIO do frame — a ação do
// Settings dispara durante o draw — não pode ser consumido pelo dump do
// MESMO frame com o registo STALE do ecrã anterior; espera o próximo)
bool g_layoutFrameAudited = false;

// ---- 0.7.0: UI criável em PLAY (hit-test + ações declarativas) -------------
// estado do on-click: press ARMA (o slot fica reclamado — não vai à câmara
// nem aos controlos), release DENTRO do mesmo elemento DISPARA a ação (o
// gesto clássico de botão). Puro o suficiente p/ ser reproduzido no CI
// (o hitTestCanvas/applyUiAction são afervéis; aqui só a sequência).
struct PlayUiPress {
    bool armed = false;
    u32  slot = 0;
    Handle tic{};
    i32  element = -1;
    i32  menuItem = -1;
} g_playUi;

// 1.2.11 (ADR-005 · FASE 4): o ANEL DOS PRESSES de UI — o Play escreve o
// NOME do TIC do botão clicado (o feedPlayUiTree, abaixo); o hook do
// uiPressed() da V.ONI lê e CONSOME (o contrato 1× do hit()). Teto 16: a
// leitura esvazia — nunca transborda em jogo real; o leavePlayMode limpa.
std::vector<std::string> g_uiPresses;

// 1.2.7 (ADR-005 P1/P2): o estado dos widgets de JOGO em Play — o foco do
// InputText (o teclado in-app é o drawTextInput purpose 19; a escrita é AO
// VIVO pelo hook onInput do Control) e o drag dos ScrollVert (a máquina
// pura do ScrollMath; o valor vive em elem.scroll)
ui::ScrollDrag g_playScroll;
// 1.2.22 (Bloco C): o gesto dos widgets de VALOR (slider/toggle) em Play
ui::ValueWidgetDrag g_playValue;
Handle          g_playInputTic;    // o TIC do campo focado (invalid = nenhum)
std::string     g_playInputLast;   // o último texto ACEITE (a resincronização)

// foca um InputText + abre o teclado in-app (purpose 19 — o MESMO overlay
// do editor; o buffer nasce com o texto ATUAL do campo)
void openPlayInputText(Handle tic) {
    Tic* t = g_scene.get(tic);
    Control* ctl = t ? t->getComponent<Control>() : nullptr;
    if (!ctl || ctl->kind() != Control::Kind::InputText) {
        return;
    }
    g_playInputTic = tic;
    g_playInputLast = ctl->elem.text;
    editor::openTextInput(g_editor, 19, tic, -1, ctl->elem.text.c_str());
    elog::info("ui: inputtext '%s' focado — teclado in-app aberto",
               t->name.c_str());
}

// fecha o foco (OK/X/toque fora/Stop — o buffer já vive no Control)
void closePlayInputText() {
    if (g_editor.textInput && g_editor.textPurpose == 19) {
        g_editor.textInput = false;
    }
    g_playInputTic = Handle::invalid();
    g_playInputLast.clear();
}

// UiActionCtx do device: spawn liga ao createTicFromPreset (cubo/lit do
// renderer); sceneExists consulta o manifesto do projeto; loadScene chega
// na 0.7.1 (transições fade/slide) — sem callback a ação é HONESTA (toast
// "0.7.1", nunca um sucesso falso).
// (fwd: definidos mais abaixo — a seção de storage/projeto/cenas)
void loadSceneByName(const std::string& name, ui::SceneSwap style);
SceneSerializer::LoadCtx makeLoadCtx();
void refreshCatalog();
void postLoadMigrateAndFixup();   // 0.8.10: migração silenciosa pós-load

// ---- 0.12-QoL D: O AUTO-SAVE (o seguro de vida do motor) -------------------
// O TIMER do dono: a cada 180s, SE houver alterações na cena (o dump difere
// do último persistido), gravar autosave.goni NA RAIZ DO PROJETO. Corre NO
// FIM DO FRAME (1×/3min não muda o perfil; um thread separado complicaria
// o SAF sem necessidade — a ordem do dono aceita as duas formas). A
// RECUPERAÇÃO: ao abrir o projeto, se o autosave.goni for MAIS RECENTE que
// o .goni principal, o pop-up 2.5D pergunta [Recuperar]/[Descartar].
void autoSaveOnSceneLoaded();   // o hook DEPOIS de cada load (boot/lifecycle)
void autoSaveTick(double realDt);   // o fim de frame (o timer + a gravação)
double g_autoClock = 0.0;           // o relógio do frame (soma o dt real)
double g_autoLastTick = 0.0;        // o último tick do timer
std::string g_autoLastDump;         // o último dump persistido (o dirty)
bool g_autoBootAsked = false;       // a pergunta de recuperação é 1×
void primFlushPending();               // 0.8.10: troca no ponto seguro (fwd)
void primGraveDig();
void primMeshesToGrave();              // 0.8.10: posse p/ cova (troca de cena)
ui::UiActionCtx makeUiActionCtx() {
    ui::UiActionCtx ctx;
    ctx.sceneExists = [](const std::string& name, void*) -> bool {
        if (!g_projectReady) {
            return false;
        }
        const std::string rel =
            std::string(Project::kDirScenes) + "/" + name + ".goni";
        for (const std::string& s : g_project.scenes) {
            if (s == rel) {
                return true;
            }
        }
        return false;
    };
    // 0.7.1: Scene.Load (instantâneo) / Scene.Transition (fade/slide em
    // Play) — o estilo chega pelo callback, a ação já validou a existência
    ctx.loadScene = [](const std::string& name, ui::SceneSwap style, void*) {
        loadSceneByName(name, style);
    };
    ctx.spawnPreset = [](PresetKind kind, void*) -> Handle {
        // 0.8.10: o preset Mesh nasce com a ESFERA PENDENTE (primOn+params
        // já vêm do preset; mesh=null sobe no PONTO SEGURO do frame seguinte
        // — zero upload fora do início de frame). As restantes fontes
        // continuam a ser o cubo procedural.
        Mesh* mesh = &g_cubeMesh;
        Handle hmesh = createTicFromPreset(g_scene, kind, mesh,
                                           g_renderer.litMaterial());
        if (kind == PresetKind::Mesh && hmesh.valid()) {
            // 0.8.10: o preset arma o PEDIDO — o mesh sobe no ponto seguro
            if (MeshRenderer* mr = g_scene.get(hmesh)->getComponent<MeshRenderer>()) {
                mr->primPending = true;
            }
        }
        return hmesh;
    };
    return ctx;
}

// hit-test dos canvases em Play (press/release); devolve a máscara de slots
// reclamados pelos botões da UI (o dedo não vai aos TouchControls)
// 1.2.7 (ADR-005 P1/P2): `preClaimed` = os slots já donos (o teclado in-app);
// o drag dos ScrollVert reclama PRIMEIRO (o protocolo ScrollMath: o botão
// filho re-dispara só no TAP) e o toque num InputText FOCa (teclado abre)
u32 feedCanvasPlay(f32 w, f32 h, u32 preClaimed) {
    u32 claimed = preClaimed;
    claimed |= ui::feedScrollDrag(g_scene, g_input, g_playScroll, w, h,
                                  g_ui.safeArea(), makeUiActionCtx(),
                                  preClaimed);
    // 1.2.22 (Bloco C · os widgets de valor): o slider/toggle reclamam o
    // dedo DEPOIS do scroll (o viewport continua o dono do gesto dele) e
    // ANTES dos botões (um slider nunca dispara a ação declarativa)
    claimed |= ui::feedValueWidgets(g_scene, g_input, g_playValue, w, h,
                                    g_ui.safeArea(),
                                    claimed & ~preClaimed);
    for (u32 s = 0; s < kMaxPointerSlots; ++s) {
        if (!g_input.pressed(s) || (claimed & (1u << s))) {
            continue;
        }
        f32 x = 0.0f, y = 0.0f;
        g_input.pos(s, x, y);
        const ui::CanvasHit hit =
            ui::hitTestCanvas(g_scene, x, y, w, h, g_ui.safeArea());
        // 0.12-B — a árvore arma os botões dela (o MESMO contrato: o dedo
        // não vai aos TouchControls quando acerta um botão de UI)
        const ui::CanvasHit hitTree =
            !hit.valid ? ui::hitTestUiTree(g_scene, x, y, w, h,
                                           g_ui.safeArea())
                       : ui::CanvasHit{};
        const ui::CanvasHit& eff = hit.valid ? hit : hitTree;
        if (eff.valid) {
            // 1.2.7 (ADR-005 P1): o toque num CAMPO foca-o e abre o teclado
            // in-app (sem ação on-click — a escrita é o comportamento)
            UiElement hitElem;
            if (ui::uiElementFromHit(g_scene, eff, hitElem) &&
                hitElem.kind == UiElement::Kind::InputText) {
                openPlayInputText(eff.tic);
                claimed |= 1u << s;
                continue;
            }
            g_playUi.armed = true;
            g_playUi.slot = s;
            g_playUi.tic = eff.tic;
            g_playUi.element = eff.element;
            g_playUi.menuItem = eff.menuItem;
            claimed |= 1u << s;
        }
    }
    if (g_playUi.armed && g_input.released(g_playUi.slot)) {
        f32 x = 0.0f, y = 0.0f;
        g_input.pos(g_playUi.slot, x, y);
        const ui::CanvasHit hit =
            ui::hitTestCanvas(g_scene, x, y, w, h, g_ui.safeArea());
        // 0.12-B — a ÁRVORE entra no MESMO feed: sem hit nos canvases
        // legados, os botões da árvore (TICs com Control) respondem
        const ui::CanvasHit hitTree =
            !hit.valid ? ui::hitTestUiTree(g_scene, x, y, w, h,
                                           g_ui.safeArea())
                       : ui::CanvasHit{};
        const ui::CanvasHit& eff = hit.valid ? hit : hitTree;
        if (eff.valid && eff.tic == g_playUi.tic &&
            eff.element == g_playUi.element) {
            UiElement e;
            if (ui::uiElementFromHit(g_scene, eff, e)) {
                const char* targetOverride = nullptr;
                std::string tgt;
                if (e.kind == UiElement::Kind::Menu && g_playUi.menuItem >= 0) {
                    std::string label;
                    if (ui::menuLineAt(e, static_cast<u32>(g_playUi.menuItem),
                                       label, tgt)) {
                        targetOverride = tgt.c_str();
                    }
                }
                // 1.2.11 (FASE 4): o EVENTO DE PRESSIONAR — TODO o botão
                // da árvore publica o clique ao anel dos presses (o
                // uiPressed() da V.ONI lê e CONSOME; a ação declarativa
                // continua a correr — os dois mundos convivem)
                if (e.kind == UiElement::Kind::Button) {
                    const Tic* bt = g_scene.get(g_playUi.tic);
                    if (bt && g_uiPresses.size() < 16) {
                        g_uiPresses.push_back(bt->name);
                    }
                }
                const ui::UiActionResult out =
                    ui::applyUiAction(g_scene, e, makeUiActionCtx(),
                                      targetOverride);
                if (out.wantToast) {
                    showToast(out.toast);
                }
                if (out.log[0] != '\0') {
                    LOGI("%s", out.log);
                }
            }
        }
        g_playUi.armed = false;
    }
    if (g_playUi.armed && !g_input.down(g_playUi.slot)) g_playUi.armed = false;
    return claimed;
}

// ---------------------------------------------------------------------------
// 1.2.14 (Bloco B · a fase de paridade) — O DIAGNÓSTICO DO «PORQUÊ NÃO
// DESENHA». O print do dono: «Água, Vegetação e Corda aparecem na
// Hierarquia, NADA se vê» — e a Consola calava. A filosofia R-078
// aplicada ao render: o que não desenha, DIZ PORQUÊ (edge-triggered —
// 1 linha quando o motivo nasce, 1 quando recupera; zero spam).
// ---------------------------------------------------------------------------
// a chave do diagnóstico (o raw do handle — o mesmo par do wire)
inline u64 diagKeyOf(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}
// drena os erros GL pendentes (para não culpar o passe que vem a seguir
// dos pecados do anterior — o glGetError CONSOME)
inline void drainGlErrors() {
    while (glGetError() != GL_NO_ERROR) {
    }
}
// afere o 1.º draw de um renderer (1× por sessão): um erro GL AQUI é o
// sinal do device (o custo é UM glGetError por renderer por SESSÃO)
inline void firstDrawGlCheck(int slot, const char* quem) {
    static bool done[3] = {false, false, false};
    if (slot < 0 || slot >= 3 || done[slot]) {
        return;
    }
    done[slot] = true;
    const GLenum e = glGetError();
    if (e != GL_NO_ERROR) {
        elog::warn("draw: glGetError 0x%04x após o 1.º draw do passe da "
                   "%s — o driver rejeitou o passe (reporte o modelo do "
                   "GPU ao dono)",
                   static_cast<unsigned>(e), quem);
    } else {
        // 1.2.20 (Bloco A): o SINAL POSITIVO — o dono distingue «desenhou
        // limpo» de «não desenhou» na Consola (o par da linha do motivo)
        elog::info("draw: o 1.º draw do passe da %s correu limpo "
                   "(glGetError OK)", quem);
    }
}
// o motivo GLOBAL de um componente (o renderer morto afeta TODOS os
// TICs — 1 linha na Consola, não N)
inline void diagGlobal(const char* comp, const char* motivo) {
    drawdiag::report(0, "(todas)", comp, motivo);
}

// desenha TODOS os canvases ativos e visíveis (UI por cima da cena)
// 0.12-B: + a ÁRVORE de UI (UIRoot + filhos Control) — a UI nova;
// os canvases legados (compat) desenham como sempre (vazios na prática:
// o load converte)
void drawCanvasPlay(f32 w, f32 h) {
    g_scene.forEachActive([&](const Tic& t) {
        if (!t.visible) {
            return;
        }
        if (const UiCanvas* c =
                g_scene.components().uiCanvases().find(t.handle)) {
            ui::drawCanvas(g_ui, *c, w, h, g_ui.safeArea());
        }
    });
    // 1.3.7 (AUDITORIA-UI §4-C3 — as TRÊS CARAS): o elemento ARMADO desenha
    // em State::Down (a brasa acende ANTES do release — o feedback visual do
    // botão premido que faltava no print de sempre)
    ui::drawUiTree(g_ui, g_scene, w, h, g_ui.safeArea(),
                   g_playUi.armed ? g_playUi.tic : Handle{},
                   g_playUi.armed ? g_playUi.element : -1);
}

// 1.3.7 (AUDITORIA-UI §4-C1) — O PREVIEW DO CANVA (a ordem do dono: «o
// canva desenha com o MESMO código do runtime»): a engine RENDERIZA a
// árvore de UI no MESMO drawElement do Play (drawUiTreePreview — o
// resolver + os estilos + o textScale, escalado ao alvo), LÊ os pixels
// de volta (glReadPixels — o MESMO pipeline da thumb do projeto) e
// encoda PNG base64. A UI Compose BLITA a imagem no Canva (o print
// «rectângulos vazios» morre — o Canva passa a mostrar o JOGO).
//
// O render acontece NO frameTick da bridge (a thread do GL, antes dos
// passes do frame — o canto (0,0,pw,ph) do framebuffer é rascunho que o
// frame seguinte repinta; o overlay Compose tapa-o de qualquer modo).
// Sem elementos (ou sem raiz) devolve "" — o Canva desenha o vazio
// honesto de sempre.
static std::string g_uiPreviewB64;   // o último render (a bridge publica)
static u32 g_uiPreviewVersion = 0;   // muda a CADA render novo
const char* renderUiPreviewPng(f32 maxW) {
    static std::string s_b64;
    s_b64.clear();
    // o PALCO — a MESMA matemática do bh.uiStage (o Canva edita o espaço
    // onde o jogo corre; a janela de Play é de PLAY, o Canva é EDIÇÃO)
    const safe::Insets& sa = g_ui.safeArea();
    f32 sw = sa.left + g_ui.contentWidthPx() + sa.right;
    f32 sh = sa.top + g_ui.contentHeightPx() + sa.bottom;
    const f32 aspect = playwin::aspectValue(
        g_playAspect.load(std::memory_order_relaxed));
    if (aspect > 0.0f) {
        playwin::fit(aspect, sw, sh, sw, sh);
    }
    if (sw <= 1.0f || sh <= 1.0f) {
        return "";
    }
    // os INSETS do palco (o MESMO contrato do bh.uiStage: no ecrã inteiro
    // os insets do sistema seguem a mandar — as âncoras batem certo)
    f32 ins[4] = {sa.left, sa.top, sa.right, sa.bottom};
    const safe::Insets insets{ins[0], ins[1], ins[2], ins[3]};
    const f32 alvo = maxW >= 64.0f ? maxW : 480.0f;
    const f32 k = sw > alvo ? alvo / sw : 1.0f;
    const u32 pw = static_cast<u32>(sw * k + 0.5f);
    const u32 ph = static_cast<u32>(sh * k + 0.5f);
    if (pw == 0u || ph == 0u || pw > 4096u || ph > 4096u) {
        return "";
    }
    // (1) o canto do framebuffer como palco: o viewport SÓ do preview
    // (0,0,pw,ph), o clear fica ao scissor (não mexe no resto do buffer)
    g_renderer.beginUiPass(static_cast<i32>(pw), static_cast<i32>(ph));
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, static_cast<GLsizei>(pw), static_cast<GLsizei>(ph));
    glClearColor(theme::kTheme.bg[0], theme::kTheme.bg[1],
                 theme::kTheme.bg[2], 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    // (2) o MESMO código do Play: o contexto PRÓPRIO (o g_ui é do frame)
    static UiContext pv;   // o atlas liga 1× — a fonte é a MESMA do jogo
    static bool pvFontOk = false;
    if (!pvFontOk) {
        pv.setFont(&g_font);
        pvFontOk = true;
    }
    pv.beginFrame(&g_renderer, nullptr, static_cast<f32>(pw),
                  static_cast<f32>(ph));
    const u32 nDesenhados =
        ui::drawUiTreePreview(pv, g_scene, sw, sh, insets, alvo);
    // os JOYSTICKS pela MESMA cara do Play (drawTouchControlsAt — o
    // núcleo partilhado do editor C++ e do Play; base + knob + JUMP)
    {
        const f32 aw = sw - insets.left - insets.right;
        const f32 ah = sh - insets.top - insets.bottom;
        const auto& tcs = g_scene.components().touchControls();
        for (u32 i = 0; i < tcs.size(); ++i) {
            const Tic* tOwner = g_scene.get(tcs.owner(i));
            if (!tOwner || !tOwner->active) {
                continue;
            }
            editor::drawTouchControlsAt(pv, tcs.at(i),
                                        insets.left * k, insets.top * k,
                                        aw, ah, k);
        }
    }
    pv.endFrame();
    (void)nDesenhados;   // 0 = árvore vazia: o fundo limpo é o preview honesto
    g_renderer.endFrame();   // o flush com a ortho (pw,ph)
    // (3) o READBACK — o MESMO pipeline da thumb (flip + PNG + base64)
    std::vector<u8> rgba(static_cast<size_t>(pw) * ph * 4u);
    glReadPixels(0, 0, static_cast<GLsizei>(pw), static_cast<GLsizei>(ph),
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    thumb::flipVerticalRgba(rgba.data(), pw, ph);
    const std::vector<u8> png =
        thumb::encodePngRgba(rgba.data(), pw, ph);
    if (png.empty()) {
        return "";
    }
    s_b64 = thumb::b64Encode(png.data(), png.size());
    g_uiPreviewB64 = s_b64;
    ++g_uiPreviewVersion;
    return s_b64.c_str();
}

// ---- 0.7.1: CENAS MÚLTIPLAS + TRANSIÇÕES ---------------------------------
// Cada cena = um .goni próprio no manifesto (Project::scenes). A troca
// GUARDA a cena ATUAL no ficheiro dela, muda a ativa, persiste o manifesto
// e carrega a nova (LoadCtx canônico — refs relativos re-ligam). Em PLAY a
// troca anda dentro de uma TRANSIÇÃO (fade/slide): o swap acontece no
// PONTO MÉDIO, com o ecrã tapado — nunca se vê a troca a seco.
ui::SceneTransition g_sceneTrans;
u32                  g_sceneTransIdx = 0xFFFFFFFFu;   // índice alvo
f32                  g_frameDt = 0.0f;                // dt real do frame

// troca DIRETA de cena (sem transição — editor / Scene.Load)
void doSwitchScene(u32 idx) {
    if (!g_projectReady || !g_storage || idx >= g_project.scenes.size() ||
        idx == g_project.activeScene) {
        return;
    }
    // 1) guarda a cena ATUAL no ficheiro dela (nada se perde na troca)
    if (!g_project.saveActiveScene(*g_storage, g_scene)) {
        showToast("falha ao salvar a cena atual");
        elog::error("cena: salvar a cena ativa '%s' FALHOU antes da troca",
                    g_project.activeScenePath()
                        ? g_project.activeScenePath()->c_str()
                        : "?");
        return;   // sem gravar, sem trocar (a cena atual fica intacta)
    }
    // 2) muda a ativa + persiste o manifesto
    g_project.activeScene = idx;
    g_project.saveManifest(*g_storage);
    armThumbCapture();   // 0.9.0/0.9.6.19 (D16): o ponto único de armação
    // 0.8.10: a posse dos meshes de prim da cena ANTIGA vai para a cova
    // (deferred free no próximo frame — os draws deste frame ainda contam)
    primMeshesToGrave();
    // 3) carrega a nova (LoadCtx canônico: refs relativos re-ligam)
    const SceneSerializer::LoadCtx ctx = makeLoadCtx();
    if (g_project.loadActiveScene(*g_storage, g_scene, ctx)) {
        postLoadMigrateAndFixup();   // 0.8.10: migração silenciosa da nova
        char name[48];
        editor::sceneDisplayName(g_project.scenes[idx], name, sizeof(name));
        char msg[64];
        std::snprintf(msg, sizeof(msg), "cena: %s", name);
        showToast(msg);
        elog::info("cena: trocou para '%s' (%u tics)", name,
                   (unsigned)g_scene.count());
    } else {
        showToast("falha ao carregar a cena");
        elog::error("cena: load de '%s' FALHOU", g_project.scenes[idx].c_str());
    }
    editor::clearSelection(g_editor);   // seleção não sobrevive à troca
    // 0.11-H (FASE 1): o colapso da árvore é estado DA CENA — a troca
    // recomeça (a lista do layout.json é a da cena que estava aberta ao
    // gravar; cada cena própria reabre com o SEU estado quando for a ativa
    // no arranque — a limitação é documentada no relatório)
    g_editor.hierCollapsed.clear();
    g_editor.hierCollapsedDirty = false;
    g_playUi.armed = false;
    refreshCatalog();
}

// arranca a TRANSIÇÃO (em Play): o swap corre no ponto médio
void startSceneTransition(u32 idx, const char* name, bool slide) {
    g_sceneTrans.active = true;
    g_sceneTrans.style = slide ? ui::SceneTransition::Style::Slide
                                : ui::SceneTransition::Style::Fade;
    g_sceneTrans.t = 0.0f;
    g_sceneTrans.target = name ? name : "";
    g_sceneTransIdx = idx;
    elog::info("cena: transicao %s para '%s' iniciada",
               slide ? "slide" : "fade", g_sceneTrans.target.c_str());
}

// carrega por NOME (ação declarativa — o estilo decide instantâneo/transição)
void loadSceneByName(const std::string& name, ui::SceneSwap style) {
    if (!g_projectReady || !g_storage) {
        showToast("sem projeto — cenas indisponiveis");
        return;
    }
    const std::string rel =
        std::string(Project::kDirScenes) + "/" + name + ".goni";
    for (u32 i = 0; i < g_project.scenes.size(); ++i) {
        if (g_project.scenes[i] == rel) {
            if (style != ui::SceneSwap::Instant && g_editor.playMode) {
                startSceneTransition(i, name.c_str(),
                                     style == ui::SceneSwap::Slide);
            } else {
                doSwitchScene(i);   // editor ou Scene.Load: troca direta
            }
            return;
        }
    }
    char msg[96];
    std::snprintf(msg, sizeof(msg), "cena '%s' não existe", name.c_str());
    showToast(msg);
}

// nome da cena ATIVA (sem extensão/caminho) — o host da V.ONI usa para
// validar o `nomedacena.transition.for` (origem == atual)
static std::string currentSceneBaseName() {
    if (const std::string* p = g_project.activeScenePath()) {
        const size_t slash = p->rfind('/');
        std::string base = slash == std::string::npos ? *p : p->substr(slash + 1);
        const size_t dot = base.rfind('.');
        if (dot != std::string::npos) {
            base = base.substr(0, dot);
        }
        return base;
    }
    return std::string();
}

// 0.9.2 §9 — o hook transition.for da V.ONI: valida o destino no manifesto
// e troca com FADE (em Play) — o estilo é do engine, a LINGUAGEM só pede.
static bool voniTransitionHook(const std::string& from, const std::string& to,
                               std::string& err) {
    (void)from;   // o host JÁ validou origem==atual
    if (!g_projectReady) {
        err = "sem projeto aberto";
        return false;
    }
    const std::string rel =
        std::string(Project::kDirScenes) + "/" + to + ".goni";
    for (u32 i = 0; i < g_project.scenes.size(); ++i) {
        if (g_project.scenes[i] == rel) {
            loadSceneByName(to, g_editor.playMode ? ui::SceneSwap::Fade
                                                  : ui::SceneSwap::Instant);
            elog::info("voni: transition.for('%s') -> '%s'", from.c_str(),
                       to.c_str());
            return true;
        }
    }
    err = "cena '" + to + "' não existe";
    return false;
}

// 1.3.2 (a linha TPS · §4 da AUDITORIA-TPS) — A MIGRAÇÃO DO «AMBIENTE»:
// a HIPÓTESE (a) do dono CONFIRMADA pelo código — os projetos de ANTES da
// 1.2.10 (e as cenas vazias do editor) carregam SEM nenhum Environment:
// o céu corre no default da casa (env==nullptr — procedural tod 12,
// cobertura 0.3) mas SEM DONO — nada na Hierarquia, nada no Inspector.
// A MIGRAÇÃO (a ADIÇÃO pura, o padrão do fixup das refs — nada se perde):
// cria o TIC «Ambiente» com o céu DA CASA (skyType PROCEDURAL + a
// COBERTURA SEM DONO kNoEnvCoverage + o tod 12 do default do campo) —
// PÍXEL A PÍXEL o céu que a cena JÁ TINHA (o default da casa), agora
// com dono editável. O ambient fica no DEFAULT 1.0 do campo (o valor
// que env==nullptr aplicava — o lit não muda o byte do ambient); o
// skyCyc liga-se ao contrato da W-1 (o WE procedural sincroniza a luz
// com o sol — a decisão de arquitetura documentada, não regressão).
// Devolve o TIC criado; nullptr = a cena JÁ TEM um Environment (a
// migração é ADITIVA E IDEMPOTENTE — nunca toca numa cena com dono).
static Tic* ensureSceneAmbienteTic(Scene& scene) {
    // a cena JÁ TEM dono? A checagem é por EXISTÊNCIA de componente,
    // ativo ou não: uma cena com Environment (mesmo inativo) tem dono —
    // a decisão de o ativar é do dono da cena, não da migração.
    if (scene.components().environments().size() > 0) {
        return nullptr;
    }
    Tic& tic = *scene.get(scene.create("Ambiente"));
    tic.addComponent<Transform3D>();   // pos {0,0,0} — o MESMO do starter
    Environment& env = *tic.addComponent<Environment>();
    env.skyType = Environment::kSkyTypeProcedural;
    env.cloudCoverage = Environment::kNoEnvCoverage;
    return &tic;
}

// CRIA uma cena nova com nome (teclado in-app): guarda a atual, regista a
// nova no manifesto (ativa) e escreve o .goni VAZIO dela
// 1.3.2: a cena nova NASCE COM O «AMBIENTE» (a mesma regra do createNew —
// ver o ensureSceneAmbienteTic abaixo)
void createSceneNamed(const std::string& name) {
    if (!g_projectReady || !g_storage || name.empty()) {
        return;
    }
    // 0) duplicados NUNCA passam (o addScene ATIVA a existente em vez de
    // falhar — sem este guard o .goni dela seria APAGADO pela cena vazia)
    const std::string rel =
        std::string(Project::kDirScenes) + "/" + name + ".goni";
    for (const std::string& s : g_project.scenes) {
        if (s == rel) {
            showToast("cena já existe");
            elog::warn("cena: '%s' já existe no projeto", name.c_str());
            return;
        }
    }
    // 1) a cena ATUAL vai para o ficheiro DELA (antes da troca)
    if (!g_project.saveActiveScene(*g_storage, g_scene)) {
        showToast("falha ao salvar a cena atual");
        return;
    }
    // 2) regista a nova e torna-a ativa
    if (!g_project.addScene(name)) {
        showToast("nome de cena invalido");
        return;
    }
    // 3) cena VAZIA em memória → escreve o .goni novo + manifesto
    primMeshesToGrave();   // 0.8.10: posse da cena antiga p/ cova
    g_scene.clear();
    editor::clearSelection(g_editor);
    // 1.3.2 — a cena nova NASCE COM O «AMBIENTE» (o MESMO contrato do
    // createNew/populateStarter: qualquer projeto/cena novo tem o céu
    // COM DONO desde o 1.º frame — o céu da casa (procedural, cobertura
    // kNoEnvCoverage) editável no Inspector; SEM isto a cena nova voltava
    // ao env==nullptr (o céu existe mas SEM dono — a lacuna §4)
    ensureSceneAmbienteTic(g_scene);
    const bool ok = g_project.saveActiveScene(*g_storage, g_scene) &&
                    g_project.saveManifest(*g_storage);
    armThumbCapture();   // 0.9.0/0.9.6.19 (D16): o ponto único de armação
    char msg[64];
    std::snprintf(msg, sizeof(msg), ok ? "cena criada: %s"
                                        : "cena criada (manifesto falhou)",
                  name.c_str());
    showToast(msg);
    elog::info("cena: '%s' criada e ativa (%u cena(s) no projeto)",
               name.c_str(), (unsigned)g_project.scenes.size());
    // 0.12-A (A-2): a árvore res:// acompanha (o padrão do doSwitchScene —
    // sem isto o drawer Ficheiros ficava com a contagem STALE "0 cena(s)")
    refreshCatalog();
}

// 0.12-B (B-4) — RENOMEAR cena (o teclado in-app, propósito 8): o ficheiro
// muda de nome (copia → escreve o novo → remove o velho) e o MANIFESTO
// aponta o caminho novo. A cena ativa CONTINUA ativa (o activeScene é
// índice — o rename não o mexe). O caminho novo vem da FONTE PURA
// (sceneRenamePath — o MESMO filtro do addScene).
void renameSceneInProject(u32 idx, const std::string& newName) {
    if (!g_projectReady || !g_storage || idx >= g_project.scenes.size()) {
        return;
    }
    std::string nv;
    if (!editor::sceneRenamePath(g_project.scenes[idx], newName, nv)) {
        showToast("nome de cena invalido");
        return;
    }
    const std::string old = g_project.scenes[idx];
    if (g_storage->exists(nv)) {
        showToast("cena já existe");
        elog::warn("cena: '%s' já existe no projeto", newName.c_str());
        return;
    }
    std::string text;
    if (!g_storage->readText(old, text) ||
        !g_storage->writeText(nv, text) || !g_storage->remove(old)) {
        showToast("renomear falhou (engine.log)");
        elog::error("cena: renomear %s FALHOU", old.c_str());
        return;
    }
    g_project.scenes[idx] = nv;
    const bool ok = g_project.saveManifest(*g_storage);
    elog::info("cena: renomeada '%s' -> '%s'%s", old.c_str(), nv.c_str(),
               ok ? "" : " (manifesto FALHOU)");
    showToast(ok ? "cena renomeada" : "cena renomeada (manifesto falhou)");
    refreshCatalog();   // o Ficheiros lista o scenes/ — os nomes seguem
}

// 0.12-B (B-4) — DUPLICAR cena: o MESMO conteúdo num nome único Godot-style
// («main» → «main.001»; a convenção do uniqueTicName, a variante DUPLICAR
// que SEMPRE sufixa). A cópia NÃO fica ativa — o utilizador continua na
// cena em que estava (a cópia nunca rouba o foco).
void duplicateSceneInProject(u32 idx) {
    if (!g_projectReady || !g_storage || idx >= g_project.scenes.size()) {
        return;
    }
    const std::string src = g_project.scenes[idx];
    char base[48];
    editor::sceneDisplayName(src, base, sizeof(base));
    // o nome único contra o manifesto E o storage (um órfão no disco conta
    // — escrever por cima dele era destruir dados que o manifesto não vê)
    std::vector<std::string> vista = g_project.scenes;
    std::string candidate = editor::sceneUniqueName(vista, base);
    while (g_storage->exists(std::string(Project::kDirScenes) + "/" +
                             candidate + ".goni")) {
        vista.push_back(std::string(Project::kDirScenes) + "/" + candidate +
                        ".goni");
        candidate = editor::sceneUniqueName(vista, base);
    }
    const std::string nv =
        std::string(Project::kDirScenes) + "/" + candidate + ".goni";
    std::string text;
    if (!g_storage->readText(src, text) ||
        !g_storage->writeText(nv, text)) {
        showToast("duplicar falhou (engine.log)");
        elog::error("cena: duplicar %s FALHOU", src.c_str());
        return;
    }
    g_project.scenes.push_back(nv);   // SEM ativar (a cópia não rouba o foco)
    const bool ok = g_project.saveManifest(*g_storage);
    elog::info("cena: duplicada '%s' -> '%s'%s", src.c_str(), nv.c_str(),
               ok ? "" : " (manifesto FALHOU)");
    showToast(ok ? "cena duplicada" : "cena duplicada (manifesto falhou)");
    refreshCatalog();
}

// 0.12-B (B-4) — APAGAR cena: só chega aqui com o 2.º toque (o menu só
// devolve o pick CONFIRMADO — o 1.º fica no menu com a linha armada). A
// cena ATIVA nunca se apaga (ative outra primeiro — sem cena ativa o
// manifesto fica sem para onde voltar); o ficheiro sai do disco, a linha
// sai do manifesto e o activeScene re-assenta se a apagada vinha antes.
void deleteSceneInProject(u32 idx) {
    if (!g_projectReady || !g_storage || idx >= g_project.scenes.size()) {
        return;
    }
    if (idx == g_project.activeScene) {
        showToast("ative outra cena para apagar esta");
        elog::warn("cena: recusado apagar a ATIVA (%s)",
                   g_project.scenes[idx].c_str());
        return;
    }
    const std::string rel = g_project.scenes[idx];
    if (!g_storage->remove(rel)) {
        elog::warn("cena: o ficheiro %s já não existia (limpo na mesma)",
                   rel.c_str());
    }
    g_project.scenes.erase(g_project.scenes.begin() +
                           static_cast<ptrdiff_t>(idx));
    if (g_project.activeScene > idx) {
        --g_project.activeScene;   // a ativa re-assenta (índice menos um)
    }
    const bool ok = g_project.saveManifest(*g_storage);
    elog::info("cena: apagada '%s'%s", rel.c_str(),
               ok ? "" : " (manifesto FALHOU)");
    showToast(ok ? "cena apagada" : "cena apagada (manifesto falhou)");
    refreshCatalog();
}

// ---- 0.7.2: NAVEGADOR DE FICHEIROS + APLICAR-APÓS-IMPORT --------------------
// O IMPORT robusto: navegar QUALQUER pasta do armazenamento (all-files),
// com a GALERIA (DCIM/Camera, Pictures) nas raízes, o CAMINHO visível no
// topo, e a pergunta "aplicar ao TIC?" quando há um TIC com MeshRenderer
// selecionado no fim do import.
struct FileBrowserState {
    bool open = false;
    std::string cwd;                            // onde está a procurar
    std::vector<fileapi::DirEntry> entries;     // conteúdo listado
    bool failed = false;                        // opendir falhou
} g_browser;
struct ApplyAskState {
    bool open = false;
    char kind = 0;          // 'm' mesh | 't' textura
    std::string rel;       // ref relativa importada ("textures/x.png")
    std::string fileName;  // basename (p/ o diálogo)
} g_applyAsk;

// 0.12-Y-fix — A INTENÇÃO HDRI do navegador: o botão "hdri:" do
// WorldEnvironment arma-a (via EditorState::hdriPick); o pick do .png
// escreve DIRETO o Environment do TIC selecionado (sem diálogo «aplicar
// ao TIC?» — a intenção É a aplicação; o .goni transporta pelo dump).
bool g_hdriPickPending = false;

// 0.12-Y-F1 — A INTENÇÃO TEXTURA DA PARTÍCULA: o botão "textura:" do
// ParticleEmitter arma-a (via EditorState::partTexPick); o pick do .png
// escreve DIRETO o texturePath do componente (o .goni transporta; o
// renderer tenta o load LAZY no frame seguinte — a falha cai no sprite
// procedural com LOG 1×).
bool g_partTexPickPending = false;

// abre/re-carrega uma pasta do navegador
void browserOpen(const std::string& path) {
    // 0.12-Y-fix: QUALQUER abertura nova mata a intenção HDRI antiga (o
    // browser aberto por outra via NUNCA sequestra o 1.º pick; a intenção
    // HDRI re-arma DEPOIS do browserOpen). 0.12-Y-F1: a intenção da
    // TEXTURA DA PARTÍCULA vive sob a MESMA regra.
    g_hdriPickPending = false;
    g_partTexPickPending = false;
    g_browser.cwd = path;
    g_browser.failed = !fileapi::listDirEntries(path, g_browser.entries);
    g_browser.open = true;
    elog::info("browser: %s (%u entrada(s)%s)", path.c_str(),
               (unsigned)g_browser.entries.size(),
               g_browser.failed ? ", opendir FALHOU" : "");
}

// ---- 0.8.11: ÁUDIO — misturador + backend + cache de clipes -----------------
// O backend (AAudio no device; AudioTrack se o probe mandar; stub no CI)
// puxa o MISTURADOR puro no callback — a engine nunca fala com o hardware.
AudioEngine g_audioEngine;
std::unique_ptr<audioout::Backend> g_audioOut;
bool g_audioBackendReady = false;
// cache de clipes decodificados (1 ref .gi → 1 GiClip)
std::map<std::string, std::unique_ptr<GiClip>> g_audioClips;
// catálogo de áudio p/ o Inspector/workspace (refresh ao abrir)
std::vector<std::string> g_audioCatalog;
// 0.8.11: o workspace ÁUDIO (estado + preview do clip selecionado)
editor::AudioWorkspaceState g_audioWs;
i32 g_audioPreviewVoice = -1;
std::string g_audioPreviewClip;
// MASTER VOLUME (Settings — persistido em settings.goni como audioMaster)
f32 g_audioMaster = 1.0f;

// ---- 1.2.12 (ADR-008 · FASE 5): O DIÁLOGO DE JOGO ---------------------------
// O estado do painel (a máquina em ui/DialogRuntime — PURO e pinado), o
// HOST das condições/comandos (as ligações à V.ONI do TIC dono — o
// VoniSystem avalia/corre) e as vozes dos comandos das escolhas (morrem
// ao FECHAR — nunca órfãs; o MESMO contrato das vozes das runs).
dlg::State        g_dlg;
std::vector<i32>  g_dlgVoices;

// o HOST do diálogo: as condições/opções e os comandos da escolha são
// TEXTO V.ONI da DialogComp — a V.ONI do PRÓPRIO TIC do diálogo avalia
// (o hit()/playSound/dialog funcionam lá dentro; os testes injetam falsos)
static dlg::Host makeDlgHost() {
    dlg::Host h;
    h.evalCond = [](const std::string& expr, bool& out, std::string& err) {
        voni::Error verr = voni::Error::fine();
        const bool ok = g_voni.evalExpr(g_scene, g_dlg.owner, expr, out, verr);
        if (!ok) {
            err = verr.message;
        }
        return ok;
    };
    h.runCmds = [](const std::string& cmds, std::string& err) {
        voni::Error verr = voni::Error::fine();
        const bool ok =
            g_voni.runCmds(g_scene, g_dlg.owner, cmds, verr, &g_dlgVoices);
        if (!ok) {
            err = verr.message;
            elog::warn("dlg: os comandos da escolha falharam — %s",
                       verr.message.c_str());
        }
        return ok;
    };
    return h;
}

// fecha o diálogo E as vozes dos comandos (o fecho canónico: o
// dialogClose da V.ONI, o fim das falas e o leavePlayMode)
static void dialogCloseAll() {
    dlg::close(g_dlg);
    for (const i32 id : g_dlgVoices) {
        g_audioEngine.stop(id);
    }
    g_dlgVoices.clear();
}

// abre o diálogo pelo NOME (o host do dialog() da V.ONI e o NPC ligado;
// só em Play — o painel desenha no Play; fora dele o erro honesto)
static bool dialogOpenByName(const std::string& nome, std::string& err) {
    if (!g_editor.playMode) {
        err = "dialog(): o painel só abre em Play (o editor vê as falas na "
              "aba Diálogos)";
        return false;
    }
    dlg::Host h = makeDlgHost();
    const bool ok = dlg::open(g_scene, nome, g_dlg, h, err);
    if (ok) {
        LOGI("dlg: aberto '%s' (linha 0)", nome.c_str());
    }
    return ok;
}
void audioRecTick();
void audioPreviewTick();
void audioRecordToggle();

// ---- GRAVAÇÃO: o estado partilhado worker↔frame (a definição do worker
// vive em baixo — DEVICE: AudioRecord JNI; HOST: mic sintético) ---------
struct AudioRec {
    std::thread th;
    std::atomic<bool> on{false};
    std::atomic<int> secs{0};
    std::atomic<f32> level{0.0f};
    std::mutex mx;
    std::vector<i16> pcm;
    u32 sampleRate = 44100;
    std::chrono::steady_clock::time_point t0;
};
AudioRec g_audioRec;
#ifdef __ANDROID__
JavaVM* g_audioVm = nullptr;   // android_main registra (glue activity->vm)
#endif

const GiClip* audioClipFor(const std::string& rel) {
    if (rel.empty() || !g_storage) {
        return nullptr;
    }
    const auto it = g_audioClips.find(rel);
    if (it != g_audioClips.end()) {
        return it->second.get();   // hit (decodificado 1×)
    }
    std::vector<u8> bytes;
    if (!g_storage->readBytes(rel, bytes) || bytes.empty()) {
        return nullptr;
    }
    auto clip = std::make_unique<GiClip>();
    std::string err;
    if (!readGi(bytes.data(), bytes.size(), *clip, err)) {
        elog::error("audio: %s invalido — %s", rel.c_str(), err.c_str());
        return nullptr;
    }
    // captura os valores ANTES do move (a 1ª versão lia o unique_ptr já
    // movido — o log saía com zeros)
    const u16 ch = clip->channels;
    const u32 sr = clip->sampleRate;
    const f32 dur = clip->duration();
    const GiCodec codec = clip->codec;
    const GiClip* raw = clip.get();
    g_audioClips.emplace(rel, std::move(clip));
    elog::info("audio: load %s %uch %uHz %.2fs codec=%s", rel.c_str(), ch,
               sr, dur, giCodecName(codec));
    return raw;
}

void refreshAudioCatalog() {
    g_audioCatalog.clear();
    if (g_storage) {
        std::vector<std::string> files;
        if (g_storage->listDir("audio", files)) {
            for (const std::string& f : files) {
                if (f.size() > 3 && f.compare(f.size() - 3, 3, ".gi") == 0) {
                    g_audioCatalog.push_back(std::string("audio/") + f);
                }
            }
        }
    }
    // o catálogo do INSPECTOR (g_catalog.audio) segue o mesmo refresh — o
    // seletor de clips (assetMenu 5) lê dali
    g_catalog.audio = g_audioCatalog;
}

// settings.goni do projeto: fonte manter/largar + VOLUME GERAL (0.8.11).
// Corre no post-load (a 0.8.10 definia isto mas NUNCA o LIA — o setting
// só vivia na RAM; agora o boot do projeto aplica)
void loadProjectSettings() {
    g_keepSource = true;
    g_audioMaster = 1.0f;
    g_expandNodes = false;
    g_texPerfil = TexPerfil::Qualidade;
    g_playAspect.store(0, std::memory_order_relaxed);   // 1.2.29: auto
    if (g_storage) {
        std::string text;
        // F4-Z2 (o ponto vermelho honesto): settings.goni é OPCIONAL — o
        // probe() antes do read evita o E/ do SAF para um ficheiro que
        // NÃO EXISTE (o default de todo o projeto novo); a falta deixa de
        // ser «erro» no log e o ponto dos Painéis deixa de arder sempre.
        if (g_storage->probe("settings.goni") == Presence::Present &&
            g_storage->readText("settings.goni", text)) {
            g_keepSource = text.find("keepSource=0") == std::string::npos;
            // 0.10-M (EXT): o modo do import (fundido = default mobile)
            g_expandNodes = text.find("expandNodes=1") != std::string::npos;
            const size_t p = text.find("audioMaster=");
            if (p != std::string::npos) {
                const f32 v = static_cast<f32>(std::atof(text.c_str() + p + 12));
                if (v >= 0.0f && v <= 1.0f) {
                    g_audioMaster = v;
                }
            }
            // 0.10-M (PASSO 5A): o perfil de texturas do projeto
            const size_t tp = text.find("texPerfil=");
            if (tp != std::string::npos) {
                g_texPerfil = texPerfilFromInt(
                    std::atoi(text.c_str() + tp + 10));
            }
            // 1.2.29 — A PROPORÇÃO DA JANELA DE JOGO (o id da tabela
            // playwin: 0=auto/403/1609/1809/101; desconhecido = auto — o
            // default honesto, nunca um crash por settings editado à mão)
            const size_t pa = text.find("playAspect=");
            if (pa != std::string::npos) {
                const i32 v = static_cast<i32>(
                    std::atoi(text.c_str() + pa + 11));
                g_playAspect.store(playwin::aspectValue(v) > 0.0f ? v : 0,
                                    std::memory_order_relaxed);
            }
        }
    }
    g_audioEngine.master = g_audioMaster;
    // PASSO 5A: o perfil desce ao pipeline (o import/reconvert/migração
    // lêem-no daqui; o override por asset é lido a seguir)
    if (g_pipeline) {
        g_pipeline->setPerfil(g_texPerfil);
        g_pipeline->clearOverrides();
        u32 nOvr = 0;
        std::string text;
        // F4-Z2: o MESMO probe dos opcionais (overrides.goni é opcional
        // em TODO o projeto sem overrides — nunca foi erro)
        if (g_storage &&
            g_storage->probe("textures/overrides.goni") ==
                Presence::Present &&
            g_storage->readText("textures/overrides.goni", text)) {
            // uma linha por asset: «<stem> <maxDim>» — maxDim 0 = NUNCA
            // reduzir; # inicia comentário (a convenção da casa)
            size_t pos = 0;
            while (pos < text.size()) {
                size_t eol = text.find('\n', pos);
                if (eol == std::string::npos) {
                    eol = text.size();
                }
                std::string line = text.substr(pos, eol - pos);
                pos = eol + 1;
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty() || line[0] == '#') {
                    continue;
                }
                const size_t sp = line.find(' ');
                if (sp == std::string::npos || sp == 0 ||
                    sp + 1 >= line.size()) {
                    continue;
                }
                const std::string key = line.substr(0, sp);
                const u32 dim =
                    static_cast<u32>(std::strtoul(line.c_str() + sp + 1,
                                                  nullptr, 10));
                g_pipeline->setOverride(key, dim);
                ++nOvr;
            }
        }
        elog::info("textura: perfil %s (texPerfil=%d) — %u override(s) por "
                   "asset (textures/overrides.goni)",
                   texPerfilName(g_texPerfil), static_cast<int>(g_texPerfil),
                   nOvr);
    }
}
// ---- 1.2.11 (FASE 4 · ADR-005): O MISTURADOR PERSISTIDO -----------------
// Os ganhos dos 3 barramentos (Música/Efeitos/Interface) vivem no
// MANIFESTO do projeto (project.goni → settings.audio — o objeto aberto
// «transportado verbatim» que o F5-A desenhou PARA ISTO). O load aplica
// no arranque; o set da bridge grava o manifesto (1 write por ganho
// comprometido — o slider da UI manda no onValueChangeFinished).
void loadAudioMixerManifest() {
    for (u32 i = 0; i < AudioEngine::kBusCount; ++i) {
        g_audioEngine.busGain[i] = 1.0f;   // default = o mixer antigo
    }
    if (g_project.settings.type != Json::Type::Object) {
        return;
    }
    const Json* audio = g_project.settings.find("audio");
    if (!audio || audio->type != Json::Type::Object) {
        return;
    }
    for (u32 i = 0; i < AudioEngine::kBusCount; ++i) {
        const Json* g = audio->find(audioBusName(static_cast<u8>(i)));
        if (g && g->type == Json::Type::Number) {
            g_audioEngine.setBusGain(i, static_cast<f32>(g->number));
        }
    }
}
bool setAudioBusGainPersist(const char* bus, f32 gain) {
    u8 busId = 0;
    if (!audioBusFromName(bus ? bus : "", busId)) {
        return false;
    }
    g_audioEngine.setBusGain(busId, gain);
    if (g_project.settings.type != Json::Type::Object) {
        g_project.settings = Json::makeObject();
    }
    Json* audio = g_project.settings.find("audio");
    if (!audio || audio->type != Json::Type::Object) {
        // substitui SE existir com tipo errado — nunca duplica a chave
        if (audio) {
            *audio = Json::makeObject();
        } else {
            g_project.settings.addMember("audio", Json::makeObject());
        }
        audio = g_project.settings.find("audio");
        if (!audio) {
            return false;   // defesa: nunca deve acontecer
        }
    }
    // substitui SE existir (o find mutável) — nunca duplica a chave (o
    // find const lê a PRIMEIRA: um duplicado esconderia o valor novo)
    if (Json* cur = audio->find(bus)) {
        *cur = Json::makeNumber(g_audioEngine.busGain[busId]);
    } else {
        audio->addMember(bus, Json::makeNumber(g_audioEngine.busGain[busId]));
    }
    const bool ok = g_storage ? g_project.saveManifest(*g_storage) : false;
    elog::info("audio: barramento '%s' = %.2f%s", audioBusName(busId),
               static_cast<double>(g_audioEngine.busGain[busId]),
               ok ? " (manifesto guardado)" : " (manifesto NÃO guardado)");
    return true;
}
void saveProjectSettings() {
    if (!g_storage) {
        return;
    }
    char buf[160];
    std::snprintf(buf, sizeof(buf),
                  "keepSource=%s\naudioMaster=%.2f\nexpandNodes=%s\n"
                  "texPerfil=%d\nplayAspect=%d\n",
                  g_keepSource ? "1" : "0", g_audioMaster,
                  g_expandNodes ? "1" : "0",
                  static_cast<int>(g_texPerfil),
                  static_cast<int>(g_playAspect.load(
                      std::memory_order_relaxed)));
    g_storage->writeText("settings.goni", buf);
}

// ---- preview do workspace (o MESMO misturador; 1 voz, sem loop) --------
void audioPreviewToggle() {
    if (g_audioPreviewVoice >= 0) {
        g_audioEngine.stop(g_audioPreviewVoice);
        g_audioPreviewVoice = -1;
        g_audioPreviewClip.clear();
        return;
    }
    if (g_audioWs.selected >= g_audioCatalog.size()) {
        showToast("selecione um clip na lista");
        return;
    }
    const std::string& rel = g_audioCatalog[g_audioWs.selected];
    const GiClip* clip = audioClipFor(rel);
    if (!clip) {
        showToast("clip não carrega (engine.log)");
        return;
    }
    g_audioPreviewVoice = g_audioEngine.play(clip, false, 1.0f, 1.0f);
    g_audioPreviewClip = rel;
    elog::info("audio: preview '%s' (%.2fs)", rel.c_str(), clip->duration());
}
void audioPreviewStop() {
    if (g_audioPreviewVoice >= 0) {
        g_audioEngine.stop(g_audioPreviewVoice);
        g_audioPreviewVoice = -1;
        g_audioPreviewClip.clear();
    }
}

// o preview morreu sozinho (fim do clip)? limpa o estado p/ o botão voltar
// a dizer "Play" — chamado no início do frame
void audioPreviewTick() {
    if (g_audioPreviewVoice >= 0 &&
        !g_audioEngine.playing(g_audioPreviewVoice)) {
        g_audioPreviewVoice = -1;
        g_audioPreviewClip.clear();
    }
}

// picos em cache por ref (a waveform não recalcula por frame)
std::vector<f32> g_emptyPeaks;
const std::vector<f32>& audioPeaksOf(const std::string& rel) {
    static std::string lastRel;
    static std::vector<f32> lastPeaks;
    const GiClip* clip = audioClipFor(rel);
    if (!clip) {
        return g_emptyPeaks;
    }
    if (lastRel != rel || lastPeaks.empty()) {
        clip->peaks(160, lastPeaks);
        lastRel = rel;
    }
    return lastPeaks;
}

// o HOST do workspace (liga o desenho puro ao device)
editor::AudioWorkspaceHost makeAudioWorkspaceHost() {
    editor::AudioWorkspaceHost h;
    h.onImport = []() {
        // abre o navegador na raiz Music (o áudio do dono vive aí)
        browserOpen("/storage/emulated/0/Music");
        g_editor.fileBrowser = true;
        g_editor.audioMode = true;   // volta ao workspace ao fechar
    };
    h.onRecord = []() { audioRecordToggle(); };
    h.onPreviewToggle = []() { audioPreviewToggle(); };
    h.onPreviewStop = []() { audioPreviewStop(); };
    h.onDelete = [](const std::string& rel) {
        if (!g_storage) {
            return;
        }
        if (g_storage->remove(rel)) {
            if (g_audioPreviewClip == rel) {
                audioPreviewStop();
            }
            g_audioClips.erase(rel);
            refreshAudioCatalog();
            if (g_audioWs.selected >= g_audioCatalog.size() &&
                !g_audioCatalog.empty()) {
                g_audioWs.selected =
                    static_cast<u32>(g_audioCatalog.size()) - 1;
            }
            elog::info("audio: clip '%s' apagado", rel.c_str());
            showToast("clip apagado");
        }
    };
    h.onAssign = []() {
        Tic* tsel = g_scene.get(g_editor.selected);
        AudioPlayer* au = tsel ? tsel->getComponent<AudioPlayer>() : nullptr;
        if (!au) {
            showToast("selecione um TIC de Audio (Hierarchy)");
            return;
        }
        if (g_audioWs.selected >= g_audioCatalog.size()) {
            showToast("selecione um clip na lista");
            return;
        }
        au->clipPath = g_audioCatalog[g_audioWs.selected];
        char msg[96];
        std::snprintf(msg, sizeof(msg), "clip atribuido a '%s'",
                      tsel->name.c_str());
        showToast(msg);
        elog::info("audio: clip '%s' atribuido ao TIC '%s'",
                   au->clipPath.c_str(), tsel->name.c_str());
    };
    h.onRename = []() {
        // teclado in-app (propósito 7 — o MESMO do renomear de TIC; o
        // commit vive no frame(): precisa do storage, que é do main)
        if (g_audioWs.selected < g_audioCatalog.size()) {
            const std::string& rel = g_audioCatalog[g_audioWs.selected];
            const size_t slash = rel.rfind('/');
            const size_t dot = rel.rfind('.');
            editor::openTextInput(
                g_editor, 7, Handle{}, -1,
                rel.substr(slash + 1, dot - slash - 1).c_str());
        }
    };
    h.codecOf = [](const std::string& rel) -> const char* {
        const GiClip* c = audioClipFor(rel);
        return c ? giCodecName(c->codec) : "?";
    };
    h.durationOf = [](const std::string& rel) -> f32 {
        const GiClip* c = audioClipFor(rel);
        return c ? c->duration() : 0.0f;
    };
    h.peaksOf = &audioPeaksOf;
    h.previewing = g_audioPreviewVoice >= 0;
    h.previewPos = []() -> f32 {
        return g_audioEngine.voiceProgress(g_audioPreviewVoice);
    };
    h.recording = g_audioRec.on.load();
    h.recordSecs = g_audioRec.secs.load();
    h.recordLevel = g_audioRec.level.load();
    return h;
}

// Problema 3 (hotfix 0.9.3) — memória no ARRANQUE da engine: lê o
// /proc/self/status (RSS + pico) e loga. POSIX PURO (device + host do
// c33_virtual); NUNCA falha o boot (leitura best-effort, sem exceções).
static void logBootMemory(const char* where) {
    long rssKb = -1, hwmKb = -1;
    if (FILE* f = ::fopen("/proc/self/status", "r")) {
        char line[256];
        while (::fgets(line, sizeof(line), f)) {
            // F4-Z2 (o RSS=-1): parse por PREFIXO + strtol (o padrão do
            // Bench.cpp) — o sscanf «%ld kB» exigia o sufixo literal e
            // perdia a linha em kernels variantes, e a sentinela -1
            // chegava CRUA ao dono sem dizer «não medido»
            if (::strncmp(line, "VmRSS:", 6) == 0) {
                rssKb = ::strtol(line + 6, nullptr, 10);
                continue;
            }
            if (::strncmp(line, "VmHWM:", 6) == 0) {
                hwmKb = ::strtol(line + 6, nullptr, 10);
                break;
            }
        }
        ::fclose(f);
    }
    // F4-Z2: a sentinela NUNCA chega crua — «não medido» é o valor
    // honesto (o fopen falha em sandbox/CI sem /proc; nunca é um bug do
    // boot).
    if (rssKb >= 0 && hwmKb >= 0) {
        elog::info("boot: memoria (%s) — RSS=%ld kB pico=%ld kB", where,
                   rssKb, hwmKb);
    } else {
        elog::info("boot: memoria (%s) — RSS=não medido pico=não medido "
                   "(/proc/self/status indisponível)",
                   where);
    }
}

// arranca o backend (boot). 0.9.3 (REG-002/R-006): a CADEIA é
//   Oboe (primário — google/oboe 1.9.3: AAudio na API 27+ com fallback
//         OpenSL ES automático nos devices problemáticos como o Unisoc)
//   → AAudio direto (o fallback fixado: porta StartGate + close-no-errCb)
//   → AudioTrack (JNI — o fallback final de sempre)
//   → SEM SOM (o editor funciona; NUNCA crasha por causa do áudio).
// O arranque corre no INIT_WINDOW (a superfície já existe) — NUNCA no
// onResume (o padrão exato do tombstone da app antiga: onResume →
// startAudio direto; o RESUME desta engine só faz resume() do stream
// vivo, e o StartGate impede o arranque duplo em QUALQUER caso).
void audioBackendBoot() {
    g_audioOut.reset(audioout::createOboe());
    g_audioBackendReady = false;
    if (g_audioOut && g_audioOut->start(44100, 2)) {
        g_audioBackendReady = true;
        elog::info("audio: backend %s ATIVO (44100 Hz stereo pedidos — "
                   "o stream real manda e o misturador adapta)",
                   g_audioOut->name());
        return;
    }
    elog::warn("audio: Oboe recusou — fallback AAudio direto (porta R-006)");
    g_audioOut.reset(audioout::createAAudio());
    if (g_audioOut && g_audioOut->start(44100, 2)) {
        g_audioBackendReady = true;
        elog::info("audio: backend AAudio ATIVO (fallback 1)");
        return;
    }
    elog::warn("audio: AAudio recusou — FALLBACK AudioTrack (documentado)");
    g_audioOut.reset(audioout::createAudioTrack());
    if (g_audioOut && g_audioOut->start(44100, 2)) {
        g_audioBackendReady = true;
        elog::info("audio: backend AudioTrack ATIVO (fallback 2)");
        return;
    }
    elog::error("audio: NENHUM backend ligou (device sem áudio?) — o editor "
                "continua SEM SOM");
    g_audioOut.reset();
}

// troca o backend vivo (probe mandou fallback): para o atual, cria o novo
bool audioBackendSwitch(bool toAudioTrack) {
    if (!g_audioOut) {
        return false;
    }
    const char* from = g_audioOut->name();
    g_audioOut->stop();
    g_audioOut.reset(toAudioTrack ? audioout::createAudioTrack()
                                  : audioout::createOboe());
    if (g_audioOut && g_audioOut->start(44100, 2)) {
        g_audioBackendReady = true;
        elog::warn("audio: TROCA de backend %s -> %s (probe)", from,
                   g_audioOut->name());
        return true;
    }
    elog::error("audio: troca p/ %s FALHOU — sem som (o misturador segue)",
                toAudioTrack ? "AudioTrack" : "Oboe");
    g_audioOut.reset();
    g_audioBackendReady = false;
    return false;
}

// ---- PROBE DE ESTABILIDADE (Settings → diagnóstico): 50× start/stop +
// 10× pause/resume contra um backend FRESCO (nunca o vivo — o probe mata
// o stream de propósito); a tabela vai ao engine.log e a DECISÃO
// (shouldFallback) troca o backend vivo sozinha. 0.9.3: o probe corre
// contra o OBOE (o primário) — é a estabilidade DELE que decide a troca
// para AudioTrack ----------------------------------------------------------------
// ============================================================================
// 0.9.6 (G6 · R-017) — BENCHMARKS REAIS ======================================
//
// A máquina de fases corre DENTRO do frame (um passo por frame; os passos
// "instantâneos" constroem/medem e avançam no frame seguinte). A parte
// PURA (amostras/agregação/o bloco de 9 linhas/RSS/GLB de referência)
// vive em core/Bench — afervada pelo test_core; AQUI fica a orquestração
// que toca cena/import/probe — o caminho que o FASE 12.9 do c33_virtual
// repete no CI.
//
// P-02: fora do bench o custo é UM if por frame (phase==Idle retorna no
// topo do tick) — zero alocações, zero consultas, zero medições.
// ============================================================================
struct BenchRunner {
    enum class Phase : u8 {
        Idle = 0,   // nada em curso (o repo inteiro do frame é UM if)
        DefRun,     // ~10s a medir a cena default (a que estava aberta)
        BuildScene, // 1 frame: a cena bench (TICs fixos + mesh EMPACOTADO)
        Import,     // 1 frame: GLB de referência → importFile (TEMPO) + TIC
        BenchRun,   // ~10s a medir a cena bench (mesh importado)
        Texture,    // 1 frame: 512×512 pela MESMA compressão do pipeline
        Audio,      // 1 frame: o probe de sempre (device; host não mede)
        Finish,     // 1 frame: RSS/JNI/projeto + relatório no log + limpeza
        Done        // relatório pronto (Copiar no Diagnóstico)
    };
    Phase   phase = Phase::Idle;
    double  phaseT = 0.0;
    double  secs = 10.0;             // duração de CADA cena (harness encurta)
    std::vector<double> samples;     // fps (1/dt) da cena corrente
    bench::Report report{};
    std::vector<Handle> benchTics;   // os TICs da cena bench (p/ remover)
    DrawStats lastTotal{};           // mesma soma da statusLine do frame
};
BenchRunner g_bench;

// hooks do harness (FASE 12.9 — o c33_virtual encurta as cenas para o CI
// não dormir 20s; o PERCURSO é o mesmo, só a duração muda)
void benchTestHookSetSecs(double s) { g_bench.secs = s; }
bool benchTestHookDone() { return g_bench.phase == BenchRunner::Phase::Done; }
const bench::Report& benchTestHookReport() { return g_bench.report; }

static void benchStart() {
    if (g_bench.phase != BenchRunner::Phase::Idle &&
        g_bench.phase != BenchRunner::Phase::Done) {
        showToast("bench: já em curso");
        return;
    }
    bench::Report r{};
    std::snprintf(r.version, sizeof(r.version), "%s",
                  buildinfo::g_version);
    r.versionCode = buildinfo::g_versionCode;
    // arranques: as marcas do lifecycle deste processo (quem nunca saiu do
    // foreground não tem warm — o relatório DIZ "não medido")
    r.warmStartMs = bench::latestWarmMs();
    r.coldStartMs = bench::latestColdMs();
    g_bench.report = r;
    g_bench.samples.clear();
    g_bench.benchTics.clear();
    g_bench.phaseT = 0.0;
    g_bench.phase = BenchRunner::Phase::DefRun;
    elog::info("bench: início (cena default %.1fs · cena bench %.1fs · "
               "import+texturas+áudio no meio)", g_bench.secs, g_bench.secs);
    showToast("bench: a correr — não fechar a app");
}

// a cena bench (BuildScene): 8×8 TICs em grelha fixa (cubo PRIMITIVO = o
// mesh EMPACOTADO do engine — determinístico, zero I/O), já com o mesh
// importado a chegar na fase seguinte. Zero aleatoriedade.
static void benchBuildScene() {
    int made = 0;
    for (int iz = 0; iz < 8; ++iz) {
        for (int ix = 0; ix < 8; ++ix) {
            const Handle h = createTicFromPreset(
                g_scene, PresetKind::Mesh, &g_cubeMesh,
                g_renderer.litMaterial());
            if (!h.valid()) {
                continue;
            }
            Tic* t = g_scene.get(h);
            if (!t) {
                continue;
            }
            char nome[24];
            std::snprintf(nome, sizeof(nome), "bench%02d", iz * 8 + ix);
            t->name = nome;
            if (Transform3D* tr = t->getComponent<Transform3D>()) {
                tr->pos = Vec3{ (ix - 3.5f) * 2.5f, 0.0f,
                                (iz - 3.5f) * 2.5f };
            }
            g_bench.benchTics.push_back(h);
            ++made;
        }
    }
    elog::info("bench: cena bench construída (%d TICs, grelha 8×8, cubo "
               "empacotado)", made);
}

// o IMPORT de referência (Import): GLB determinístico (core/Bench) →
// cache dir → convert::importFile DE PRODUÇÃO (o mesmo do worker) com
// cronómetro → parse + gltfInstantiate: o TIC do mesh IMPORTADO entra na
// cena bench (é o "mesh importado" da linha 4 do relatório) e a escala
// do nó é lida do Transform3D REAL (round-trip 2.5 → report).
static void benchImportRef() {
    const std::string dir = storage::jniCacheDir();
    if (dir.empty()) {
        elog::warn("bench: import não medido — sem cache dir (ponte "
                   "indisponível)");
        return;   // importMs fica "não medido" (R-017: nunca inventa)
    }
    const std::string path = dir + "/benchref.glb";
    std::vector<u8> glb;
    bench::makeReferenceGlb(glb);
    if (!fileapi::writeAll(path, glb.data(), glb.size())) {
        elog::warn("bench: import não medido — falha ao escrever '%s' (%s)",
                   path.c_str(), fileapi::errnoText().c_str());
        return;
    }
    convert::Output out;
    convert::Stats stats;
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    if (!convert::importFile(path, "benchref.glb", *g_storage,
                             g_pipeline.get(), out, stats, err)) {
        elog::warn("bench: import FALHOU — %s", err.c_str());
        return;
    }
    const auto t1 = std::chrono::steady_clock::now();
    g_bench.report.importMs = bench::Measured{
        true, std::chrono::duration<double, std::milli>(t1 - t0).count() };
    // o TIC do mesh importado (o parse do MESMO container em memória; o
    // bindMesh é o GpuAssets REAL — o rebind de produção)
    GltfModel model;
    if (parseGlb(glb.data(), glb.size(), GltfBufferResolver{nullptr, 0},
                 model, err)) {
        GltfInstantiateCtx ctx;
        ctx.bindMesh = [](void*, const std::string& ref) -> Mesh* {
            return g_gpu.mesh(ref);
        };
        ctx.material = g_renderer.litMaterial();
        const Handle h = gltfInstantiate(g_scene, model, "assets/benchref",
                                         ctx);
        if (h.valid()) {
            g_bench.benchTics.push_back(h);
            if (const Tic* t = g_scene.get(h)) {
                if (const Transform3D* tr = t->getComponent<Transform3D>()) {
                    g_bench.report.importScale = bench::Measured{
                        true, static_cast<double>(tr->scale.x) };
                }
            }
            elog::info("bench: import %.0f ms · TIC instanciado "
                       "(escala lida do Transform3D: %.1f)",
                       g_bench.report.importMs.value,
                       g_bench.report.importScale.value);
        }
    } else {
        elog::warn("bench: parse do GLB de referência falhou — %s",
                   err.c_str());
    }
}

// o tamanho do projeto (Finish): stat REAL ficheiro a ficheiro (a
// interface statBytes — FsStorage = stat do SO, FakeStorage = bytes em
// memória p/ o harness); no SAF não há stat — o relatório diz "não medido"
static u64 benchProjectBytes() {
    if (!g_storage) {
        return 0;
    }
    u64 total = 0;
    const char* dirs[] = { Project::kDirScenes, Project::kDirMeshes,
                           Project::kDirTextures, Project::kDirSource,
                           Project::kDirAssets };
    for (const char* d : dirs) {
        std::vector<std::string> files;
        if (!g_storage->listDir(d, files)) {
            continue;
        }
        for (const std::string& f : files) {
            u64 sz = 0;
            if (g_storage->statBytes(std::string(d) + "/" + f, sz)) {
                total += sz;
            }
        }
    }
    std::vector<std::string> rootFiles;
    if (g_storage->listDir(".", rootFiles)) {
        for (const std::string& f : rootFiles) {
            u64 sz = 0;
            if (g_storage->statBytes(f, sz)) {
                total += sz;
            }
        }
    }
    return total;
}

static void benchCopyReport() {
    if (g_bench.phase != BenchRunner::Phase::Done) {
        showToast("bench: sem relatório — Correr bench primeiro");
        return;
    }
    const std::string text = bench::format(g_bench.report);
    if (storage::jniClipboardCopy(text.c_str())) {
        showToast("bench: relatório copiado");
        elog::info("bench: relatório copiado (%zu bytes)", text.size());
    } else {
        showToast("bench: clipboard indisponível");
    }
}

// o tick (chamado UMA vez por frame, logo após as contagens da cena — a
// MESMA soma da statusLine: st3d + stGrid + UI do frame anterior)
static void benchTick(f32 dt, const DrawStats& total) {
    if (g_bench.phase == BenchRunner::Phase::Idle) {
        return;   // P-02: o custo de não estar em bench é este if
    }
    g_bench.lastTotal = total;
    const double d = static_cast<double>(dt);
    switch (g_bench.phase) {
    case BenchRunner::Phase::DefRun:
        if (d > 0.0) {
            g_bench.samples.push_back(1.0 / d);
        }
        g_bench.phaseT += d;
        if (g_bench.phaseT >= g_bench.secs) {
            g_bench.report.def = bench::aggregate(g_bench.samples);
            g_bench.report.defVerts = bench::Measured{
                true, static_cast<double>(total.vertices) };
            g_bench.report.defDc = bench::Measured{
                true, static_cast<double>(total.drawCalls) };
            g_bench.phase = BenchRunner::Phase::BuildScene;
        }
        break;
    case BenchRunner::Phase::BuildScene:
        benchBuildScene();
        g_bench.phase = BenchRunner::Phase::Import;
        break;
    case BenchRunner::Phase::Import:
        benchImportRef();
        g_bench.samples.clear();
        g_bench.phaseT = 0.0;
        g_bench.phase = BenchRunner::Phase::BenchRun;
        break;
    case BenchRunner::Phase::BenchRun:
        if (d > 0.0) {
            g_bench.samples.push_back(1.0 / d);
        }
        g_bench.phaseT += d;
        if (g_bench.phaseT >= g_bench.secs) {
            g_bench.report.scene = bench::aggregate(g_bench.samples);
            g_bench.report.sceneVerts = bench::Measured{
                true, static_cast<double>(total.vertices) };
            g_bench.report.sceneDc = bench::Measured{
                true, static_cast<double>(total.drawCalls) };
            g_bench.phase = BenchRunner::Phase::Texture;
        }
        break;
    case BenchRunner::Phase::Texture: {
        // 512×512 determinístico (gradiente — zero aleatoriedade) pela
        // MESMA máquina do pipeline (HardwareCompressor global: ASTC se a
        // extensão existe, senão ETC2 — a escolha que o device faz)
        RawImage img;
        img.width = 512;
        img.height = 512;
        img.rgba.resize(512 * 512 * 4);
        for (u32 y = 0; y < 512; ++y) {
            for (u32 x = 0; x < 512; ++x) {
                const size_t i = (static_cast<size_t>(y) * 512 + x) * 4;
                img.rgba[i + 0] = static_cast<u8>(x >> 1);
                img.rgba[i + 1] = static_cast<u8>(y >> 1);
                img.rgba[i + 2] = static_cast<u8>((x ^ y) >> 1);
                img.rgba[i + 3] = 255;
            }
        }
        CompressedImage ci;
        std::string cerr;
        const auto t0 = std::chrono::steady_clock::now();
        if (g_hwCompressor.compress(img, ci, cerr)) {
            const auto t1 = std::chrono::steady_clock::now();
            g_bench.report.texMs = bench::Measured{
                true, std::chrono::duration<double, std::milli>(t1 - t0)
                          .count() };
            std::snprintf(g_bench.report.texFormat,
                          sizeof(g_bench.report.texFormat), "%s",
                          formatName(ci.format));
            elog::info("bench: textura %s em %.0f ms",
                       g_bench.report.texFormat,
                       g_bench.report.texMs.value);
        } else {
            elog::warn("bench: compressão falhou — %s", cerr.c_str());
        }
        g_bench.phase = BenchRunner::Phase::Audio;
        break;
    }
    case BenchRunner::Phase::Audio: {
#if defined(__ANDROID__)
        // device REAL (o APK): o MESMO probe do Settings (50+10 ciclos) —
        // a linha do relatório é a mesma medição, não uma repetição. A
        // guarda é de COMPILAÇÃO: o host/CI não tem device de áudio — o
        // probe aqui seria uma medição do stub, e o R-017 manda DIZER
        // "não medido" em vez de medir mentira
        {
            std::unique_ptr<audioout::Backend> probe(audioout::createOboe());
            const audioout::ProbeResult r =
                audioout::runProbe(probe.get(), 50, 10, 0);
            probe->stop();
            const u32 totalC = r.cycles + r.pauseCycles;
            const u32 okC = totalC - r.failures - r.pauseFailures;
            g_bench.report.audioOk = okC > totalC ? 0 : okC;
            g_bench.report.audioTotal = totalC;
            std::snprintf(g_bench.report.audioBackend,
                          sizeof(g_bench.report.audioBackend), "%s",
                          g_audioOut ? g_audioOut->name() : "?");
            elog::info("bench: áudio %u/%u ok (backend %s)",
                       g_bench.report.audioOk, g_bench.report.audioTotal,
                       g_bench.report.audioBackend);
        }
#else
        elog::info("bench: áudio não medido (host sem device de "
                   "áudio — o probe corre no aparelho)");
#endif
        g_bench.phase = BenchRunner::Phase::Finish;
        break;
    }
    case BenchRunner::Phase::Finish: {
        bench::Report& r = g_bench.report;
        const u64 rssKb = bench::readPeakRssKb();
        if (rssKb > 0) {
            r.rssPeakMb = bench::Measured{
                true, static_cast<double>(rssKb) / 1024.0 };
        }
        // device/Android/APK (JNI — uma chamada por bench; no host devolve
        // "" e a linha 1 diz "não medido" em vez de inventar um modelo)
        const std::string info = storage::jniBenchDeviceInfo();
        if (!info.empty()) {
            const auto field = [&info](const char* key) -> std::string {
                const std::string k = std::string(key) + "=";
                const size_t p = info.find(k);
                if (p == std::string::npos) {
                    return "";
                }
                const size_t s = p + k.size();
                const size_t e = info.find(';', s);
                return info.substr(s, e == std::string::npos
                                          ? std::string::npos
                                          : e - s);
            };
            const std::string dev = field("device");
            std::snprintf(r.device, sizeof(r.device), "%s", dev.c_str());
            r.sdk = std::atoi(field("sdk").c_str());
            const u64 apkBytes = std::strtoull(field("apkBytes").c_str(),
                                               nullptr, 10);
            if (apkBytes > 0) {
                r.apkMb = bench::Measured{
                    true, static_cast<double>(apkBytes) / (1024.0 * 1024.0) };
            }
            const std::string sha = field("apkSha");
            if (sha.size() >= 12) {
                std::snprintf(r.apkSha, sizeof(r.apkSha), "%.12s…",
                              sha.c_str());
                r.apkShaOk = bench::Measured{ true, 1.0 };
            }
        }
        const u64 projBytes = benchProjectBytes();
        if (projBytes > 0) {
            r.projMb = bench::Measured{
                true, static_cast<double>(projBytes) / (1024.0 * 1024.0) };
        }
        // o relatório no LOG (o dono cola do logcat se o clipboard falhar)
        const std::string block = bench::format(r);
        elog::info("bench: RELATÓRIO\n%s", block.c_str());
        // a cena bench SAI (o editor volta exatamente ao que era — a cena
        // default do dono nunca foi tocada; o .gmesh importado fica em
        // assets/ e é listado pelo seletor como qualquer import)
        for (Handle h : g_bench.benchTics) {
            g_scene.destroy(h);
        }
        g_bench.benchTics.clear();
        if (g_editor.selected.valid() && !g_scene.get(g_editor.selected)) {
            editor::clearSelection(g_editor);
        }
        g_bench.phase = BenchRunner::Phase::Done;
        showToast("bench: pronto — Copiar relatório no Diagnóstico");
        break;
    }
    case BenchRunner::Phase::Idle:
    case BenchRunner::Phase::Done:
        break;   // sem trabalho (o Copiar Relatório é puxado, não empurrado)
    }
}

void audioProbeRun() {
    elog::info("audio: probe a correr (50 ciclos + 10 pause/resume)...");
    std::unique_ptr<audioout::Backend> probe(audioout::createOboe());
    const audioout::ProbeResult r =
        audioout::runProbe(probe.get(), 50, 10, 0);
    probe->stop();
    const std::string table = audioout::probeTable(r, "oboe");
    elog::info("%s", table.c_str());
    if (r.shouldFallback() && g_audioOut && g_audioOut->ready() &&
        std::strcmp(g_audioOut->name(), "oboe") == 0) {
        audioBackendSwitch(true);
        showToast("audio: backend instavel — AudioTrack ATIVO");
    } else if (!r.shouldFallback()) {
        showToast("audio: estavel (probe ok)");
    } else {
        showToast("audio: probe falhou — ver engine.log");
    }
}

// play/stop de um AudioPlayer pelo MISTURADOR (o caminho ÚNICO: Play,
// preview, tyker play())
void audioPlayerStart(Tic& t) {
    AudioPlayer* au = t.getComponent<AudioPlayer>();
    if (!au || !au->hasClip()) {
        // 1.2.14 (Bloco B): o autoplay sem clip NUNCA mais é silêncio — a
        // linha honesta na Consola (edge-triggered; a chave do TIC)
        if (au != nullptr && au->autoplay) {
            char motivo[160];
            std::snprintf(motivo, sizeof(motivo),
                          "autoplay ligado SEM clip (atribua um na aba "
                          "Áudio ou no Inspector)");
            drawdiag::report(diagKeyOf(t.handle), t.name.c_str(), "Áudio",
                             motivo);
        }
        return;
    }
    const GiClip* clip = audioClipFor(au->clipPath);
    if (!clip) {
        showToast("clip de áudio não encontrado");
        char motivo[192];
        std::snprintf(motivo, sizeof(motivo),
                      "o clip «%s» não existe no projeto (importe-o na aba "
                      "Áudio)",
                      au->clipPath.c_str());
        drawdiag::report(diagKeyOf(t.handle), t.name.c_str(), "Áudio",
                         motivo);
        return;
    }
    drawdiag::report(diagKeyOf(t.handle), t.name.c_str(), "Áudio", nullptr);
    // posicional: a posição VIVA do TIC (o listener é a câmara)
    Vec3 pos{0.0f, 0.0f, 0.0f};
    if (const Transform3D* tr = t.getComponent<Transform3D>()) {
        pos = tr->pos;
    }
    au->voiceId = g_audioEngine.play(clip, au->loop, au->volume,
                                       au->pitch, au->bus);
    if (au->voiceId >= 0 && au->posicional) {
        g_audioEngine.setPosicional(au->voiceId, true, pos, au->raioInterno,
                                    au->raioExterno);
    }
    elog::info("audio: play '%s' no TIC '%s' (vol %.2f pitch %.2f%s)",
               au->clipPath.c_str(), t.name.c_str(), au->volume, au->pitch,
               au->posicional ? " posicional" : "");
}
void audioPlayerStop(Tic& t) {
    if (AudioPlayer* au = t.getComponent<AudioPlayer>()) {
        if (au->voiceId >= 0) {
            g_audioEngine.stop(au->voiceId);
            au->voiceId = -1;
        }
    }
}

// o PREVIEW do INSPECTOR (o botão "ouvir" do AudioPlayer): o Inspector
// (puro) só faz toggle do flag `previewing`; AQUI o main mapeia o flag ao
// misturador — o mesmo caminho do Play
void audioPreviewTick(Tic& t) {
    AudioPlayer* au = t.getComponent<AudioPlayer>();
    if (!au) {
        return;
    }
    if (au->previewing && au->voiceId < 0) {
        const GiClip* clip = audioClipFor(au->clipPath);
        if (!clip) {
            au->previewing = false;
            showToast("clip de áudio não encontrado");
            return;
        }
        au->voiceId = g_audioEngine.play(clip, au->loop, au->volume,
                                       au->pitch, au->bus);
        if (au->voiceId >= 0 && au->posicional) {
            if (const Transform3D* tr = t.getComponent<Transform3D>()) {
                g_audioEngine.setPosicional(au->voiceId, true, tr->pos,
                                            au->raioInterno, au->raioExterno);
            }
        }
        elog::info("audio: preview no TIC '%s' ('%s')", t.name.c_str(),
                   au->clipPath.c_str());
    } else if (!au->previewing && au->voiceId >= 0) {
        g_audioEngine.stop(au->voiceId);
        au->voiceId = -1;
    } else if (au->previewing && au->voiceId >= 0 &&
               !g_audioEngine.playing(au->voiceId)) {
        // fim natural do clip (sem loop): o botão volta a "ouvir"
        au->voiceId = -1;
        au->previewing = false;
    }
}

// ENTRAR em Play: autoplay liga (a regra do componente); SAIR: tudo para
void audioEnterPlay() {
    g_scene.forEachActive([&](Tic& t) {
        AudioPlayer* au = t.getComponent<AudioPlayer>();
        if (au && au->autoplay) {
            au->previewing = false;   // o Play manda; preview não
            audioPlayerStart(t);
        }
    });
}
void audioLeavePlay() {
    g_audioEngine.stopAll();
    g_scene.forEachActive([&](Tic& t) {
        if (AudioPlayer* au = t.getComponent<AudioPlayer>()) {
            au->voiceId = -1;
        }
    });
}

// listener = olho da câmara ATIVA (posicional atenua contra isto)
void audioUpdateListener() {
    Tic* camT = g_editor.playMode ? findActiveCameraTic(g_scene) : nullptr;
    if (camT) {
        if (const Transform3D* tr = camT->getComponent<Transform3D>()) {
            g_audioEngine.setListener(tr->pos);
        }
    } else {
        g_audioEngine.setListener(g_camera.eye());
    }
    // vozes posicionais seguem a POS VIVA dos TICs
    g_scene.forEachActive([&](Tic& t) {
        AudioPlayer* au = t.getComponent<AudioPlayer>();
        if (au && au->voiceId >= 0 && au->posicional) {
            if (const Transform3D* tr = t.getComponent<Transform3D>()) {
                g_audioEngine.setPosicional(au->voiceId, true, tr->pos,
                                            au->raioInterno, au->raioExterno);
            }
        }
    });
}

// ---- 0.8.11: GRAVAÇÃO (mic → .gi ADPCM) -------------------------------------
// DEVICE: AudioRecord (JNI) numa thread própria — PCM16 mono 44100 lido por
// read(short[]) blocking; STOP → writeGi ADPCM → audio/rec-<unix>.gi.
// HOST/CI: um "mic" SINTÉTICO (senoide 440 Hz) pela MESMA máquina de
// estados (thread + mutex + t0 + level) — o teste afera o wiring inteiro
// sem hardware (o caminho JNI compila só no build Android, que o CI
// assembleRelease verifica; o padrão do StorageBridge). O guard `on` mata
// o worker; o PCM viaja sob mutex.
#ifdef __ANDROID__
// worker do DEVICE: AudioRecord real (mic). A thread NASCE desanexada — o
// attach usa a VM registada pelo audioout::setVm (android_main corre antes
// de qualquer gravação ser possível). Falha de JNI = worker sai com log;
// o toggle devolve o estado limpo ao utilizador.
static void audioRecWorker(AudioRec& rec) {
    JNIEnv* env = nullptr;
    jint rc = 0;
    if (!g_audioVm) {
        elog::error("audio: gravacao sem VM registada");
        return;
    }
    rc = g_audioVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (rc == JNI_EDETACHED) {
        JavaVMAttachArgs args {};
        args.version = JNI_VERSION_1_6;
        args.name    = "goni-rec";
        rc = g_audioVm->AttachCurrentThread(&env, &args);
    }
    if (rc != JNI_OK || !env) {
        elog::error("audio: gravacao sem JNIEnv (rc=%d)", static_cast<int>(rc));
        return;
    }
    // getMinBufferSize(44100, CHANNEL_IN_MONO=16, ENCODING_PCM_16BIT=2)
    jclass arCls = env->FindClass("android/media/AudioRecord");
    if (!arCls || env->ExceptionCheck()) {
        env->ExceptionClear();
        elog::error("audio: AudioRecord não resolvida (RECORD_AUDIO concedida?)");
        return;
    }
    jmethodID getMin = env->GetStaticMethodID(
        arCls, "getMinBufferSize", "(III)I");
    jmethodID ctor = env->GetMethodID(
        arCls, "<init>", "(IIIII)V");
    jmethodID startRec = env->GetMethodID(arCls, "startRecording", "()V");
    jmethodID readM = env->GetMethodID(arCls, "read", "([SII)I");
    jmethodID stopM = env->GetMethodID(arCls, "stop", "()V");
    jmethodID relM = env->GetMethodID(arCls, "release", "()V");
    if (!getMin || !ctor || !startRec || !readM || !stopM || !relM) {
        env->ExceptionClear();
        elog::error("audio: métodos do AudioRecord não achados");
        return;
    }
    const jint minBuf = env->CallStaticIntMethod(
        arCls, getMin, static_cast<jint>(rec.sampleRate),
        16 /*CHANNEL_IN_MONO*/, 2 /*ENCODING_PCM_16BIT*/);
    if (env->ExceptionCheck() || minBuf <= 0) {
        env->ExceptionClear();
        elog::error("audio: getMinBufferSize devolveu %d", static_cast<int>(minBuf));
        return;
    }
    jobject rec_ = env->NewObject(arCls, ctor,
                                  1 /*MIC*/, static_cast<jint>(rec.sampleRate),
                                  16 /*MONO*/, 2 /*PCM16*/,
                                  minBuf * 4);
    if (env->ExceptionCheck() || !rec_) {
        env->ExceptionClear();
        elog::error("audio: NewObject AudioRecord FALHOU (permissao?)");
        return;
    }
    env->CallVoidMethod(rec_, startRec);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        elog::error("audio: startRecording FALHOU");
        env->CallVoidMethod(rec_, relM);
        return;
    }
    const jint kChunk = 2048;
    jshortArray arr = env->NewShortArray(kChunk);
    while (rec.on.load()) {
        const jint n = env->CallIntMethod(rec_, readM, arr, 0, kChunk);
        if (env->ExceptionCheck() || n < 0) {
            env->ExceptionClear();
            elog::error("audio: AudioRecord.read FALHOU (%d)", static_cast<int>(n));
            break;
        }
        if (n > 0) {
            jshort tmp[2048];
            env->GetShortArrayRegion(arr, 0, n, tmp);
            i16 peak = 0;
            {
                const std::lock_guard<std::mutex> lk(rec.mx);
                for (jint i = 0; i < n; ++i) {
                    rec.pcm.push_back(tmp[i]);
                    if (tmp[i] > peak) {
                        peak = tmp[i];
                    }
                }
            }
            rec.level.store(static_cast<f32>(peak) / 32768.0f);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    env->CallVoidMethod(rec_, stopM);
    env->CallVoidMethod(rec_, relM);
    env->ExceptionClear();
    env->DeleteLocalRef(arr);
    env->DeleteLocalRef(rec_);
}
#else
// worker do HOST/CI: o mic SINTÉTICO — senoide 440 Hz mono; a MESMA
// máquina de estados (append sob mutex + level do pico). Gera ~10× mais
// rápido que o tempo real para os testes serem rápidos.
static void audioRecWorker(AudioRec& rec) {
    double t = 0.0;
    const double dt = 1.0 / static_cast<double>(rec.sampleRate);
    const i16 kAmp = 12000;
    while (rec.on.load()) {
        i16 peak = 0;
        {
            const std::lock_guard<std::mutex> lk(rec.mx);
            for (int i = 0; i < 2205; ++i) {   // 50 ms de cada vez
                const double s = std::sin(t * 2.0 * 3.14159265358979 * 440.0);
                const i16 v = static_cast<i16>(s * kAmp);
                rec.pcm.push_back(v);
                if (v > peak) {
                    peak = v;
                }
                t += dt;
            }
        }
        rec.level.store(static_cast<f32>(peak) / 32768.0f);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
#endif

// o toggle do botão GRAVAR: arranca o worker; volta = STOP → o PCM vira
// .gi ADPCM no projeto (audio/rec-<unix>.gi) + catálogo + log do rácio
#ifdef __ANDROID__
// DEVICE: o mic pede a RECORD_AUDIO runtime (VvActivity.ensureMicPermission
// — o diálogo abre na 1ª vez; o dono re-toca GRAVAR e segue). Sem a ponte =
// gravação desligada com log (o resto do áudio segue)
static bool audioMicGranted() {
    return storage::jniEnsureMicPermission();
}
#else
// HOST/CI: o mic é SINTÉTICO — sem modelo de permissões (a PONTE real é
// aferida à parte, contra o fake JNI)
static bool audioMicGranted() {
    return true;
}
#endif
void audioRecordToggle() {
    if (!g_audioRec.on.load()) {
        if (!g_storage) {
            showToast("sem projeto (gravacao guarda no projeto)");
            return;
        }
        if (!audioMicGranted()) {
            showToast("conceda o microfone e toque Gravar de novo");
            elog::info("audio: gravacao a espera da permissao do mic");
            return;
        }
        {
            const std::lock_guard<std::mutex> lk(g_audioRec.mx);
            g_audioRec.pcm.clear();
        }
        g_audioRec.on.store(true);
        g_audioRec.secs.store(0);
        g_audioRec.level.store(0.0f);
        g_audioRec.t0 = std::chrono::steady_clock::now();
        g_audioRec.th = std::thread(audioRecWorker, std::ref(g_audioRec));
        elog::info("audio: gravacao ARRANCA (mic 44100 Hz mono → ADPCM)");
        showToast("a gravar...");
        return;
    }
    // ---- STOP: PCM → .gi ---------------------------------------------------
    g_audioRec.on.store(false);
    if (g_audioRec.th.joinable()) {
        g_audioRec.th.join();
    }
    std::vector<i16> pcm;
    {
        const std::lock_guard<std::mutex> lk(g_audioRec.mx);
        pcm.swap(g_audioRec.pcm);
    }
    const double secs = std::chrono::duration<double>(
                            std::chrono::steady_clock::now() - g_audioRec.t0)
                            .count();
    g_audioRec.level.store(0.0f);
    if (pcm.size() < 256) {
        showToast("gravacao curta demais (ignorada)");
        elog::warn("audio: gravacao com %zu amostras — ignorada", pcm.size());
        return;
    }
    GiWriteIn wi;
    wi.codec = GiCodec::Adpcm;
    wi.sampleRate = g_audioRec.sampleRate;
    wi.channels = 1;
    wi.frames = pcm.size();
    wi.pcm16 = pcm.data();
    wi.name = "rec";
    std::vector<u8> gi;
    std::string err;
    if (!writeGi(wi, gi, err)) {
        showToast("gravacao falhou (engine.log)");
        elog::error("audio: writeGi da gravacao FALHOU — %s", err.c_str());
        return;
    }
    char rel[48];
    std::snprintf(rel, sizeof(rel), "audio/rec-%lld.gi",
                  static_cast<long long>(std::time(nullptr)));
    g_storage->makeDirs("audio");
    if (!g_storage->writeBytes(rel, gi.data(), gi.size())) {
        showToast("falha ao gravar o clip no projeto");
        elog::error("audio: gravacao de %s FALHOU", rel);
        return;
    }
    refreshAudioCatalog();
    // o rácio: PCM16 cru (o "custo" sem codec) vs o .gi final — 4:1 é o
    // contrato do ADPCM (a linha exigida no log)
    const double raw = static_cast<double>(pcm.size()) * 2.0;
    const double ratio = gi.size() > 0 ? raw / static_cast<double>(gi.size())
                                       : 0.0;
    elog::info("audio: gravado %.1fs (%zu amostras) → %s (%zu B, ratio=%.1fx "
               "ADPCM 4:1 vs PCM16)",
               secs, pcm.size(), rel, gi.size(), ratio);
    char msg[96];
    std::snprintf(msg, sizeof(msg), "gravado: %.1fs", secs);
    showToast(msg);
}

// o frame() alimenta o temporizador (o worker não mexe em atomics de UI)
void audioRecTick() {
    if (g_audioRec.on.load()) {
        g_audioRec.secs.store(static_cast<int>(std::chrono::duration<double>(
            std::chrono::steady_clock::now() - g_audioRec.t0).count()));
    }
}

// ---- 0.8.10: IMPORT JOB (cópia streaming + conversão em THREAD) -----------
// O import de 500 MB NUNCA mais corre no frame loop: a cópia por chunks +
// a conversão vivem numa THREAD própria; o frame() desenha o OVERLAY de
// progresso (nome, bytes/total, barra) com botão CANCELAR; o FINALIZE
// (catálogo, diálogo "aplicar ao TIC?") corre no frame() quando o job
// sinaliza done — só a thread principal toca na cena/UI/GL. A RAM de pico
// do job é um chunk (6 MB) + um range + um CompressedImage — nunca a fonte.
struct ImportJob {
    std::thread worker;
    std::atomic<bool> active{false};   // job a correr (overlay visível)
    std::atomic<bool> done{false};     // worker terminou (join no main)
    std::atomic<bool> cancel{false};   // botão cancelar (o job observa)
    std::atomic<u64> bytesDone{0};
    std::atomic<u64> bytesTotal{0};
    // resultado — SÓ o worker escreve; o main lê APÓS done==true
    convert::Output out;
    convert::Stats stats;
    zip::ExtractStats zipStats;        // modo extract
    int  mode = 0;                     // 0=import; 1=EXTRACT (archive)
    std::string destDir;               // "extracted/<nome>" (modo 1)
    std::string err;
    std::string fileName;   // p/ o overlay e o diálogo
} g_importJob;

// ---- 0.10-M HOTFIX P0 — O JOB DO EXPAND (lotes por frame) ------------------
// A cura (a) do dono: o expand INTEIRO no frame do finalize travava a UI
// (importJobFinish corre na thread da UI — criar+configurar+ligar N TICs
// de uma vez com blockHull+matBindsOf por peça = ANR no city e pior num
// modelo grande). O job mantém o GltfExpandBatch vivo ENTRE frames; o
// frame corre UM tick no PONTO SEGURO (o mesmo do importJobFinish) e o
// overlay mostra o progresso (done/total) com o cancelamento limpo.
// O finalize (composeWorlds + fit + seleção + toast) corre no frame em
// que a última tick acaba — o MESMO estado final do caminho de sempre.
// O job é DONO das cópias dos registos/refs (o g_importJob.out pode ser
// sobreposto por um import novo — o guard do lançamento recusa import
// com o expand a correr, mas a cópia é a defesa barata: ~200 KB a 2000).
struct ExpandJob {
    bool active = false;               // SÓ a thread da UI toca (sem átomos)
    GltfExpandBatch batch;
    std::vector<convert::Output::NodeOut> nodes;   // A CÓPIA (dono)
    std::vector<std::string> refs;                 // A CÓPIA (dono)
    // F1 (ANIM-IMPORT): o .gm do modelo (clips+esqueleto) — o FINALIZE
    // ata-o ao TIC da peça skinada (gltfExpandAttachAnim — BACKLOG
    // 0.10-A (2): os clips deixam de ficar órfãos no import expandido)
    std::string animRel;
    std::string fileName;   // o nome da fonte (o log do attach diz)
} g_expandJob;

// progresso do job (chamado na THREAD do job): atualiza os atómicos e
// devolve false quando o utilizador cancelou
bool importJobProgress(void* user, u64 doneBytes, u64 totalBytes) {
    ImportJob* job = static_cast<ImportJob*>(user);
    job->bytesDone.store(doneBytes);
    job->bytesTotal.store(totalBytes);
    return !job->cancel.load();
}

// 0.10.6 (SAF-SEAM) — A LINHA «bytes/total» DO OVERLAY DE IMPORT, EXTRAÍDA
// em função PURO com NOME (o padrão applyImportedAssetToSelectedTic: o
// MESMO código corre no device e na suíte). O CONTRATO da spec:
//   • o total vem do length do BRIDGE (os atómicos do job — a ponte
//     worker→UI); length=0 (o bridge AINDA não anunciou, ou o provider
//     mentiu no tamanho) com a fonte NÃO vazia → «copiando… N B» (os
//     bytes que JÁ correram) — quando o valor REAL chega, MUDA para a
//     fração;
//   • NUNCA «0 / 0»: a linha de sempre dividia por MB e um total
//     sub-megabyte (o cut reporta TRIÂNGULOS; o assembly, bytes de
//     SAÍDA; a cópia, bytes da fonte — unidades mistas de sempre)
//     arredondava para «0 / 0 MB» e o dono via 0/0 num import de 29 MB
//     A CORRER (o cut do city: 72k «unidades» → 0 MB durante MINUTOS).
//     Totais < 1 MB mostram-se em B (nunca zero à direita do «/»); sem
//     total, «copiando…» com o contador.
std::string importOverlayBytesText(u64 doneB, u64 totalB) {
    char buf[64];
    if (totalB == 0) {
        // length=0: a fonte é REAL (o job corre) — o contador é o que HÁ
        if (doneB == 0) {
            std::snprintf(buf, sizeof(buf), "a copiar...");
        } else {
            std::snprintf(buf, sizeof(buf), "copiando... %llu B",
                          static_cast<unsigned long long>(doneB));
        }
        return std::string(buf);
    }
    if (totalB < 1024ull * 1024ull) {
        // total conhecido mas sub-MB: BYTES (a divisão de MB mentia «0/0»)
        std::snprintf(buf, sizeof(buf), "%llu / %llu B",
                      static_cast<unsigned long long>(doneB),
                      static_cast<unsigned long long>(totalB));
        return std::string(buf);
    }
    std::snprintf(buf, sizeof(buf), "%llu / %llu MB",
                  static_cast<unsigned long long>(doneB / (1024ull * 1024ull)),
                  static_cast<unsigned long long>(totalB / (1024ull * 1024ull)));
    return std::string(buf);
}

// lança o job (chamado pelo browserImportFile no toque do utilizador).
// false = já há um job a correr (não relança — o overlay é modal)
bool importJobStart(const fileapi::DirEntry& e) {
    if (g_importJob.active.load()) {
        return false;
    }
    // 0.10-M HOTFIX P0 (a cura (d) — a reentrância): com o expand a correr
    // NENHUM import arranca (o worker novo escreveria g_importJob.out e a
    // cena mudaria por baixo do lote) — honesto no toast + no log
    if (g_expandJob.active) {
        showToast("expansao em curso — espera ou cancela no overlay");
        elog::warn("import: recusado — o job do expand (em lotes) está a "
                   "correr; cancela no overlay ou espera o fim");
        return false;
    }
    if (!g_storage) {
        return false;
    }
    std::string safe = e.name;
    for (char& ch : safe) {
        if (ch == '/' || ch == '\\' || ch == ':') ch = '_';
    }
    g_importJob.mode = 0;
    g_importJob.fileName = e.name;   // NO GLOBAL (o local morria — o nome do
                                     // overlay e o "largar fonte" liam vazio)
    // 0.9.6.4 (GRUPO A) — A ORDEM IMPORTA: done=false ANTES de active=true.
    // A ordem antiga (active primeiro) deixava uma janela em que o frame
    // via active=true com done STALADO (true de um job antigo) e corria o
    // importJobFinish — o JOIN de um worker RECÉM-NASCIDO: a UI BLOQUEAVA
    // à espera do import inteiro (500 MB!) e finalizava com resultados
    // AINDA NÃO ESCRITOS. Com done primeiro, um frame na janela vê
    // active=false e segue — o finalize só acontece com o done NOVO.
    g_importJob.done.store(false);
    g_importJob.active.store(true);
    g_importJob.cancel.store(false);
    g_importJob.bytesDone.store(0);
    g_importJob.bytesTotal.store(0);
    ProjectStorage* st = g_storage.get();
    TexturePipeline* pipe = g_pipeline.get();
    const std::string srcPath = e.path;
    const std::string srcName = safe;
    // 0.10-M (EXT) — o modo do import capturado NO LANÇAMENTO (o setting
    // pode mudar durante o job; o job corre com o que o dono escolheu)
    const bool expandNodes = g_expandNodes;
    g_importJob.err.clear();
    g_importJob.worker = std::thread([st, pipe, srcPath, srcName,
                                      expandNodes]() {
        // cópia do estado do job para o LOCAL (o g_importJob fica estável
        // para o progresso em atómicos; o resultado escreve-se no fim)
        convert::Output out;
        convert::Stats stats;
        std::string err;
        convert::importFile(srcPath, srcName, *st, pipe, out, stats, err,
                            &importJobProgress, &g_importJob, expandNodes);
        g_importJob.out = std::move(out);
        g_importJob.stats = stats;
        g_importJob.err = std::move(err);
        g_importJob.done.store(true);
    });
    elog::info("import: job iniciado '%s' (thread própria — progresso no "
               "overlay)", e.path.c_str());
    return true;
}

// 0.8.10 — ARCHIVE: o toque num .zip/.rar lança a EXTRAÇÃO (passo 1 de 2).
// RAR: sem unrar vendido (licença) → erro LEGÍVEL "usa .zip" (a tabela de
// decisões vive no RELATÓRIO 0.8.10). ZIP: extrai STREAMING para
// extracted/<nome>/ no projeto — nada é convertido neste passo.
bool browserExtractArchive(const fileapi::DirEntry& e) {
    if (!g_storage || e.isDir) {
        return false;
    }
    const size_t dot = e.name.rfind('.');
    std::string ext = dot == std::string::npos ? "" : e.name.substr(dot + 1);
    for (char& c : ext) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    if (ext != "zip") {
        char msg[96];
        std::snprintf(msg, sizeof(msg),
                      "rar: formato não suportado ainda — usa .zip");
        showToast(msg);
        elog::warn("archive: '%s' — RAR sem decoder (licenca unrar); usa "
                   ".zip (a decisao esta no relatorio)", e.path.c_str());
        return false;
    }
    if (g_importJob.active.load()) {
        showToast("import ja em curso...");
        return false;
    }
    // 0.10-M HOTFIX P0 (a cura (d)): o extract também respeita o expand
    if (g_expandJob.active) {
        showToast("expansao em curso — espera ou cancela no overlay");
        return false;
    }
    std::string safe = e.name;
    for (char& ch : safe) {
        if (ch == '/' || ch == '\\' || ch == ':') ch = '_';
    }
    const std::string stem = convert::stemOf(safe);
    const std::string dest = std::string("extracted/") + stem;
    ProjectStorage* st = g_storage.get();
    const std::string srcPath = e.path;
    g_importJob.mode = 1;
    g_importJob.destDir = dest;
    g_importJob.fileName = e.name;
    g_importJob.active.store(true);
    g_importJob.done.store(false);
    g_importJob.cancel.store(false);
    g_importJob.bytesDone.store(0);
    g_importJob.bytesTotal.store(0);
    g_importJob.err.clear();
    g_importJob.worker = std::thread([st, srcPath, dest]() {
        zip::ExtractStats zs;
        std::string err;
        zip::extractArchive(srcPath, *st, dest, zs, err,
                            &importJobProgress, &g_importJob);
        g_importJob.zipStats = zs;
        g_importJob.err = std::move(err);
        g_importJob.done.store(true);
    });
    elog::info("archive: job de extracao iniciado '%s' → %s (thread "
               "propria; NADA converte neste passo)", e.path.c_str(),
               dest.c_str());
    return true;
}

// ---- 0.10-M HOTFIX P0 · O CICLO DE VIDA DO JOB DO EXPAND -------------------
// O gancho POR PEÇA (o MESMO conteúdo do pós-instantiate de sempre, agora
// por peça dentro do lote): (1) o auto-bind da grade INTEIRA dos materiais
// do GTB1 (TEXTURAS-MULTIMAT — o material 0 nos campos de sempre, os
// extras no matExtraTex); (2) o auto-tex da peça de 1 material (o caminho
// TEXTURAS-VINCULA — o manual do dono nunca é sobrescrito; a peça sem
// GTB1 segue honesta). TICs recém-nascidos — nada a limpar aqui.
static void expandJobPerPiece(Scene& scene, Handle h, void* /*user*/) {
    Tic* t = scene.get(h);
    MeshRenderer* mr = t ? t->getComponent<MeshRenderer>() : nullptr;
    if (!mr || mr->meshPath.empty()) {
        return;
    }
    // (1) a grade dos N materiais do GTB1 da peça (a sonda para no false)
    mr->matExtraTex.clear();
    std::string binds[MeshRenderer::kMeshTexSlots];
    u32 mi = 0;
    while (mi < 64u && g_gpu.matBindsOf(mr->meshPath, mi, binds)) {
        if (mi == 0) {
            for (u32 s = 0; s < MeshRenderer::kMeshTexSlots; ++s) {
                if (!binds[s].empty()) {
                    mr->texSlotRef(s) = binds[s];
                }
            }
        } else {
            for (u32 s = 0; s < MeshRenderer::kMeshTexSlots; ++s) {
                mr->matExtraTex.push_back(binds[s]);
            }
        }
        ++mi;
    }
    // 0.12-Y (3.Y-C): O BIND AUTO dos slots VAZIOS pela EXTRAÇÃO NOVA (a
    // pasta assets/<stem>/textures/ — os 5 slots do material; a grade do
    // GTB1 pode não os ter, a extração TEM). O caminho é a verdade — o
    // Texture* entra quando a cache GPU o tem (o draw usa o ponteiro).
    if (&g_resources != nullptr) {
        for (u32 s = 0; s < MeshRenderer::kMeshTexSlots; ++s) {
            std::string& slot = mr->texSlotRef(s);
            if (!slot.empty()) {
                continue;
            }
            const std::string rel = g_resources.meshTexSlotFor(mr->meshPath,
                                                               static_cast<int>(s));
            if (rel.empty()) {
                continue;
            }
            slot = rel;
            if (s == 0 && mr->texPath.empty()) {
                mr->texPath = rel;
                mr->texture = g_gpu.texture(rel);
            }
        }
    }
    // (2) o auto-tex da peça de 1 material (binds do BlockMesh aberto pelo
    // blockHull do configure — o MESMO bloco que o render vai desenhar)
    if (!mr->texPath.empty()) {
        return;   // a grade já vinculou o baseColor — o manual não existe
                  // aqui (recém-nascido), mas o guard é o mesmo de sempre
    }
    const BlockMesh* bm = g_gpu.blockMeshIfOpen(mr->meshPath);
    if (bm == nullptr || bm->binds().empty()) {
        return;
    }
    std::string rel;
    for (const GMeshMatBind& b : bm->binds()) {
        if (b.materialIndex == 0) {
            rel = b.tex[kBindBaseColor];
            break;
        }
    }
    if (rel.empty()) {
        return;
    }
    if (bm->materials().size() <= 1) {
        if (const Texture* tex = g_gpu.texture(rel)) {
            mr->texPath = rel;
            mr->texture = tex;
            elog::info("textura: vinculada '%s' slot baseColor -> %s (auto "
                       "do import)",
                       t->name.c_str(), rel.c_str());
        } else {
            elog::warn("textura: '%s' slot baseColor (%s) SEM ficheiro — o "
                       "TIC fica sem (reimporta)",
                       t->name.c_str(), rel.c_str());
        }
    }
}

// o ARRANQUE (o importJobFinish chama — a thread da UI): copia os
// registos/refs (o job é DONO — o g_importJob.out pode ser sobreposto),
// monta o ctx do blockHull (o MESMO binder do caminho de sempre) e arma o
// lote; o progresso/overlay/cancel correm por frame a partir daqui
void expandJobStart(const convert::Output& out) {
    g_expandJob.nodes = out.expandNodes;
    g_expandJob.refs = out.meshes;
    g_expandJob.animRel = out.anim;   // F1: o .gm ata-se no finalize
    g_expandJob.fileName = g_importJob.fileName;
    static GltfInstantiateCtx ictx;   // os ponteiros do batch vivem além
    ictx.user = &g_gpu;
    ictx.bindMesh = [](void* user, const std::string& ref) -> Mesh* {
        // blockHull: abre a peça pela TABELA (zero dados) + cria o hull de
        // bounds — o blockRebind do ponto seguro do PRÓXIMO frame liga o
        // BlockMesh* ao MeshRenderer (este frame ainda corre com o
        // blocks==null dos TICs recém-nascidos)
        return static_cast<GpuAssets*>(user)->blockHull(ref);
    };
    ictx.material = g_renderer.litMaterial();
    g_expandJob.batch =
        GltfExpandBatch::start(g_scene, g_expandJob.nodes, g_expandJob.refs,
                               ictx);
    g_expandJob.batch.perPiece = &expandJobPerPiece;
    g_expandJob.batch.perPieceUser = nullptr;
    g_expandJob.active = true;
    elog::info("import: EXPANDIDO em lotes — %u peça(s) (%u por frame, "
               "progresso no overlay; cancelar aí)%s",
               g_expandJob.batch.total(), kGltfExpandBatchTics,
               g_importJob.stats.expandLimited > 0
                   ? " — LIMITE atingido (o resto ficou fora)"
                   : "");
}

// o FINALIZE (a última tick acabou): o fit único + a composição + a
// seleção + o toast/log (o MESMO conteúdo do caminho síncrono de sempre;
// o aviso do LIMITE entra no toast — nunca silencioso)
static void expandJobFinalize() {
    const std::vector<Handle>& created = g_expandJob.batch.handles();
    const std::vector<convert::Output::NodeOut>& nodes = g_expandJob.nodes;
    // o FIT único (o MESMO alvo do applyAssetPick 0.8.9): a caixa do
    // modelo INTEIRO em mundo (união das PEÇAS transformadas) define o
    // fator — aplicado a CADA TIC novo como pos*=s e scale*=s (a
    // translação FORA do TRS faz o conjunto encolher NO SÍTIO; o resto da
    // cena NÃO é tocado — só os handles que ACABARAM de nascer)
    if (!created.empty()) {
        Vec3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
        for (const Handle h : created) {
            const Tic* owner = g_scene.get(h);
            const MeshRenderer* mr =
                owner ? owner->getComponent<MeshRenderer>() : nullptr;
            // o BlockMesh da PEÇA pelo meshPath (a abertura do binder JÁ
            // deixou o BlockMesh no mapa do GpuAssets — é ELE que tem o
            // AABB do meta)
            const BlockMesh* bm =
                mr ? (mr->blocks ? mr->blocks
                                 : g_gpu.blockMeshIfOpen(mr->meshPath))
                   : nullptr;
            const Transform3D* tr =
                owner ? owner->getComponent<Transform3D>() : nullptr;
            if (!bm || !tr) {
                continue;
            }
            const Vec3 lo = bm->boundsMin();
            const Vec3 hi = bm->boundsMax();
            const Vec3 corn[8] = {
                {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z},
                {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z},
                {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z},
                {lo.x, hi.y, hi.z}, {hi.x, hi.y, hi.z}};
            for (const Vec3& c : corn) {
                const Vec3 w{
                    tr->world.m[0] * c.x + tr->world.m[4] * c.y +
                        tr->world.m[8] * c.z + tr->world.m[12],
                    tr->world.m[1] * c.x + tr->world.m[5] * c.y +
                        tr->world.m[9] * c.z + tr->world.m[13],
                    tr->world.m[2] * c.x + tr->world.m[6] * c.y +
                        tr->world.m[10] * c.z + tr->world.m[14]};
                mn.x = (std::min)(mn.x, w.x);
                mn.y = (std::min)(mn.y, w.y);
                mn.z = (std::min)(mn.z, w.z);
                mx.x = (std::max)(mx.x, w.x);
                mx.y = (std::max)(mx.y, w.y);
                mx.z = (std::max)(mx.z, w.z);
            }
        }
        const Vec3 ext{mx.x - mn.x, mx.y - mn.y, mx.z - mn.z};
        const f32 maior =
            ext.x > ext.y ? (ext.x > ext.z ? ext.x : ext.z)
                          : (ext.y > ext.z ? ext.y : ext.z);
        f32 s = 1.0f;
        if (maior > 1e-6f && std::isfinite(maior)) {
            s = editor::kImportTargetSize / maior;
            if (!std::isfinite(s) || s <= 0.0f) {
                s = 1.0f;   // defesa: geometria absurda = sem fit
            }
        }
        if (s != 1.0f) {
            for (size_t i = 0; i < created.size() && i < nodes.size(); ++i) {
                // 0.10-M HOTFIX (f): a escala SÓ nas RAÍZES — os filhos
                // têm TRS LOCAL e seguem o pai (escalar todos compunha s²
                // na profundidade)
                if (nodes[i].parentRec >= 0) {
                    continue;
                }
                Tic* owner = g_scene.get(created[i]);
                Transform3D* tr =
                    owner ? owner->getComponent<Transform3D>() : nullptr;
                if (tr) {
                    tr->pos = Vec3{tr->pos.x * s, tr->pos.y * s,
                                   tr->pos.z * s};
                    tr->scale = Vec3{tr->scale.x * s, tr->scale.y * s,
                                     tr->scale.z * s};
                    tr->updateWorld();
                }
            }
            // os filhos seguem o pai: recomps os mundos pela cadeia
            gltfExpandComposeWorlds(nodes, created, g_scene);
        }
        // o 1º TIC selecionado (o dono VÊ a sub-árvore no inspector)
        editor::selectTic(g_editor, created[0]);
    }
    if (g_importJob.stats.expandLimited > 0) {
        char wmsg[160];
        std::snprintf(wmsg, sizeof(wmsg),
                      "expandido: %u TIC(s) — LIMITE (%u peça(s) fora)",
                      static_cast<unsigned>(created.size()),
                      g_importJob.stats.expandLimited);
        showToast(wmsg);
        elog::warn("import: EXPANDIDO — LIMITE %u atingido (%u peça(s) "
                   "ficaram FORA; agrupa o glTF ou importa em partes)",
                   convert::kGmeshV3ExpandMaxTics,
                   g_importJob.stats.expandLimited);
    } else {
        char emsg[128];
        std::snprintf(emsg, sizeof(emsg), "expandido: %u TIC(s) na cena",
                      static_cast<unsigned>(created.size()));
        showToast(emsg);
    }
    // ---- F1 (ANIM-IMPORT) · O ATTACH DO .gm NO EXPANDIDO (0.10-A (2)) ----
    // Os clips+esqueleto deixam de ficar ÓRFÃOS: o TIC da PEÇA SKINADA
    // recebe-os pelo gltfExpandAttachAnim (o MESMO attachGAnim do apply do
    // merge — o CALLBACK lê o BlockMesh da peça pelo meshPath: o meta
    // flags&1 diz «skinada»). Sem peça skinada: os clips do root vão ao
    // 1.º TIC. O cancelamento do job MORRE AQUI: o attach só corre no
    // finalize (as peças existem TODAS — o batch acabou).
    if (!g_expandJob.animRel.empty() && g_storage) {
        // o callback: o TIC tem MeshRenderer com .gmesh skinado (o BlockMesh
        // aberto pelo blockHull do configure — ou o mapa do GpuAssets)
        struct SkinnedCb {
            static bool check(void* /*user*/, Scene& scene, Handle h) {
                Tic* t = scene.get(h);
                const MeshRenderer* mr =
                    t ? t->getComponent<MeshRenderer>() : nullptr;
                if (mr == nullptr || mr->meshPath.empty()) {
                    return false;
                }
                const BlockMesh* bm =
                    mr->blocks ? mr->blocks
                               : g_gpu.blockMeshIfOpen(mr->meshPath);
                return bm != nullptr && bm->skinned();
            }
        };
        std::vector<u8> gmb;
        if (g_storage->readBytes(g_expandJob.animRel, gmb) &&
            !gmb.empty()) {
            GAnimFile anim;
            std::string aerr;
            if (readGAnim(gmb.data(), gmb.size(), anim, aerr)) {
                const Handle animTic = gltfExpandAttachAnim(
                    g_scene, created, anim, &SkinnedCb::check, nullptr);
                if (animTic.valid()) {
                    const Tic* at = g_scene.get(animTic);
                    showToast("clips importados (timeline)");
                    elog::info(
                        "import: EXPANDIDO — %u clip(s)/%u joint(s) de %s "
                        "ATADOS ao TIC '%s' (o BACKLOG 0.10-A (2) fechou: o "
                        "expand deixa de deixar os clips órfãos)",
                        static_cast<u32>(anim.clips.size()),
                        static_cast<u32>(anim.joints.size()),
                        g_expandJob.animRel.c_str(),
                        at ? at->name.c_str() : "?");
                } else if (!anim.clips.empty() || !anim.joints.empty()) {
                    elog::warn(
                        "import: EXPANDIDO — o .gm %s não achou TIC para o "
                        "attach (peças sem pele e sem TIC válido)",
                        g_expandJob.animRel.c_str());
                }
            } else {
                elog::warn("import: EXPANDIDO — o .gm %s não relê (%s)",
                           g_expandJob.animRel.c_str(), aerr.c_str());
            }
        }
    }
    elog::info("import: EXPANDIDO — %u TIC(s) criados em lotes de %u (um "
               "por nó com mesh; nomes do glTF; sub-árvore real — sub-TICs "
               "com TRS local; culling por TIC pelos blocos)",
               static_cast<unsigned>(created.size()),
               kGltfExpandBatchTics);
}

// O TICK DO FRAME (o ponto seguro chama — o MESMO sítio do
// importJobFinish): UM lote por frame; o overlay mostra o progresso; o
// cancel do overlay limpa (os TICs criados MORREM — a cena fica como
// estava); a última tick corre o finalize no MESMO frame
void expandJobTick() {
    if (!g_expandJob.active) {
        return;
    }
    if (g_importJob.cancel.load()) {
        // o cancelamento LIMPO (a cura do dono): os TICs já nascidos
        // saem (ordem inversa — os filhos primeiro); a cena fica COMO
        // ESTAVA e o toast diz a verdade
        const u32 born = g_expandJob.batch.done();
        g_expandJob.batch.cancel();
        g_expandJob.active = false;
        g_importJob.cancel.store(false);
        showToast("expansão cancelada (a cena ficou como estava)");
        elog::info("import: expandir em sub-TICs CANCELADO — %u TIC(s) "
                   "recém-nascido(s) removido(s) (a cena limpa)",
                   born);
        return;
    }
    const bool doneNow = g_expandJob.batch.tick();
    if (doneNow) {
        expandJobFinalize();
        g_expandJob.active = false;
        g_expandJob.nodes.clear();
        g_expandJob.refs.clear();
        g_expandJob.animRel.clear();
        g_expandJob.fileName.clear();
    }
}

// FINALIZE no frame(): join + catálogo + diálogo aplicar/toast honesto
void importJobFinish() {
    if (g_importJob.worker.joinable()) {
        g_importJob.worker.join();
    }
    g_importJob.active.store(false);
    const bool canceled = g_importJob.stats.canceled;
    const std::string& err = g_importJob.err;
    if (canceled) {
        showToast("import cancelado");
        elog::info("import: cancelado pelo utilizador (sem estado parcial)");
        return;
    }
    if (g_importJob.mode == 1) {
        // ---- EXTRACT (passo 1 de 2): pasta com ficheiros CRUS, zero
        // conversão; o browser ABRE a pasta (o passo 2 — importar — é
        // manual, pelo fluxo de sempre)
        const zip::ExtractStats& zs = g_importJob.zipStats;
        g_importJob.mode = 0;
        if (!err.empty()) {
            showToast("extracao falhou (causa no engine.log)");
            elog::error("archive: extracao FALHOU — %s", err.c_str());
            return;
        }
        char msg[96];
        std::snprintf(msg, sizeof(msg), "extraido: %u ficheiro(s) crus",
                      zs.files);
        showToast(msg);
        elog::info("archive: extraido %u ficheiro(s) para %s (%u zip-slip "
                   "rejeitado(s), %u aninhado(s) ignorado(s))",
                   zs.files, g_importJob.destDir.c_str(), zs.rejected,
                   zs.nested);
        // o navegador abre a PASTA EXTRAÍDA (ficheiros crus visíveis)
        const std::string abs =
            joinRelPath(g_storage ? g_storage->root() : "",
                        g_importJob.destDir);
        if (!abs.empty()) {
            browserOpen(abs);
            g_editor.fileBrowser = true;
        }
        return;
    }
    if (!err.empty()) {
        showToast("import falhou (causa no engine.log)");
        elog::error("import: FALHOU — %s", err.c_str());
        return;
    }
    // sucesso: catálogo vê os convertidos; pergunta "aplicar ao TIC?"
    refreshCatalog();
    // 0.8.10 — setting "largar a fonte": o convertido está garantido em
    // assets/; a fonte sai (o botão "reconverter" reconverte quem ficar)
    if (!g_keepSource && g_storage) {
        const std::string srcRel =
            std::string("source/") + g_importJob.fileName;
        if (g_storage->remove(srcRel)) {
            elog::info("import: fonte '%s' largada (setting) — convertido "
                       "vive em assets/", srcRel.c_str());
        }
    }
    const convert::Output& out = g_importJob.out;
    char msg[128];
    // F1 (ANIM-IMPORT) — o SUFIXO dos avisos honestos no toast: a pele
    // fora (modelo misto — a regra «skin parcial não vale nada»; o expand
    // por peças resolve) e as funcionalidades do glTF ignoradas (morph/
    // câmaras/luzes — as causas estão no engine.log, uma linha por uma).
    char fextra[96];
    fextra[0] = 0;
    {
        char* w = fextra;
        const char* const end = fextra + sizeof(fextra);
        if (g_importJob.stats.mixedSkin > 0) {
            w += std::snprintf(w, static_cast<size_t>(end - w),
                               " · pele fora (%u prim mista; expande por nós)",
                               g_importJob.stats.mixedSkin);
        }
        if (g_importJob.stats.formatWarn > 0) {
            w += std::snprintf(w, static_cast<size_t>(end - w),
                               " · %u funcionalidade(s) glTF fora (log)",
                               g_importJob.stats.formatWarn);
        }
    }
    // 0.9.6.4 (GRUPO A · A3 — NUNCA SILENCIOSO): texturas que falharam
    // (imagem podre, bufferView fora do buffer, mime não-PNG) DIZEM-SE no
    // toast — o import SEGUE sem elas e o dono SABE (as causas estão no
    // engine.log, uma linha por falha)
    if (g_importJob.stats.texWarn > 0 && g_importJob.stats.primWarn > 0) {
        std::snprintf(msg, sizeof(msg),
                      "importado: %u mesh(es) — SEM %u textura(s) e %u "
                      "primitiva(s) (avisos no engine.log)",
                      out.meshes.empty() ? 0u
                                         : static_cast<unsigned>(
                                               out.meshes.size()),
                      g_importJob.stats.texWarn, g_importJob.stats.primWarn);
    } else if (g_importJob.stats.texWarn > 0) {
        std::snprintf(msg, sizeof(msg),
                      "importado: %u mesh(es) — SEM %u textura(s) (avisos no "
                      "engine.log)",
                      out.meshes.empty() ? 0u
                                         : static_cast<unsigned>(
                                               out.meshes.size()),
                      g_importJob.stats.texWarn);
    } else if (g_importJob.stats.primWarn > 0) {
        std::snprintf(msg, sizeof(msg),
                      "importado: %u mesh(es) — %u primitiva(s) FORA "
                      "(bufferView fora do buffer; avisos no engine.log)",
                      out.meshes.empty() ? 0u
                                         : static_cast<unsigned>(
                                               out.meshes.size()),
                      g_importJob.stats.primWarn);
    } else {
        std::snprintf(msg, sizeof(msg), "importado: %u mesh(es), %u tex (%llu B)",
                      out.meshes.size() + out.textures.size() > 0
                          ? static_cast<unsigned>(out.meshes.size())
                          : 0u,
                      static_cast<unsigned>(out.textures.size()),
                      static_cast<unsigned long long>(
                          g_importJob.stats.outputBytes));
    }
    // F1 (ANIM-IMPORT): o sufixo dos avisos entra no toast (msg 128 +
    // fextra 96 — com precisões para NUNCA estourar os 224 do buffer)
    if (fextra[0] != 0) {
        char full[224];
        std::snprintf(full, sizeof(full), "%.126s%.96s", msg, fextra);
        showToast(full);
    } else {
        showToast(msg);
    }
    if (g_importJob.stats.texWarn > 0) {
        elog::warn("import: %u textura(s) ficaram FORA (causas acima — o "
                   "modelo entrou com material por defeito)",
                   g_importJob.stats.texWarn);
    }
    if (g_importJob.stats.siblings > 0) {
        elog::info("import: %u irmao(s) do .gltf copiado(s) para source/ "
                   "(o reconvert funciona sem a pasta original)",
                   g_importJob.stats.siblings);
    }
    // ---- 0.10-M (EXT) · A SUB-ÁRVORE ENTRA NA CENA (EM LOTES — P0) -------
    // O import EXPANDIDO (setting «expandir em sub-TICs»): um TIC por nó com
    // mesh — nomes do glTF preservados, a transformação no Transform3D, o
    // MeshRenderer com a ref da PEÇA, as peças POR BLOCOS (kGmeshV3FlagPiece
    // → blockHull). 0.10-M HOTFIX P0: NADA disto corre SÍNCRONO aqui — o
    // importJobFinish é a thread da UI e o expand inteiro de uma vez era o
    // ANR do dono (cura (a)). O job arranca AQUI e o frame corre UM lote
    // por tick no ponto seguro, com progresso no overlay + cancelamento
    // limpo (o overlay é o MESMO, agora com a fase «A EXPANDIR…»).
    // GUARDA (a cura (d)): em PLAY a cena está a simular — o expand
    // ADIA-SE (honesto: o modelo entra FUNDIDO? NÃO — os ficheiros já
    // estão no disco; o dono reimporta fora do play).
    if (!out.expandNodes.empty()) {
        if (g_editor.playMode) {
            showToast("expandir em sub-TICs adiado (estava em play)");
            elog::warn("import: EXPANDIDO adiado — a cena estava em PLAY "
                       "(os %u peça(s) ficam nos assets; reimporta fora do "
                       "play para as ver na cena)",
                       static_cast<unsigned>(out.expandNodes.size()));
            return;
        }
        expandJobStart(out);
        return;   // SEM diálogo «aplicar ao TIC?» — os TICs (em lotes) são
                  // o resultado; o overlay mostra o progresso
    }
    Tic* tsel = g_scene.get(g_editor.selected);
    // F3 (ANIM-IMPORT) — O IMPORT SÓ-ANIMAÇÕES PERGUNTA O TIC ALVO: sem
    // malhas/texturas mas COM o .gm (clips) o dialogo abre para o TIC
    // SELECIONADO (qualquer TIC — o retargeting é por NOME de joint ao
    // esqueleto que o TIC já tiver; o attach AVISA o que não mapear).
    if (tsel && out.meshes.empty() && out.textures.empty() &&
        !out.anim.empty()) {
        g_applyAsk.open = true;
        g_applyAsk.kind = 'g';   // animação (.gm) — o retarget por nome
        g_applyAsk.rel = out.anim;
        g_applyAsk.fileName = g_importJob.fileName;
        g_editor.applyAsk = true;
        elog::info("import: dialogo 'aplicar animação ao TIC?' aberto (%s → "
                   "TIC '%s' — retarget POR NOME de joint)",
                   g_applyAsk.rel.c_str(), tsel->name.c_str());
        return;
    }
    if (tsel && tsel->getComponent<MeshRenderer>() &&
        (!out.meshes.empty() || !out.textures.empty())) {
        g_applyAsk.open = true;
        g_applyAsk.kind = !out.meshes.empty() ? 'm' : 't';
        g_applyAsk.rel = !out.meshes.empty() ? out.meshes[0]
                                             : out.textures[0];
        g_applyAsk.fileName = g_importJob.fileName;
        g_editor.applyAsk = true;
        elog::info("import: dialogo 'aplicar ao TIC?' aberto (%s → TIC '%s')",
                   g_applyAsk.rel.c_str(), tsel->name.c_str());
    }
}

// 0.8.11 — IMPORT DE ÁUDIO pelo navegador: fonte → .gi em audio/ + a
// pergunta "aplicar ao TIC?" quando há AudioPlayer selecionado; o clip
// entra no catálogo (Inspector + workspace ÁUDIO)
bool browserImportAudio(const fileapi::DirEntry& e) {
    if (!g_storage || e.isDir) {
        return false;
    }
    // guarda de TAMANHO: o decode do áudio é em RAM (o streaming de 500 MB
    // é para GEOMETRIA); um "áudio" de centenas de MB é lixo/corrompido
    u64 srcBytes = 0;
    if (fileapi::fileSize(e.path, srcBytes) && srcBytes > (256ull << 20)) {
        showToast("audio demasiado grande (max 256 MB)");
        elog::error("audio: import de '%s' recusado (%llu B > 256 MB)",
                    e.path.c_str(), static_cast<unsigned long long>(srcBytes));
        return false;
    }
    std::vector<u8> bytes;
    if (!fileapi::readAll(e.path.c_str(), bytes) || bytes.empty()) {
        showToast("leitura falhou (causa no engine.log)");
        elog::error("audio: leitura de '%s' FALHOU — %s", e.path.c_str(),
                    fileapi::errnoText().c_str());
        return false;
    }
    GiImportOut out;
    std::string err;
    if (!importAudioToGi(bytes.data(), bytes.size(), e.name, out, err)) {
        char msg[96];
        std::snprintf(msg, sizeof(msg), "audio falhou (%s)", err.c_str());
        showToast(msg);
        elog::error("audio: import de '%s' FALHOU — %s", e.path.c_str(),
                    err.c_str());
        return false;
    }
    g_storage->makeDirs("audio");
    std::string safe = convert::sanitizeName(e.name);
    const std::string rel =
        std::string("audio/") + convert::stemOf(safe) + ".gi";
    if (!g_storage->writeBytes(rel, out.gi.data(), out.gi.size())) {
        showToast("falha ao gravar o clip no projeto");
        elog::error("audio: gravacao de %s FALHOU", rel.c_str());
        return false;
    }
    // o RÁCIO no log (a linha exigida pelo prompt)
    const double ratio = out.gi.size() > 0
        ? static_cast<double>(out.sourceBytes) /
          static_cast<double>(out.gi.size())
        : 0.0;
    elog::info("audio: import %s codec=%s ratio=%.2fx (%llu B -> %zu B, "
               "%uch %uHz %.2fs)",
               rel.c_str(), giCodecName(out.codec), ratio,
               static_cast<unsigned long long>(out.sourceBytes),
               out.gi.size(), out.channels, out.sampleRate, out.duration);
    refreshAudioCatalog();
    char msg[96];
    std::snprintf(msg, sizeof(msg), "clip: %s (%.1fs)",
                  convert::stemOf(safe).c_str(), out.duration);
    showToast(msg);
    // aplicar ao TIC selecionado (se tem AudioPlayer)
    Tic* tsel = g_scene.get(g_editor.selected);
    if (tsel && tsel->getComponent<AudioPlayer>()) {
        g_applyAsk.open = true;
        g_applyAsk.kind = 'a';   // áudio
        g_applyAsk.rel = rel;
        g_applyAsk.fileName = e.name;
        g_editor.applyAsk = true;
        elog::info("audio: dialogo 'aplicar ao TIC?' aberto (%s → '%s')",
                   rel.c_str(), tsel->name.c_str());
    }
    return true;
}

// o toque no ficheiro escolhido: lança o JOB (streaming + conversão).
// 0.9.6.4 (GRUPO A · A4): devolve FALSE quando o toque foi tratado SEM
// importar e o browser deve CONTINUAR ABERTO (o ficheiro desapareceu — a
// lista re-lista no sítio); true = caminho encaminhado (job/extract/audio/
// erro de formato) e o dispatch fecha o browser como sempre.
// 0.12-Y-fix — IMPORT DE HDRI pelo navegador (a intenção do botão "hdri:"
// do WorldEnvironment): o equirect entra COMO PNG EM textures/hdri_*.png
// (a média CPU do ambient precisa dos BYTES crus — o .gtext comprimido
// não os tem; a migração NUNCA apaga o original, o ref sobrevive ao load)
// e o ref + o ambient escrevem NO Environment do TIC selecionado.
// .hdr → fora do escopo HOJE (o decoder RGBE não existe na casa) — o
// aviso diz o que usar; outra coisa → o aviso do formato. Devolve FALSE
// só quando o browser deve CONTINUAR ABERTO (ficheiro desapareceu — o
// MESMO contrato do browserImportFile).
// 1.3.2 (a linha TPS · §4) — O NÚCLEO COMUM do import do HDRI: o
// browserImportHdri do editor C++ e o op «envHdri» da bridge chamam o
// MESMO código (o padrão da casa desde a 1.3.0 — zero cópia de lógica).
// Recebe o Environment DO ALVO + o nome do ficheiro (para o stem
// sanitizado e a extensão) + o caminho de LOG + os bytes JÁ lidos.
// Escreve o rel textures/hdri_<stem>.png (colisão → -2, -3…), o
// hdriPath e o ambient da MÉDIA CPU (as fontes puras do Environment.h).
// Devolve true = aplicado; false = recusado (out diz o porquê — o texto
// é do toast do C++ / do resultado da UI Compose, SEM duplicar).
static bool hdriImportApply(Environment& env, Tic& tsel,
                            const char* fileName, const char* srcForLog,
                            const std::vector<u8>& bytes,
                            char* out, size_t outCap) {
    // a extensão decide (o local lowerExt — o FileApi não exporta o seu)
    std::string ext;
    {
        const size_t dot = std::string(fileName).rfind('.');
        if (dot != std::string::npos && dot + 1 < std::strlen(fileName)) {
            ext = std::string(fileName).substr(dot + 1);
            for (char& c : ext) {
                c = static_cast<char>(
                    std::tolower(static_cast<unsigned char>(c)));
            }
        }
    }
    if (ext != "png") {
        std::snprintf(out, outCap,
                      "HDRI: .%s fora do escopo — usa PNG equirect 2:1",
                      ext.empty() ? "(sem extensão)" : ext.c_str());
        elog::warn("environment: HDRI '%s' recusado (extensão .%s — o "
                   "decoder da casa é PNG; o .hdr precisa do RGBE)",
                   srcForLog, ext.c_str());
        return false;
    }
    // valida ANTES de escrever: um PNG ilegível nunca entra no projeto
    RawImage probe;
    std::string perr;
    if (!loadPng(bytes.data(), bytes.size(), probe, perr)) {
        std::snprintf(out, outCap, "PNG inválido: %.40s", perr.c_str());
        elog::error("environment: HDRI '%s' inválido — %s", srcForLog,
                    perr.c_str());
        return false;
    }
    // nome sanitizado + colisão (hdri_<stem>.png; existe → sufixo -2, -3)
    const std::string stem = convert::sanitizeName(
        std::string(fileName).substr(0, std::string(fileName).size() -
                                             ext.size() - 1));
    std::string rel = "textures/hdri_" + stem + ".png";
    for (int tryN = 2; g_storage->exists(rel) && tryN < 100; ++tryN) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "-%d", tryN);
        rel = "textures/hdri_" + stem + buf + ".png";
    }
    if (!g_storage->makeDirs("textures") ||
        !g_storage->writeBytes(rel, bytes.data(), bytes.size())) {
        std::snprintf(out, outCap, "gravar HDRI falhou (engine.log)");
        elog::error("environment: writeBytes '%s' FALHOU", rel.c_str());
        return false;
    }
    env.hdriPath = rel;
    // o ambient sai da MÉDIA CPU (as MESMAS fontes puras do apply de
    // sempre — o PNG acabado de ler É a média, sem segundo I/O)
    {
        f32 avg[3];
        averageColor(probe.rgba.data(), probe.width, probe.height, avg);
        env.ambient = ambientFromAvg(avg);
    }
    refreshCatalog();   // o PNG entra no catálogo (o seletor de texturas vê)
    std::snprintf(out, outCap, "HDRI aplicado: %.48s", rel.c_str());
    elog::info("environment: HDRI '%s' → %s (ambient %.2f, TIC '%s')",
               srcForLog, rel.c_str(), (double)env.ambient,
               tsel.name.c_str());
    return true;
}

bool browserImportHdri(const fileapi::DirEntry& e) {
    if (!g_storage || e.isDir) {
        return true;
    }
    if (!fileapi::isFile(e.path)) {
        char msg[128];
        std::snprintf(msg, sizeof(msg),
                      "ficheiro não encontrado: %s (a lista atualizou)",
                      e.name.c_str());
        showToast(msg);
        elog::warn("environment: HDRI '%s' desapareceu (lista "
                   "desatualizada) — browser re-listado",
                   e.path.c_str());
        g_browser.failed =
            !fileapi::listDirEntries(g_browser.cwd, g_browser.entries);
        return false;
    }
    Tic* tsel = g_scene.get(g_editor.selected);
    Environment* env =
        tsel ? tsel->getComponent<Environment>() : nullptr;
    if (!env) {
        showToast("seleciona um TIC WorldEnvironment");
        elog::warn("environment: HDRI '%s' sem TIC WorldEnvironment "
                   "selecionado — pick ignorado",
                   e.path.c_str());
        return true;
    }
    std::vector<u8> bytes;
    if (!fileapi::readAll(e.path, bytes) || bytes.empty()) {
        showToast("leitura falhou (causa no engine.log)");
        elog::error("environment: leitura do HDRI '%s' FALHOU",
                    e.path.c_str());
        return true;
    }
    char msg[96];
    hdriImportApply(*env, *tsel, e.name.c_str(), e.path.c_str(), bytes,
                    msg, sizeof(msg));
    showToast(msg);
    return true;   // o browser do C++ FECHA nos dois casos (o contrato de
                    // antes: o toast diz o que aconteceu)
}

// 0.12-Y-F1 — o IMPORT da TEXTURA DA PARTÍCULA (o irmão do
// browserImportHdri): o .png escolhido copia-se para textures/ e o
// texturePath do ParticleEmitter selecionado fica com O CAMINHO DO
// PROJETO (o load é LAZY no renderer — a falha cai no sprite procedural)
bool browserImportParticleTex(const fileapi::DirEntry& e) {
    if (!g_storage || e.isDir) {
        return true;
    }
    if (!fileapi::isFile(e.path)) {
        char msg[128];
        std::snprintf(msg, sizeof(msg),
                      "ficheiro não encontrado: %s (a lista atualizou)",
                      e.name.c_str());
        showToast(msg);
        elog::warn("particle: textura '%s' desapareceu (lista "
                   "desatualizada) — browser re-listado",
                   e.path.c_str());
        g_browser.failed =
            !fileapi::listDirEntries(g_browser.cwd, g_browser.entries);
        return false;
    }
    std::string ext;
    {
        const size_t dot = e.name.rfind('.');
        if (dot != std::string::npos && dot + 1 < e.name.size()) {
            ext = e.name.substr(dot + 1);
            for (char& c : ext) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
    }
    Tic* tsel = g_scene.get(g_editor.selected);
    ParticleEmitter* pe =
        tsel ? tsel->getComponent<ParticleEmitter>() : nullptr;
    if (!pe) {
        showToast("seleciona um TIC ParticleEmitter");
        elog::warn("particle: textura '%s' sem TIC ParticleEmitter "
                   "selecionado — pick ignorado",
                   e.path.c_str());
        return true;
    }
    if (ext != "png") {
        char msg[128];
        std::snprintf(msg, sizeof(msg),
                      "textura: .%s fora do escopo — usa PNG",
                      ext.empty() ? "(sem extensão)" : ext.c_str());
        showToast(msg);
        elog::warn("particle: textura '%s' recusada (extensão .%s — o "
                   "decoder da casa é PNG)",
                   e.path.c_str(), ext.c_str());
        return true;
    }
    std::vector<u8> bytes;
    if (!fileapi::readAll(e.path, bytes) || bytes.empty()) {
        showToast("leitura falhou (causa no engine.log)");
        elog::error("particle: leitura da textura '%s' FALHOU",
                    e.path.c_str());
        return true;
    }
    // valida ANTES de escrever (o MESMO gate do HDRI: um PNG ilegível
    // nunca entra no projeto)
    RawImage probe;
    std::string perr;
    if (!loadPng(bytes.data(), bytes.size(), probe, perr)) {
        char msg[96];
        std::snprintf(msg, sizeof(msg), "PNG inválido: %.40s", perr.c_str());
        showToast(msg);
        elog::error("particle: textura '%s' inválida — %s", e.path.c_str(),
                    perr.c_str());
        return true;
    }
    // nome sanitizado + colisão (particle_<stem>.png; existe → -2, -3)
    const std::string stem = convert::sanitizeName(
        e.name.substr(0, e.name.size() - ext.size() - 1));
    std::string rel = "textures/particle_" + stem + ".png";
    for (int tryN = 2; g_storage->exists(rel) && tryN < 100; ++tryN) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "-%d", tryN);
        rel = "textures/particle_" + stem + buf + ".png";
    }
    if (!g_storage->makeDirs("textures") ||
        !g_storage->writeBytes(rel, bytes.data(), bytes.size())) {
        showToast("gravar textura falhou (engine.log)");
        elog::error("particle: writeBytes '%s' FALHOU", rel.c_str());
        return true;
    }
    pe->texturePath = rel;
    refreshCatalog();   // o PNG entra no catálogo (o seletor vê)
    char msg[96];
    std::snprintf(msg, sizeof(msg), "textura aplicada: %.48s", rel.c_str());
    showToast(msg);
    elog::info("particle: textura '%s' → %s (TIC '%s')", e.path.c_str(),
               rel.c_str(), tsel->name.c_str());
    return true;
}

bool browserImportFile(const fileapi::DirEntry& e) {
    if (!g_storage || e.isDir) {
        return true;
    }
    // 0.9.6.4 (GRUPO A · A4) — ISFILE ANTES DO JOB: a lista do browser foi
    // feita quando abriu; o ficheiro pode ter sido apagado/renomeado
    // desde então. O toque num fantasma diz O QUE aconteceu e RE-LISTA a
    // pasta no sítio (antes: o job arrancava e morria num «fonte ilegivel»
    // seco).
    if (!fileapi::isFile(e.path)) {
        char msg[128];
        std::snprintf(msg, sizeof(msg),
                      "ficheiro não encontrado: %s (a lista atualizou)",
                      e.name.c_str());
        showToast(msg);
        elog::warn("import: '%s' desapareceu de '%s' (lista desatualizada) "
                   "— browser re-listado", e.name.c_str(), e.path.c_str());
        // re-lista SEM fechar: o utilizador vê a pasta COMO ESTÁ
        g_browser.failed =
            !fileapi::listDirEntries(g_browser.cwd, g_browser.entries);
        return false;
    }
    elog::info("import: ficheiro '%s' escolhido no navegador (1 toque = "
               "seleciona/importa)", e.path.c_str());
    // 0.8.10 — ARCHIVE (.zip/.rar): EXTRAIR (passo 1 de 2) — utilitário
    // SEM conversão; o import de dentro da pasta extraída é que converte
    if (e.kind == 'a') {
        browserExtractArchive(e);
        return true;
    }
    // 0.8.11 — ÁUDIO (.wav/.ogg/.mp3): importa → audio/<nome>.gi (ADPCM
    // 4:1 ou passthrough) — síncrono (o decode é rápido; o overlay de
    // progresso é para os 500 MB de geometria) com log do rácio
    if (e.kind == 's') {
        browserImportAudio(e);
        return true;
    }
    // 0.8.5 — FORMATO NÃO SUPORTADO → ERRO CLARO (nunca silêncio)
    if (e.kind == 0) {
        const size_t dot = e.name.rfind('.');
        const std::string ext = dot == std::string::npos
                                    ? "(sem extensão)"
                                    : e.name.substr(dot);
        char msg[96];
        std::snprintf(msg, sizeof(msg), "formato não suportado ainda: %s",
                      ext.c_str());
        showToast(msg);
        elog::warn("import: '%s' — formato %s não suportado (aceites: "
                   ".obj .gltf .glb .png .zip .rar)", e.path.c_str(),
                   ext.c_str());
        return true;
    }
    if (!importJobStart(e)) {
        showToast("import ja em curso...");
    }
    return true;
}

// ---- 0.6.7: lifecycle GL -----------------------------------------------------
// Contadores de janela: distinguem o 1º arranque (boot frio) das RE-CRIAÇÕES
// do contexto EGL (voltar do fundo/recents sem matar a app — o caso que
// deixava os glifos brancos "cubinhos" no C33). NENHUM recurso GL é assumido
// vivo entre TERM_WINDOW e INIT_WINDOW: tudo é destruído no term (com o
// contexto ainda corrente) e re-criado/re-uploaded no init.
u32 g_windowInits = 0;   // APP_CMD_INIT_WINDOW vistos nesta execução
u32 g_windowTerms = 0;   // APP_CMD_TERM_WINDOW vistos (contexto morto)
double g_bootTime = 0.0; // 0.12-Z F0: a origem dos timestamps de lifecycle

void showToast(const char* msg) {
    std::snprintf(g_toast, sizeof(g_toast), "%s", msg);
    g_toastT = 1.8f;
}

// ---- 0.9.1 — JANELA DE TEXTO PESADO (abrir/fechar COM o par obrigatório) ----
//
// ABRIR  = portrait (JNI) + IME show + log da orientação (ime::setOrientation
//          grava o estado e loga; o par de chamadas Java é o executor).
// FECHAR = landscape + IME hide + log. O par é INSEPARÁVEL — os testes do
//          device (wiring087) aferem os DOIS lados em cada transição.
void openTextWindow() {
    editor::textwin::open(g_editor.textWin);
    if (ime::setOrientation(ime::Orientation::Portrait,
                            "janela de texto aberta")) {
        storage::jniSetOrientation(true);
    }
    storage::jniImeShow();
    elog::info("texto: janela aberta — IME do sistema pedido (show)");
}

void closeTextWindow() {
    editor::textwin::close(g_editor.textWin);
    if (ime::setOrientation(ime::Orientation::Landscape,
                            "janela de texto fechada")) {
        storage::jniSetOrientation(false);
    }
    storage::jniImeHide();
    elog::info("texto: janela fechada — IME escondido, landscape reposto");
}

// ---- 0.9.2 — EDITOR DE SCRIPT + DOCS -----------------------------------------
//
// O par INSEPARÁVEL do textWin aplica-se ao editor de script (janela de
// TEXTO PESADO — spec 0.9.1 §1): abrir = portrait + IME show; fechar =
// landscape + IME hide. O buffer SALVA no ScriptComp ao fechar (§10).
// 0.12-X: o acumulador do OLHAR (camdrag) — vive AQUI (o hook abaixo
// consome-o); o rasto por slot dos dedos vive junto ao feedTouchControls
f32 g_lookDx = 0.0f, g_lookDy = 0.0f;
// 1.3.4 (a linha TPS — §10): o HUD DE JOGO por script — a cruz de mira
// (crosshair(true) da V.ONI) e o marcador de acerto (acertou() — os
// SEGUNDOS que faltam do flash); o draw de Play lê-os, a saída do Play
// apaga-os (a higiene do g_lookDx — nada sangra para o editor)
bool g_playCrosshair = false;
f32  g_playHitMarker = 0.0f;
// instala os hooks UMA vez no arranque do android_main (ver chamada abaixo)
static void voniInstallHooks() {
    g_voni.setSceneNameFn([]() { return currentSceneBaseName(); });
    g_voni.setTransitionHook(&voniTransitionHook);
    // 0.12-X: o delta do olhar (camdrag) — o frame alimenta (a soma dos
    // dedos não reclamados), o consumo pelo camdrag ZERA (o 2.º consumidor
    // do mesmo frame recebe zeros — nunca dobra o gesto)
    g_voni.setLookDeltaFn([](f32& dx, f32& dy) {
        dx = g_lookDx;
        dy = g_lookDy;
        g_lookDx = 0.0f;
        g_lookDy = 0.0f;
        return true;
    });
    // 1.2.8 (ADR-011): o RELÓGIO do vento — o windForce da V.ONI lê o
    // windTime da FÍSICA (o MESMO vento que os corpos e as partículas
    // sentem — um vento só; o PhysicsSystem acumula por tick)
    g_voni.setWindClockFn([]() { return g_physics.windTime; });
    // 1.3.4 (a linha TPS — §10): o HUD de jogo — o crosshair()/acertou()
    // da V.ONI escrevem nas flags que o draw de Play lê (o MESMO padrão
    // do lookDelta: o frame alimenta, o draw consome)
    g_voni.setHudFn(
        [](const char* what, bool on, std::string& err) -> bool {
            if (std::strcmp(what, "crosshair") == 0) {
                g_playCrosshair = on;
                return true;
            }
            if (std::strcmp(what, "hitmarker") == 0) {
                g_playHitMarker = 0.20f;   // o flash do acerto (~0,2 s)
                return true;
            }
            err = "hud: pedido desconhecido";
            return false;
        });
    // 1.2.5 (ADR-003): o áudio por script (playSound/stopSound) — o cache
    // de clipes .gi + o AudioEngine vivem AQUI (o padrão do transition);
    // as vozes morrem com a run (o VoniSystem chama o stop ao matá-la)
    g_voni.setAudioFns(
        [](const std::string& clip, bool loop, f32 volume, i32& voiceId,
           std::string& err) {
            const GiClip* c = audioClipFor(clip);
            if (!c) {
                err = "playSound(): o clip '" + clip +
                      "' não existe (importa-o na aba Áudio; o caminho é "
                      "relativo ao projeto, ex.: \"audio/salto.gi\")";
                return false;
            }
            voiceId = g_audioEngine.play(c, loop, volume, 1.0f);
            return true;
        },
        [](i32 voiceId) {
            g_audioEngine.stop(voiceId);
            return true;
        });
    // 1.2.11 (ADR-005 · FASE 4): o playSound COM BARRAMENTO — o MESMO
    // caminho com o nome do bus (o misturador da aba Áudio; o ganho vive
    // no AudioEngine::busGain, persistido no manifesto do projeto)
    g_voni.setAudioBusFn(
        [](const std::string& clip, bool loop, f32 volume,
           const std::string& bus, i32& voiceId, std::string& err) {
            u8 busId = 0;
            if (!audioBusFromName(bus, busId)) {
                err = "playSound(): o barramento '" + bus +
                      "' não existe (efeitos | musica | interface)";
                return false;
            }
            const GiClip* c = audioClipFor(clip);
            if (!c) {
                err = "playSound(): o clip '" + clip +
                      "' não existe (importa-o na aba Áudio; o caminho é "
                      "relativo ao projeto, ex.: \"audio/salto.gi\")";
                return false;
            }
            voiceId = g_audioEngine.play(c, loop, volume, 1.0f, busId);
            return true;
        });
    // 1.2.11: o EVENTO dos botões de UI — o anel g_uiPresses (o Play
    // escreve; a leitura CONSOME — o contrato 1× do hit())
    g_voni.setPressedFn(
        [](const std::string& alvo, bool& out, std::string& outName,
           std::string& err) {
            (void)err;
            out = false;
            outName.clear();
            for (size_t i = 0; i < g_uiPresses.size(); ++i) {
                if (!alvo.empty() && g_uiPresses[i] != alvo) {
                    continue;
                }
                out = true;
                outName = g_uiPresses[i];
                g_uiPresses.erase(g_uiPresses.begin() +
                                  static_cast<long>(i));
                return true;
            }
            return true;
        });
    // 1.2.12 (ADR-008 · FASE 5): os DIÁLOGOS pela V.ONI — dialog(nome)
    // abre o painel (o MESMO runtime do NPC), dialogClose() fecha e o
    // dialogoAtivo() consulta (o estado é a FONTE ÚNICA: g_dlg)
    g_voni.setDialogFns(
        [](const std::string& nome, std::string& err) {
            return dialogOpenByName(nome, err);
        },
        [](std::string& err) {
            (void)err;
            if (dlg::activeName(g_scene, g_dlg).empty()) {
                return true;   // idempotente: sem diálogo não é erro
            }
            LOGI("dlg: fechado pelo script");
            dialogCloseAll();
            return true;
        },
        [](std::string& outName) {
            outName = dlg::activeName(g_scene, g_dlg);
            return !outName.empty();
        });

    // 1.2.25 (o adendo V.ONI · Bloco F): a REFLEXÃO — o tic.COMPONENTE.campo
    // lê e escreve pela MESMA TABELA do Inspector (ComponentProps — a fonte
    // única da 1.2.13; a defesa do pd.write e o afterSet são os de sempre) e
    // o attach("tic", "Componente") monta pelo NÚCLEO da bridge (o MESMO do
    // op attachComponent — uma só defesa). O padrão dos hooks de sempre.
    g_voni.setCompPropFns(
        [](const std::string& ticName, const std::string& comp,
           const std::string& prop, voni::Value& out, std::string& err) {
            // o TIC pelo NOME (a cena viva decide — o mesmo do destroy)
            const Handle h = g_scene.find(ticName);
            Tic* t = h.valid() ? g_scene.get(h) : nullptr;
            if (!t) {
                err = "TIC '" + ticName + "' não existe (na cena ativa)";
                return false;
            }
            return bridge::compPropGetVoni(g_scene, *t, comp.c_str(),
                                           prop.c_str(), out, err);
        },
        [](const std::string& ticName, const std::string& comp,
           const std::string& prop, const voni::Value& v,
           std::string& err) {
            const Handle h = g_scene.find(ticName);
            Tic* t = h.valid() ? g_scene.get(h) : nullptr;
            if (!t) {
                err = "TIC '" + ticName + "' não existe (na cena ativa)";
                return false;
            }
            return bridge::compPropSetVoni(g_scene, *t, comp.c_str(),
                                           prop.c_str(), v, err);
        });
    g_voni.setCompAttachFn(
        [](const std::string& ticName, const std::string& comp,
           std::string& err) {
            const Handle h = g_scene.find(ticName);
            Tic* t = h.valid() ? g_scene.get(h) : nullptr;
            if (!t) {
                err = "TIC '" + ticName + "' não existe (na cena ativa)";
                return false;
            }
            std::string detail;
            const char* motivo =
                bridge::attachComponentToTic(g_scene, *t, comp, detail);
            if (motivo != nullptr) {
                err = motivo;
                return false;
            }
            // o attach sujou a cena (o MESMO do op da bridge)
            bridge::markSnapshotDirty();
            LOGI("voni: attach '%s' em '%s' (o script pediu)",
                 comp.c_str(), ticName.c_str());
            return true;
        });
}

void openScriptEditor(Handle tic) {
    Tic* t = g_scene.get(tic);
    if (!t) {
        return;
    }
    editor::scriptwin::open(g_editor.scriptWin, g_scene, tic);
    if (ime::setOrientation(ime::Orientation::Portrait,
                            "editor de script aberto")) {
        storage::jniSetOrientation(true);
    }
    storage::jniImeShow();
    elog::info("voni: editor de script aberto — portrait + IME");
}

void closeScriptEditor() {
    // salva o fonte no componente (persistir §10 — o back NÃO descarta).
    // FASE 9 (G0-1): o handle pode ter MORRIDO no ciclo TERM→INIT da
    // rotação portrait (o reload do INIT_WINDOW re-cria os TICs) —
    // re-valida por NOME antes de salvar (o padrão da seleção 0.8.12);
    // sem isto a fonte NUNCA era gravada (get()==null) e o Run dava
    // "TIC inválido".
    // FASE UI H: TODAS as abas salvam (o ativo E os snapshots inativos —
    // cada um revalidado pelo SEU nome; a fonte de nenhum se perde)
    editor::scriptwin::revalidateTic(g_editor.scriptWin, g_scene);
    if (!editor::scriptwin::saveSource(g_scene, g_editor.scriptWin.tic,
                                       g_editor.scriptWin.buf, true)) {
        elog::warn("voni: fonte do editor PERDIDA no fecho (TIC '%s' não "
                   "existe na cena)",
                   g_editor.scriptWin.ticName);
    }
    for (editor::scriptwin::State::TabSnap& tb :
         g_editor.scriptWin.tabs) {
        // revalida o dono PELO NOME (o padrão do ativo — o mesmo ciclo)
        Handle h = tb.tic;
        if (!g_scene.get(h) && tb.ticName[0]) {
            h = g_scene.find(tb.ticName);
        }
        if (editor::scriptwin::saveSource(g_scene, h, tb.buf, true)) {
            elog::info("voni: aba inativa salva ('%s', %zu chars)",
                       tb.ticName, tb.buf.size());
        } else {
            elog::warn("voni: aba PERDIDA no fecho (TIC '%s' não existe)",
                       tb.ticName);
        }
    }
    editor::scriptwin::close(g_editor.scriptWin);
    if (ime::setOrientation(ime::Orientation::Landscape,
                            "editor de script fechado")) {
        storage::jniSetOrientation(false);
    }
    storage::jniImeHide();
    elog::info("voni: editor de script fechado — landscape reposto");
}

// Run do editor: (re)compila + arranca; o erro (com linha) volta para a
// barra do editor + engine.log + toast
void scriptEditorRun() {
    // FASE 9 (G0-1): o handle pode ter morrido no ciclo da rotação —
    // re-valida por NOME antes de compilar (senão "TIC inválido")
    editor::scriptwin::revalidateTic(g_editor.scriptWin, g_scene);
    voni::Error err;
    if (!g_voni.editorRestart(g_scene, g_editor.scriptWin.tic,
                              g_editor.scriptWin.buf.c_str(), err)) {
        g_editor.scriptWin.errLine = err.line;
        g_editor.scriptWin.errMsg = err.message;
        // 0.9.6 (G2-7e): o PAR do botão Substituir (o erro de COMPILE
        // também ensina — o gancho do VoniCompile preencheu o par)
        g_editor.scriptWin.fixFrom = err.fixFrom;
        g_editor.scriptWin.fixTo = err.fixTo;
        g_editor.scriptWin.running = false;
        elog::error("voni: script erro linha %u: %s", err.line,
                    err.message.c_str());
        std::snprintf(g_toast, sizeof(g_toast), "script: linha %u", err.line);
        g_toastT = 1.8f;
    } else {
        g_editor.scriptWin.errLine = 0;
        g_editor.scriptWin.errMsg.clear();
        g_editor.scriptWin.fixFrom.clear();
        g_editor.scriptWin.fixTo.clear();
        g_editor.scriptWin.running = true;
        elog::info("voni: script a correr (editor Run)");
    }
}

void scriptEditorStop() {
    g_voni.editorStop(g_editor.scriptWin.tic);
    g_editor.scriptWin.running = false;
    elog::info("voni: script parado (editor Stop)");
}

// 0.6.7: desliga os MeshRenderers dos objetos de GPU que vão morrer.
// O g_gpu.releaseAll() APAGA os Mesh*/Texture* (unique_ptr + glDelete*) — os
// ponteiros não-donos dos componentes ficariam PENDENTES (use-after-free no
// próximo drawTics). Política:
//   • &g_cubeMesh é um objeto ESTÁTICO re-criado NO SITIO no próximo init —
//     o ponteiro continua válido (Mesh::destroy só zera os ids);
//   • meshes/texturas do GpuAssets são APAGADOS → mesh/texture = nullptr;
//     o reload da cena no INIT_WINDOW re-resolve via g_gpu.mesh/texture();
//   • material aponta para o LitMaterial DO RENDERER (objeto estático,
//     re-init no sitio) — mantém-se.
// As refs RELATIVAS (meshPath/texPath) ficam intactas — são a fonte da
// verdade para o re-bind (serializer).
u32 detachRenderersFromGpu() {
    u32 detached = 0;
    auto& mrs = g_scene.components().meshRenderers();
    for (u32 i = 0; i < mrs.size(); ++i) {
        MeshRenderer& mr = mrs.at(i);
        bool drop = false;
        if (mr.mesh && mr.mesh != &g_cubeMesh) {
            mr.mesh = nullptr;
            drop = true;
        }
        if (mr.texture) {
            mr.texture = nullptr;
            drop = true;
        }
        // 0.10-M (PASSO 4): o BlockMesh do GpuAssets morre no releaseAll
        // que se segue — o ponteiro não-dono sai AQUI (use-after-free nunca)
        if (mr.blocks) {
            mr.blocks = nullptr;
            drop = true;
        }
        if (drop) {
            ++detached;
        }
    }
    return detached;
}

// F4.2 (B1): converte android_app->contentRect em Insets e injeta na UI.
// Diagnóstico no device: esta linha do logcat mostra a superfície EGL, o
// contentRect bruto e os insets resultantes (nav/status bar) — a causa raiz
// do scroll morto no Inspector era a altura visível inflada pela nav bar.
void applyContentRect(android_app* app) {
    const i32 sw = g_egl.width();
    const i32 sh = g_egl.height();
    const ARect& cr = app->contentRect;
    const safe::Insets ins = safe::insetsFromContentRect(
        static_cast<f32>(sw), static_cast<f32>(sh),
        cr.left, cr.top, cr.right, cr.bottom);
    g_ui.setSafeArea(ins);
    // 0.9.6.1 (PASSO 0 · R-018): a IDENTIDADE DO ECRÃ no log do arranque —
    // a densidade (DisplayMetrics.density), a superfície e os insets EM PX E
    // EM DP (o dono mediu o cabeçalho a 56px num ecrã de densidade 2.0: as
    // medidas dp eram usadas como px; este log é a prova de qual é qual)
    {
        const f32 d = theme::g_density;
        elog::info(
            "display: densidade %.3f · superficie %dx%d px (%.0fx%.0f dp) · "
            "insets L%.0f T%.0f R%.0f B%.0f px (%.0f %.0f %.0f %.0f dp)",
            (double)d, (int)sw, (int)sh, (double)((f32)sw / d),
            (double)((f32)sh / d), (double)ins.left, (double)ins.top,
            (double)ins.right, (double)ins.bottom, (double)(ins.left / d),
            (double)(ins.top / d), (double)(ins.right / d),
            (double)(ins.bottom / d));
    }
    // 0.7.8 (defensivo): o CONTENT_RECT_CHANGED pode chegar SEM um
    // WINDOW_RESIZED (barras do sistema a esconder/mostrar mudam a
    // superfície em alguns OEMs) — re-sincroniza o tamanho do EGL e o
    // viewport do renderer quando a superfície mudou, senão o pass de UI
    // desenharia com viewport/ortográfica STALE (a causa raiz da UI
    // gigante/cortada no Play do C33 — ver RELATORIO-0.7.8, secção 3).
    g_egl.refreshSize();
    if (g_egl.width() != sw || g_egl.height() != sh) {
        g_renderer.resize(g_egl.width(), g_egl.height());
    }
    LOGI("safearea: surface %dx%d content [%d %d %d %d] "
         "insets L%.0f T%.0f R%.0f B%.0f",
         (int)sw, (int)sh, cr.left, cr.top, cr.right, cr.bottom,
         (double)ins.left, (double)ins.top, (double)ins.right, (double)ins.bottom);
}

// F5-E: atualiza o catálogo (listDir nas pastas do projeto, filtro por ext.)
// 0.8.10 — o catálogo lista CAMINHOS COMPLETOS (as refs que o
// ResourceManager/GpuAssets resolvem): assets/*.gmesh|.gtext em PRIMEIRO
// (formatos próprios, o que o runtime carrega) + legado meshes/|textures/
// cujo convertido AINDA NÃO existe (falhou/marcou). O seletor do Inspector
// e o "Sim" do diálogo usam as entradas DIRETAMENTE.
// 0.9.6.10 (GRUPO UI): a ÁRVORE res:// do tab Ficheiros (as PASTAS REAIS
// com contagens — construída AQUI junto do catálogo, ZERO IO por frame)
editor::bottom::FilesTree g_filesTree;

void refreshFilesTree() {
    g_filesTree.n = 0;
    g_filesTree.sceneCount =
        g_projectReady ? static_cast<u32>(g_project.scenes.size()) : 0u;
    if (!g_storage) {
        return;
    }
    struct DirDef {
        const char* dir;
        const char* label;
    };
    static const DirDef kDirs[] = {
        {Project::kDirAssets, "Modelos e texturas"},
        {Project::kDirScenes, "Cenas"},
        {Project::kDirSource, "Fontes importadas"},
        {Project::kDirMeshes, "Malhas (legado)"},
        {Project::kDirTextures, "Texturas (legado)"},
        {Project::kDirAudio, "Sons"},
    };
    for (const DirDef& d : kDirs) {
        if (g_filesTree.n >= 8) {
            break;
        }
        std::vector<std::string> files;
        u32 count = 0;
        if (g_storage->listDir(d.dir, files)) {
            count = static_cast<u32>(files.size());
        }
        g_filesTree.entries[g_filesTree.n++] = {d.dir, d.label, count};
    }
}

void refreshCatalog() {
    g_catalog.meshes.clear();
    g_catalog.textures.clear();
    refreshFilesTree();   // 0.9.6.10: a árvore acompanha o catálogo
    if (!g_storage) {
        return;
    }
    std::vector<std::string> files;
    if (g_storage->listDir(Project::kDirAssets, files)) {
        for (const std::string& f : files) {
            const std::string rel = std::string(Project::kDirAssets) + "/" + f;
            if (f.size() > 6 && f.compare(f.size() - 6, 6, ".gmesh") == 0) {
                g_catalog.meshes.push_back(rel);
            } else if (f.size() > 6 &&
                       f.compare(f.size() - 6, 6, ".gtext") == 0) {
                g_catalog.textures.push_back(rel);
            }
        }
    }
    // legado meshes/ (fontes 0.8.9-): só quem AINDA não tem convertido
    files.clear();
    if (g_storage->listDir(Project::kDirMeshes, files)) {
        for (const std::string& f : files) {
            if (fileapi::kindOfExtension(f) != 'm') {
                continue;   // 0.8.5: classificação centralizada (lowercase)
            }
            const std::string stem = convert::stemOf(f);
            bool jaConvertido = false;
            for (const std::string& m : g_catalog.meshes) {
                if (m.find(stem) != std::string::npos) {
                    jaConvertido = true;
                    break;
                }
            }
            if (!jaConvertido) {
                g_catalog.meshes.push_back(std::string("meshes/") + f);
            }
        }
    }
    files.clear();
    if (g_storage->listDir(Project::kDirTextures, files)) {
        for (const std::string& f : files) {
            if (fileapi::kindOfExtension(f) != 't') {
                continue;
            }
            const std::string stem = convert::stemOf(f);
            bool jaConvertido = false;
            for (const std::string& t : g_catalog.textures) {
                if (t.find(stem) != std::string::npos) {
                    jaConvertido = true;
                    break;
                }
            }
            if (!jaConvertido) {
                g_catalog.textures.push_back(std::string("textures/") + f);
            }
        }
    }
}

// 0.8.11 — VISUAL de editor do AudioPlayer (a técnica dos gizmos: pontos
// 3D PROJETADOS para px de ecrã + polilinhas da UI): glifo de ALTIFALANTE
// na posição do TIC + esfera WIREFRAME do raio externo (posicional). SÓ no
// editor — em Play nada desenha (só soa). Corre no pass UI.
// GRUPO D: (vw,vh,ox,oy) = o mapeamento da viewport 3D (defaults 0 = o
// ecrã todo — o de sempre)
void drawAudioGlyph(UiContext& ui, const Mat4& vp, f32 sw, f32 sh, const Tic& t,
                    f32 vw = 0.0f, f32 vh = 0.0f, f32 ox = 0.0f,
                    f32 oy = 0.0f) {
    const AudioPlayer* au = t.getComponent<AudioPlayer>();
    const Transform3D* tr = t.getComponent<Transform3D>();
    if (!au || !tr || !t.active) {
        return;
    }
    const f32 mw = (vw > 1.0f && vh > 1.0f) ? vw : sw;
    const f32 mh = (vw > 1.0f && vh > 1.0f) ? vh : sh;
    const Vec3 p = tr->pos;
    const f32 col[4] = {au->voiceId >= 0 ? 0.28f : 0.90f,
                        au->voiceId >= 0 ? 0.82f : 0.72f,
                        au->voiceId >= 0 ? 0.36f : 0.30f, 1.0f};
    auto seg = [&](const Vec3& a, const Vec3& b) {
        f32 ax, ay, bx, by;
        if (gizmo::projectPoint(vp, a, mw, mh, ax, ay, ox, oy) &&
            gizmo::projectPoint(vp, b, mw, mh, bx, by, ox, oy)) {
            ui.drawLine(ax, ay, bx, by, 2.0f, col);
        }
    };
    // caixa + cone + ondas (plano local XY — glifo pequeno, leitura visual)
    const Vec3 dx{0.11f, 0.0f, 0.0f};
    const Vec3 dy{0.0f, 0.11f, 0.0f};
    seg(p - dx - dy, p - dx + dy);
    seg(p - dx + dy, p + Vec3{-0.02f, 0.08f, 0.0f});
    seg(p + Vec3{-0.02f, 0.08f, 0.0f}, p + Vec3{-0.02f, -0.08f, 0.0f});
    seg(p + Vec3{-0.02f, -0.08f, 0.0f}, p - dx - dy);
    seg(p + Vec3{-0.02f, -0.08f, 0.0f}, p + dx - dy * 2.0f);
    seg(p + dx - dy * 2.0f, p + dx + dy * 2.0f);
    seg(p + dx + dy * 2.0f, p + Vec3{-0.02f, 0.08f, 0.0f});
    seg(p + Vec3{0.14f, -0.06f, 0.0f}, p + Vec3{0.14f, 0.06f, 0.0f});
    seg(p + Vec3{0.18f, -0.11f, 0.0f}, p + Vec3{0.18f, 0.11f, 0.0f});
    // esfera wireframe do raio EXTERNO (posicional): 8 longitudes × 4 lat
    if (au->posicional) {
        const f32 R = au->raioExterno;
        constexpr int kLon = 8;
        constexpr int kLat = 4;
        constexpr f32 kPi = 3.14159265f;
        constexpr f32 kTau = 6.28318531f;
        const f32 colR[4] = {0.47f, 0.59f, 1.0f, 0.9f};
        for (int la = 0; la <= kLat; ++la) {
            const f32 phi = static_cast<f32>(la) / kLat * kPi;
            for (int lo = 0; lo < kLon; ++lo) {
                const f32 th0 = static_cast<f32>(lo) / kLon * kTau;
                const f32 th1 = static_cast<f32>(lo + 1) / kLon * kTau;
                const Vec3 a{p.x + R * std::sin(phi) * std::cos(th0),
                             p.y + R * std::cos(phi),
                             p.z + R * std::sin(phi) * std::sin(th0)};
                const Vec3 b{p.x + R * std::sin(phi) * std::cos(th1),
                             p.y + R * std::cos(phi),
                             p.z + R * std::sin(phi) * std::sin(th1)};
                { f32 ax, ay, bx2, by2;
                  if (gizmo::projectPoint(vp, a, sw, sh, ax, ay) &&
                      gizmo::projectPoint(vp, b, sw, sh, bx2, by2)) {
                      ui.drawLine(ax, ay, bx2, by2, 1.5f, colR);
                  } }
                if (la > 0) {
                    const f32 phiP = static_cast<f32>(la - 1) / kLat * kPi;
                    const Vec3 up{p.x + R * std::sin(phiP) * std::cos(th0),
                                  p.y + R * std::cos(phiP),
                                  p.z + R * std::sin(phiP) * std::sin(th0)};
                    { f32 ux, uy, ax2, ay2;
                      if (gizmo::projectPoint(vp, up, sw, sh, ux, uy) &&
                          gizmo::projectPoint(vp, a, sw, sh, ax2, ay2)) {
                          ui.drawLine(ux, uy, ax2, ay2, 1.5f, colR);
                      } }
                }
            }
        }
    }
}

// 1.3.0 (AUDITORIA-TPS §1 — «os invisíveis») — O LOSANGO DOS TICs DE
// CAMPO: um ícone pequeno (4 linhas, ~7 px) na posição dos TICs que NÃO
// desenham nada próprio na viewport — Vento (WindTIC), Diálogo
// (DialogComp) e Climatizador (AmbientEnvironment SEM ParticleEmitter no
// mesmo TIC — os presets Rain/Snow/Storm desenham o próprio jorro) — e
// das LUZES NÃO selecionadas (a selecionada tem o gizmo completo do
// LightGizmo; as outras só se denunciavam pela luz projetada). O glifo é
// de LOCALIZAÇÃO (encontrar/agarrar pelo gizmo), NÃO é preview de
// alcance — os anéis/cones do LightGizmo continuam SÓ da selecionada.
static void drawFieldIconGlyph(UiContext& ui, const Mat4& vp, f32 sw, f32 sh,
                               const Tic& t, f32 vw, f32 vh, f32 ox, f32 oy,
                               Handle selected) {
    const Transform3D* tr = t.getComponent<Transform3D>();
    if (!tr || !t.active) {
        return;
    }
    // o tipo pela presença de componentes (a MESMA noção de TIC da casa)
    const bool isWind = t.getComponent<WindTIC>() != nullptr;
    const bool isDialog = t.getComponent<DialogComp>() != nullptr;
    const bool isWeather = t.getComponent<AmbientEnvironment>() != nullptr &&
                           t.getComponent<ParticleEmitter>() == nullptr;
    const Light* lt = t.getComponent<Light>();
    const bool isLight = lt != nullptr && t.handle != selected;
    if (!isWind && !isDialog && !isWeather && !isLight) {
        return;
    }
    const f32 mw = (vw > 1.0f && vh > 1.0f) ? vw : sw;
    const f32 mh = (vw > 1.0f && vh > 1.0f) ? vh : sh;
    f32 cx = 0.0f, cy = 0.0f;
    if (!gizmo::projectPoint(vp, tr->pos, mw, mh, cx, cy, ox, oy)) {
        return;
    }
    // as cores dos tipos (glifo de editor — o padrão local do
    // drawAudioGlyph/lightgizmo; o chrome da UI continua no Theme.h)
    f32 col[4] = {0.62f, 0.80f, 0.95f, 1.0f};   // vento: azul-céu
    if (isDialog) {
        col[0] = 0.55f; col[1] = 0.92f; col[2] = 0.70f;   // diálogo: verde-água
    } else if (isWeather) {
        col[0] = 0.85f; col[1] = 0.78f; col[2] = 0.98f;   // clima: lilás
    } else if (isLight) {
        col[0] = 0.98f; col[1] = 0.85f; col[2] = 0.45f;   // luz: âmbar suave
    }
    // o losango (4 segmentos; ~7 px de meia-largura — leitura ao alcance
    // do dedo sem competir com os wireframes dos colisores)
    const f32 r = 7.0f;
    ui.drawLine(cx - r, cy, cx, cy - r, 2.0f, col);
    ui.drawLine(cx, cy - r, cx + r, cy, 2.0f, col);
    ui.drawLine(cx + r, cy, cx, cy + r, 2.0f, col);
    ui.drawLine(cx, cy + r, cx - r, cy, 2.0f, col);
    // a LUZ ganha o traço central (o «fio» da lâmpada — distingue-a do
    // vento à primeira vista entre os dois losangos azul/âmbar)
    if (isLight) {
        ui.drawLine(cx - r * 0.45f, cy + r * 0.45f, cx + r * 0.45f,
                    cy - r * 0.45f, 2.0f, col);
    }
}

// F5-E: MeshData do cubo procedural (export do TIC sem asset importado)
MeshData cubeToMeshData() {
    const CubeMeshData c = makeCube(1.0f);
    MeshData m;
    m.name = "cube";
    m.vertices.assign(c.vertices.begin(), c.vertices.end());
    m.indices.assign(c.indices.begin(), c.indices.end());
    MeshData::Group g;
    g.name = "cube";
    g.firstIndex = 0;
    g.indexCount = static_cast<u32>(m.indices.size());
    m.groups.push_back(g);
    return m;
}

// ---- 0.8.10: PRIMITIVAS — O CAMINHO ÚNICO DA TROCA ------------------------
// (substitui o cache 0.8.0→0.8.9; ver o comentário grande no topo do ficheiro)

// nome curto de UMA assinatura p/ o log (esfera/box + o raio/tam que a distingue)
static void primSigLabel(const PrimParams& p, char* out, size_t n) {
    if (p.kind == PrimKind::Box) {
        std::snprintf(out, n, "box(tam=%.2f)", p.size);
    } else {
        std::snprintf(out, n, "esfera(r=%.2f,seg=%d,an=%d)", p.radius,
                      p.segments, p.rings);
    }
}

// move a POSE do mesh antigo do MeshRenderer para a COVA (deferred free do
// frame seguinte). O cubo estático do main NÃO é nosso — ignora-se.
static void primRetire(Mesh* m) {
    if (!m || m == &g_cubeMesh) {
        return;
    }
    for (size_t i = 0; i < g_primOwners.size(); ++i) {
        if (g_primOwners[i].get() == m) {
            g_primGrave.push_back(std::move(g_primOwners[i]));
            g_primOwners.erase(g_primOwners.begin() + static_cast<long>(i));
            return;
        }
    }
}

// INÍCIO do frame: liberta os meshes que REFORMÁMOS no frame anterior —
// com o contexto GL corrente e DEPOIS de os comandos do frame anterior
// terem saído (nunca glDelete* de buffers ainda em voo).
void primGraveDig() {
    if (g_primGrave.empty()) {
        return;
    }
    const u32 n = static_cast<u32>(g_primGrave.size());
    for (std::unique_ptr<Mesh>& m : g_primGrave) {
        if (m) {
            m->destroy();
        }
    }
    g_primGrave.clear();
    elog::info("mesh: deferred free %u mesh(es) de prim (inicio do frame)", n);
}

// 0.8.10 — SELF-CHECK pós-upload: as CONTAGENS que o Mesh diz ter de
// coincidir com as contagens da GEOMETRIA GERADA (apanha upload corrompido/
// parcial — a discrepância é ERRO no passo upload e o fail-safe mantém o
// mesh anterior). Puro + afervel no CI.
bool primSelfCheck(const Mesh& m, u32 wantVerts, u32 wantIdx) {
    if (!m.ok()) {
        return false;
    }
    if (m.vertexCount() != wantVerts || m.indexCount() != wantIdx) {
        return false;
    }
    // AABB de volta ≠ zero (geometria de mentira não passa)
    return m.boundsMaxExtent() > 1e-6f;
}

// O ÚNICO caminho de troca (não há "hit de cache" nem caminho alternativo):
// gera → valida → upload → self-check → bind, com deferred free do antigo.
// Chamado SÓ do ponto seguro do frame (início, antes da submissão) pelo
// primFlushPending, e pelo boot do INIT_WINDOW p/ os pendentes do load.
// Falha: mesh anterior mantém, primNeg=true (backoff), toast + log com
// passo E razão. NUNCA crash, NUNCA desseleciona.
bool primUploadOne(MeshRenderer& mr) {
    // "de" = a FONTE do mesh ligado AGORA (a verdade do render: cube/asset/
    // prim com a assinatura anterior — primPrev, porque o pick já escreveu
    // a nova em mr.prim); "para" = a assinatura PEDIDA.
    char de[48], para[48];
    if (mr.mesh == nullptr) {
        std::snprintf(de, sizeof(de), "-");
    } else if (mr.mesh == &g_cubeMesh) {
        std::snprintf(de, sizeof(de), "cube");
    } else if (!mr.meshPath.empty()) {
        std::snprintf(de, sizeof(de), "asset");
    } else {
        primSigLabel(mr.primPrev, de, sizeof(de));
    }
    primSigLabel(mr.prim, para, sizeof(para));

    // ---- passo=gerador -----------------------------------------------------
    PrimMeshData data;
    makePrimMesh(mr.prim, data);
    if (!data.ok()) {
        ++g_primSwapErr;
        mr.primNeg = true;   // backoff: não re-tenta por frame
        elog::error("mesh: troca %s→%s passo=gerador ERRO(geometria vazia — "
                    "%u verts %u idx)", de, para,
                    static_cast<unsigned>(data.vertices.size()),
                    static_cast<unsigned>(data.indices.size()));
        showToast("mesh: troca ERRO(gerador) — mantida a anterior");
        return false;
    }
    elog::info("mesh: troca %s→%s passo=gerador ok verts=%u idx=%u", de, para,
               static_cast<unsigned>(data.vertices.size()),
               static_cast<unsigned>(data.indices.size()));

    // ---- passo=validacao ---------------------------------------------------
    for (size_t v = 0; v < data.vertices.size(); ++v) {
        const Vec3& pos = data.vertices[v].pos;
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) ||
            !std::isfinite(pos.z)) {
            ++g_primSwapErr;
            mr.primNeg = true;
            elog::error("mesh: troca %s→%s passo=validação ERRO(vert %zu "
                        "não finito)", de, para, v);
            showToast("mesh: troca ERRO(validação) — mantida a anterior");
            return false;
        }
    }
    {
        Vec3 mn, mx;
        primBounds(data, mn, mx);
        const Vec3 ext{mx.x - mn.x, mx.y - mn.y, mx.z - mn.z};
        const f32 maior = ext.x > ext.y ? (ext.x > ext.z ? ext.x : ext.z)
                                        : (ext.y > ext.z ? ext.y : ext.z);
        if (!(maior > 1e-6f)) {
            ++g_primSwapErr;
            mr.primNeg = true;
            elog::error("mesh: troca %s→%s passo=validação ERRO(AABB "
                        "degenerado — extensao %.3g)", de, para, maior);
            showToast("mesh: troca ERRO(validação) — mantida a anterior");
            return false;
        }
    }
    elog::info("mesh: troca %s→%s passo=validação ok", de, para);

    // ---- passo=upload + SELF-CHECK ----------------------------------------
    std::unique_ptr<Mesh> nm = std::make_unique<Mesh>();
    if (!nm->create(data.vertices.data(),
                    static_cast<u32>(data.vertices.size()),
                    data.indices.data(),
                    static_cast<u32>(data.indices.size())) ||
        !primSelfCheck(*nm, static_cast<u32>(data.vertices.size()),
                       static_cast<u32>(data.indices.size()))) {
        ++g_primSwapErr;
        mr.primNeg = true;
        nm.reset();   // ~Mesh com contexto corrente liberta o que subiu
        elog::error("mesh: troca %s→%s passo=upload ERRO(upload GL/self-check "
                    "— %u verts %u idx)", de, para,
                    static_cast<unsigned>(data.vertices.size()),
                    static_cast<unsigned>(data.indices.size()));
        showToast("mesh: troca ERRO(upload) — mantida a anterior");
        return false;
    }
    elog::info("mesh: troca %s→%s passo=upload ok verts=%u idx=%u "
               "(self-check ok)", de, para,
               static_cast<unsigned>(data.vertices.size()),
               static_cast<unsigned>(data.indices.size()));

    // ---- passo=bind: troca ATÓMICA + deferred free do antigo ---------------
    // o ANTIGO (que renderizou até este ponto seguro) vai para a COVA —
    // os seus buffers só são apagados no início do frame SEGUINTE
    primRetire(mr.mesh);
    mr.mesh = nm.get();
    mr.material = g_renderer.litMaterial();
    mr.primPrev = mr.prim;   // a cadeia: o "de" da PRÓXIMA troca é este
    g_primOwners.push_back(std::move(nm));
    ++g_primSwapOk;
    elog::info("mesh: troca %s→%s passo=bind ok (cova=%zu vivos=%zu)",
               de, para, g_primGrave.size(), g_primOwners.size());
    return true;
}

// PONTO SEGURO: (a) sobe os PEDIDOS pendentes de prim (pick/params/load/
// preset armaram primPending — o mesh ANTIGO renderizou até aqui e agora
// o novo substitui-o com bind atómico + deferred free); (b) transfere para
// a COVA os meshes marcados primRetire (picks none/cube/asset). Backoff:
// primNeg não insiste por frame (anti retry-storm — o pedido NOVO limpa).
void primFlushPending() {
    auto& mrs = g_scene.components().meshRenderers();
    for (u32 i = 0; i < mrs.size(); ++i) {
        MeshRenderer& mr = mrs.at(i);
        // pendente do pick/params/load OU rebind pós-TERM (mesh null com
        // primOn: o detach do lifecycle — o mesmo caminho único de sempre;
        // primNeg em falha mantém o mesh ANTIGO não-nulo, então este
        // re-rebind NUNCA vira retry-storm)
        if (mr.primOn && !mr.primNeg &&
            (mr.primPending || mr.mesh == nullptr)) {
            mr.primPending = false;   // consumido (falha = backoff, não retry)
            primUploadOne(mr);
        }
        if (mr.primRetire) {
            primRetire(mr.primRetire);
            mr.primRetire = nullptr;
        }
    }
}

// 0.10-M (PASSO 4) — O REBIND DOS BLOCOS: liga o MeshRenderer ao BlockMesh
// aberto do SEU meshPath (o GpuAssets é o dono; aberto pelo mesh() do
// picker/serializer/load). Idempotente e barato (1 lookup por TIC com
// meshPath por frame); a FONTE é o meshPath — o MESMO contrato do
// resolveMesh, então pick/load/apply/ciclo de vida ficam cobertos por
// construção. Chamado no PONTO SEGURO (antes de qualquer submissão).
void blockRebind() {
    auto& mrs = g_scene.components().meshRenderers();
    for (u32 i = 0; i < mrs.size(); ++i) {
        MeshRenderer& mr = mrs.at(i);
        mr.blocks = nullptr;
        if (!mr.meshPath.empty()) {
            // 0.12-Z2 F1 — O REBIND DO ASSET PÓS-RECUPERAÇÃO: a sonda da
            // perda (contextRecover) desliga mr.mesh e esvazia o GpuAssets
            // SEM reload de cena; antes disto NADA re-abria o asset (o
            // pass 3D via `!mr.mesh && !mr.blocks → continue` e A CENA
            // SUMIA até ao próximo INIT — o dono: «a grelha some»; a
            // grelha voltava, a CENA não). O caminho é o MESMO do
            // serializer (g_gpu.mesh abre+cacheia+devolve o Mesh*; para
            // .gmesh de blocos devolve o HULL de bounds e abre a tabela —
            // o blockMeshIfOpen de baixo liga-se). Backoff meshRebindNeg:
            // a falha NÃO insiste por frame (o padrão primNeg).
            if (mr.mesh == nullptr && !mr.meshRebindNeg &&
                !mr.primPending && !mr.primOn) {
                Mesh* reopened = g_gpu.mesh(mr.meshPath);
                if (reopened) {
                    mr.mesh = reopened;
                } else {
                    mr.meshRebindNeg = true;
                    elog::warn("rebind: '%s' não re-abriu pós-recuperação "
                               "(backoff até novo pedido/INIT)",
                               mr.meshPath.c_str());
                }
            }
            mr.blocks = g_gpu.blockMeshIfOpen(mr.meshPath);
            // 0.12-Z2 F1: o REBIND DA TEXTURA — o detach desligou mr.texture
            // (não-dono); a ref texPath re-liga pelo MESMO cache do GpuAssets
            if (mr.texture == nullptr && !mr.texPath.empty()) {
                std::string warnTex;
                mr.texture = g_gpu.texture(mr.texPath, &warnTex);
            }
        }
    }
}

// TERM_WINDOW: destrói os meshes VIVOS e os da cova (contexto AINDA corrente
// — o mesmo contrato do cubo/grid). O reload do INIT_WINDOW re-pede tudo.
void primMeshesDestroyAll() {
    const u32 vivos = static_cast<u32>(g_primOwners.size());
    const u32 cova = static_cast<u32>(g_primGrave.size());
    for (std::unique_ptr<Mesh>& m : g_primOwners) {
        if (m) {
            m->destroy();
        }
    }
    for (std::unique_ptr<Mesh>& m : g_primGrave) {
        if (m) {
            m->destroy();
        }
    }
    g_primOwners.clear();
    g_primGrave.clear();
    // novo contexto, nova sorte: o backoff morre com o contexto; o
    // pendente de load fica (o próximo frame re-sobe com o contexto novo)
    {
        auto& mrs2 = g_scene.components().meshRenderers();
        for (u32 i = 0; i < mrs2.size(); ++i) {
            mrs2.at(i).primNeg = false;
            mrs2.at(i).primRetire = nullptr;
            mrs2.at(i).meshRebindNeg = false;   // 0.12-Z2 F1: idem (o
                                                // re-open ganha nova sorte)
        }
    }
    if (vivos + cova > 0) {
        elog::info("lifecycle: %u mesh(es) de prim destruidos (%u vivos + "
                   "%u na cova)", vivos + cova, vivos, cova);
    }
}

// A cena ATUAL vai ser substituída (load/switch/cena nova): toda a posse
// de meshes de prim vai para a COVA — o glDelete* corre no início do frame
// SEGUINTE (deferred free: os MeshRenderers antigos podem ainda desenhar
// neste frame; os ponteiros ficam VÁLIDOS até eles morrerem no clear()).
// Nunca se apaga nada a meio do frame — o mesmo contrato da troca.
void primMeshesToGrave() {
    if (g_primOwners.empty()) {
        return;
    }
    const u32 n = static_cast<u32>(g_primOwners.size());
    for (std::unique_ptr<Mesh>& m : g_primOwners) {
        g_primGrave.push_back(std::move(m));
    }
    g_primOwners.clear();
    elog::info("mesh: %u mesh(es) de prim p/ cova (cena substituida)", n);
}

// ---- 0.12-QoL D: as implementações do AUTO-SAVE ----------------------------
// 0.12-Y (3.Y-C): o AMBIENT dos HDRIs — cada Environment com hdriPath
// recebe o multiplicador da MÉDIA CPU do equirect (averageColor +
// ambientFromAvg — as fontes puras do components/Environment.h; o PNG
// ilegível mantém o ambient que tem — a honestidade do import).
void environmentApplyHdri() {
    auto& envs = g_scene.components().environments();
    for (u32 i = 0; i < envs.size(); ++i) {
        Environment& e = envs.at(i);
        if (e.hdriPath.empty() || !g_storage) {
            continue;
        }
        std::vector<u8> bytes;
        if (!g_storage->readBytes(e.hdriPath, bytes) || bytes.empty()) {
            continue;
        }
        RawImage img;
        std::string err;
        if (!loadPng(bytes.data(), bytes.size(), img, err) || !img.ok()) {
            continue;
        }
        f32 avg[3];
        averageColor(img.rgba.data(), img.width, img.height, avg);
        e.ambient = ambientFromAvg(avg);
        elog::info("environment: HDRI '%s' → ambient %.2f",
                   e.hdriPath.c_str(), (double)e.ambient);
    }
}

void autoSaveOnSceneLoaded() {
    // (a) o dirty recomeça honesto: o estado ACABADO de carregar É o
    // baseline (um boot sem mudanças NUNCA grava autosave)
    if (g_storage && g_projectReady) {
        g_autoLastDump = SceneSerializer::dump(g_scene);
    } else {
        g_autoLastDump.clear();
    }
    // (b) a RECUPERAÇÃO — 1× por processo (o boot; os reloads do lifecycle
    // NÃO re-perguntam — a escolha do dono sobrevive ao INIT WINDOW)
    if (g_autoBootAsked || !g_storage || !g_projectReady) {
        return;
    }
    g_autoBootAsked = true;
    const f64 mAuto =
        g_storage->modifiedTime(autosave::kAutosaveFile);
    const std::string* rel = g_project.activeScenePath();
    const f64 mScene = rel ? g_storage->modifiedTime(*rel) : -1.0;
    if (autosave::decide(mAuto, mScene) == autosave::Recovery::Recover) {
        g_editor.autoAsk = true;   // o pop-up 2.5D pergunta (o draw no frame)
        elog::info("autosave: trabalho não guardado é MAIS RECENTE que o "
                   "principal — a perguntar ao dono");
    } else {
        elog::info("autosave: nada a recuperar (sem autosave, sem datas "
                   "conhecidas, ou o principal está atual)");
    }
}

// 1.3.0 (AUDITORIA-TPS §0.3) — O NÚCLEO das ESCOLHAS do diálogo do
// auto-save, FORA do draw: o caminho clássico (drawAutosaveDialog) e a
// bridge Compose (ops autosaveRecover/autosaveDiscard) chamam o MESMO
// código — a recuperação é o loadAutosave + a migração + o baseline do
// dirty; a falha APAGA o ficheiro (o principal intacto); o descarte é
// o remove. Devolvem o resultado para o eco da bridge (o toast é daqui).
bool autosavePerformRecovery() {
    if (!g_storage || !g_projectReady) {
        return false;
    }
    const SceneSerializer::LoadCtx ctx = makeLoadCtx();
    if (g_project.loadAutosave(*g_storage, g_scene, ctx)) {
        postLoadMigrateAndFixup();
        autoSaveOnSceneLoaded();   // o baseline do dirty renasce
        editor::clearSelection(g_editor);
        g_editor.autoAsk = false;
        showToast("trabalho recuperado do auto-save");
        elog::info("autosave: RECUPERADO pelo dono (%u tics)",
                   (unsigned)g_scene.count());
        return true;
    }
    showToast("o auto-save está corrompido — descartado");
    elog::error("autosave: o load do RECUPERAR falhou — o ficheiro sai "
                "(o principal intacto)");
    g_storage->remove(autosave::kAutosaveFile);
    g_editor.autoAsk = false;
    return false;
}

void autosavePerformDiscard() {
    if (g_storage) {
        g_storage->remove(autosave::kAutosaveFile);
    }
    g_editor.autoAsk = false;
    showToast("auto-save descartado");
    elog::info("autosave: DESCARTADO pelo dono");
}

void autoSaveTick(double realDt) {
    // o FLASH do indicador decai com o dt REAL (o ✓ pisca ~2.4s)
    if (g_editor.autosaveFlash > 0.0f) {
        g_editor.autosaveFlash -= static_cast<f32>(realDt);
        if (g_editor.autosaveFlash < 0.0f) {
            g_editor.autosaveFlash = 0.0f;
        }
    }
    if (!g_storage || !g_projectReady) {
        return;
    }
    g_autoClock += realDt;
    // o timer do dono: 180s desde o último tick
    if (!autosave::due(static_cast<f32>(g_autoClock - g_autoLastTick))) {
        return;
    }
    g_autoLastTick = g_autoClock;
    // SÓ no EDITOR: o Play muta a cena em runtime (spawn/physics) —
    // gravar esses estados era persistir o momento, não o trabalho
    if (g_editor.playMode) {
        return;
    }
    // o dirty HONESTO: o dump difere do último persistido?
    std::string dump;
    dump = SceneSerializer::dump(g_scene);
    if (dump == g_autoLastDump) {
        return;   // nada mudou — nada a gravar (o tick passa)
    }
    if (g_project.saveAutosave(*g_storage, g_scene)) {
        g_autoLastDump = dump;
        g_editor.autosaveFlash = 2.4f;   // o ✓ pisca — o dono sabe
        elog::info("autosave: gravado (%u tics) — autosave.goni",
                   (unsigned)g_scene.count());
    } else {
        elog::error("autosave: a gravação FALHOU (o tick seguinte tenta)");
    }
}

// ---- 0.8.10: PÓS-LOAD — migração de projeto antigo + refs + .gm -----------
// Corre DEPOIS de cada loadActiveScene (boot/switch/menu):
//   1. MIGRAÇÃO silenciosa: meshes/*.obj|gltf|glb + textures/*.png legados
//      convertem para assets/*.gmesh|.gtext (+.gm) — 1× (idempotente);
//   2. FIXUP de refs: MeshRenderer.meshPath "meshes/x.obj" →
//      "assets/x.gmesh" quando o convertido existe (idem texturas); o TIC
//      aponta o formato próprio e o runtime NUNCA mais toca na fonte;
//   3. .gm IRMÃO: assets/x.gm existe → attachGAnim (clips + esqueleto) ao
//      TIC dono do mesh (o mesmo attach do import).
// NUNCA falha o load: cada passo é best-effort com log.
void postLoadMigrateAndFixup() {
    if (!g_storage || !g_projectReady) {
        return;
    }
    // A transição pode carregar DEPOIS dos passos fixos. Compõe os pais
    // antes do primeiro passe com luz autoral, sem esperar outro tick.
    if (g_scene.components().lights().size() > 0) {
        g_transformSystem.tick(g_scene, 0.0f);
    }
    // 0.8.11 — settings do projeto (fonte/volume) + catálogo de áudio: o
    // load aplica (0.8.10 escrevia o settings.goni mas nunca o LIA)
    loadProjectSettings();
    loadAudioMixerManifest();   // 1.2.11: settings.audio do manifesto
    loadLayoutNow();   // 0.9.0 (spec G): layout.json (bottom/drawer/inspector/secções)
    refreshAudioCatalog();
    // 1) migração (silenciosa — os assets convertem 1×)
    convert::migrateLegacyAssets(*g_storage, g_pipeline.get());
    // 2) fixup das refs da cena recém-carregada
    bool refsChanged = false;
    {
        auto& mrs = g_scene.components().meshRenderers();
        for (u32 i = 0; i < mrs.size(); ++i) {
            MeshRenderer& mr = mrs.at(i);
            if (mr.meshPath.compare(0, 7, "meshes/") == 0) {
                const std::string stem =
                    convert::stemOf(mr.meshPath.substr(7));
                const std::string want =
                    std::string("assets/") + stem + ".gmesh";
                if (g_storage->exists(want)) {
                    elog::info("asset: ref migrada '%s' -> '%s'",
                               mr.meshPath.c_str(), want.c_str());
                    mr.meshPath = want;
                    refsChanged = true;
                }
            }
            if (mr.texPath.compare(0, 9, "textures/") == 0) {
                const std::string stem =
                    convert::stemOf(mr.texPath.substr(9));
                const std::string want =
                    std::string("assets/") + stem + ".gtext";
                if (g_storage->exists(want)) {
                    mr.texPath = want;
                    refsChanged = true;
                }
            }
        }
    }
    if (refsChanged) {
        // persiste as refs novas já (o próximo save é o do dono — este é o
        // "em silêncio": abrir o projeto velho NÃO pede nada a ninguém)
        g_project.saveActiveScene(*g_storage, g_scene);
        refreshCatalog();
    }
    // 2.5) 1.3.2 (a linha TPS · §4) — A MIGRAÇÃO DO «AMBIENTE»: a cena
    // carregada SEM nenhum Environment (projetos de antes da 1.2.10 e as
    // cenas vazias do editor) ganha o TIC com o céu DA CASA — a ADIÇÃO
    // pura (nenhum byte existente muda), persiste JÁ (o MESMO «em
    // silêncio» das refs) e o baseline do auto-save corre DEPOIS disto
    // no boot (o dump já contém o TIC — nenhum dirty fantasma).
    if (Tic* amb = ensureSceneAmbienteTic(g_scene)) {
        const char* cena =
            g_project.activeScenePath()
                ? g_project.activeScenePath()->c_str()
                : "?";
        elog::info(
            "cena: migracao 1.3.2 — '%s' sem WorldEnvironment; o TIC "
            "'Ambiente' criado (procedural, cobertura %.2f, tod 12)",
            cena, (double)Environment::kNoEnvCoverage);
        g_project.saveActiveScene(*g_storage, g_scene);
        // a Hierarquia da UI renasce no snapshot do próximo tick (a
        // listagem é da cena VIVA — o MESMO padrão do refreshCatalog)
        refreshCatalog();
    }
    // 3) .gm irmão de cada ref .gmesh → clips + esqueleto
    {
        auto& mrs = g_scene.components().meshRenderers();
        for (u32 i = 0; i < mrs.size(); ++i) {
            MeshRenderer& mr = mrs.at(i);
            if (mr.meshPath.size() > 6 &&
                mr.meshPath.compare(mr.meshPath.size() - 6, 6, ".gmesh") == 0) {
                const std::string gmRel = convert::ganimSiblingOf(mr.meshPath);
                if (gmRel.empty() || !g_storage->exists(gmRel)) {
                    continue;
                }
                std::vector<u8> gmb;
                if (!g_storage->readBytes(gmRel, gmb) || gmb.empty()) {
                    continue;
                }
                GAnimFile anim;
                std::string aerr;
                if (!readGAnim(gmb.data(), gmb.size(), anim, aerr)) {
                    elog::warn("asset: %s invalido — %s (ignorado)",
                               gmRel.c_str(), aerr.c_str());
                    continue;
                }
                // o TIC dono: os componentes não guardam o dono — itera os
                // TICs ativos (a cena é pequena) e casa o PONTEIRO
                g_scene.forEachActive([&](Tic& t) {
                    if (t.getComponent<MeshRenderer>() == &mr) {
                        const u32 n = attachGAnim(g_scene, t.handle, anim);
                        if (n > 0) {
                            LOGI("asset: %u clip(s) do %s anexados ao TIC '%s'",
                                 n, gmRel.c_str(), t.name.c_str());
                        }
                    }
                });
            }
        }
    }
}

// F5-E: LoadCtx canônico do device — resolvers ligam refs relativas aos
// objetos de GPU em cache (1 ref = 1 upload; memória de GPU não duplica)
SceneSerializer::LoadCtx makeLoadCtx() {
    SceneSerializer::LoadCtx ctx;
    ctx.cubeMesh = &g_cubeMesh;
    ctx.material = g_renderer.litMaterial();
    ctx.resolveMesh = [](const std::string& ref) -> Mesh* {
        return g_gpu.mesh(ref);
    };
    ctx.resolveTex = [](const std::string& ref) -> const Texture* {
        std::string warn;
        const Texture* t = g_gpu.texture(ref, &warn);
        if (!warn.empty()) {
            showToast(warn.c_str());   // gate 2K — aviso 1× por carga
        }
        return t;
    };
    // 0.8.10 — MIGRAÇÃO de prim removida (cilindro/cone/plano/triangulo/
    // torus/capsula → cube): log SEMPRE + toast UMA vez por load (a cena
    // abre, nunca crash — a prim carrega como box pendente e sobe no ponto
    // seguro do frame).
    ctx.onPrimMigrated = [](const char* removedName) {
        elog::warn("mesh: prim %s removido -> cube (0.8.10: so cubo e esfera)",
                   removedName);
        static bool toastedThisLoad = false;   // 1× por load (log = todas)
        if (!toastedThisLoad) {
            char msg[96];
            std::snprintf(msg, sizeof(msg),
                          "prim %s foi removida -> cube", removedName);
            showToast(msg);
            toastedThisLoad = true;
        }
    };
    return ctx;
}

// F6: resolvers do seletor de assets (injetados no applyAssetPick — a
// lógica de aplicação é PURA em ui/EditorUi e afervel no CI; aqui só se
// liga aos objetos reais de runtime: GpuAssets/ResourceManager/cubo/lit)
editor::AssetResolvers makeAssetResolvers() {
    editor::AssetResolvers res;
    res.mesh = [](const std::string& ref) -> Mesh* {
        return g_gpu.mesh(ref);
    };
    res.texture = [](const std::string& ref, std::string* warn) -> const Texture* {
        return g_gpu.texture(ref, warn);
    };
    res.meshTextureFor = [](const std::string& ref) -> std::string {
        return g_resources.meshTextureFor(ref);   // textura embutida glTF/GLB
    };
    // 0.10-M HOTFIX TEXTURAS-VINCULA: o bind baseColor do GTB1 do .gmesh
    res.baseColorBind = [](const std::string& ref,
                           u32 materialIndex) -> std::string {
        return g_gpu.baseColorBindOf(ref, materialIndex);
    };
    // 0.10-M HOTFIX-2: os CINCO binds do GTB1 (o auto-bind completo — os
    // 5 slots do TIC ficam preenchidos no apply do mesh importado)
    res.matBinds = [](const std::string& ref, u32 materialIndex,
                      std::string (&out)[MeshRenderer::kMeshTexSlots]) -> bool {
        return g_gpu.matBindsOf(ref, materialIndex, out);
    };
    res.cubeMesh = &g_cubeMesh;
    res.material = g_renderer.litMaterial();
    // 0.8.9: AABB do mesh COMO DADOS (o applyAssetPick é puro — nunca
    // desreferencia o Mesh; aqui sim, no device, o Mesh é REAL)
    res.meshExtent = [](const std::string& ref) -> Vec3 {
        Mesh* m = g_gpu.mesh(ref);
        return m ? m->boundsExtent() : Vec3{0.0f, 0.0f, 0.0f};
    };
    return res;
}

// 0.10.6 (SAF-SEAM) — O PÓS-FALHA DO PICK DE MESH (o MESMO relatório nos
// DOIS dispatches: o «Sim» do diálogo pós-import e o seletor do Inspector).
// O applyAssetPick já manteve o estado ANTERIOR do TIC (o mesh/prim de
// sempre — nunca a troca silenciosa pela bola); o que FALTAVA era a CAUSA
// no TOAST: o «falha ao carregar mesh» de sempre não dizia CORROMPIDO nem
// mandava REIMPORTAR. AQUI: o último erro do GpuAssets diz «asset
// corrompido, reimporta» → o toast REPETE a ordem + o catálogo re-lista
// (a QUARENTENA renomeou o ficheiro p/ .corrupt — o picker deixa de o
// oferecer); outras causas → a linha curta do erro. O estado do picker
// (o mesh anterior no TIC) NÃO é tocado — só o DIAGNÓSTICO melhora.
void reportMeshPickFailure(int menuKind) {
    if (menuKind != 1) {
        return;   // só o seletor de MESH (texturas têm o seu próprio toast)
    }
    const std::string& merr = g_gpu.lastMeshError();
    if (merr.empty()) {
        return;   // sem causa registada — o toast do applyAssetPick basta
    }
    if (merr.find("corrompido") != std::string::npos) {
        showToast("asset corrompido, reimporta (renomeado .corrupt; causa "
                  "no engine.log)");
        elog::error("editor: pick FALHOU — asset em QUARENTENA (%s) — o "
                    "TIC mantém o mesh anterior; REIMPORTA o ficheiro "
                    "original", merr.c_str());
        refreshCatalog();   // o .corrupt saiu do catálogo (o picker re-lista)
    } else {
        char msg[128];
        std::snprintf(msg, sizeof(msg), "falha: %.96s", merr.c_str());
        showToast(msg);
    }
}

// 0.8.7 — o "Sim" do diálogo APLICAR-APÓS-IMPORT, EXTRAÍDO do corpo do
// frame() para função com NOME: o MESMO código corre no device (frame) e
// na suíte do hospedeiro (test_wiring087 — que inclui ESTE ficheiro). O
// import aplica ao TIC selecionado: applyAssetPick (o caminho do seletor)
// + clips/skin do glTF quando o mesh os traz.
void applyImportedAssetToSelectedTic() {
    // 0.8.11 — ÁUDIO: o "Sim" atribui o clip ao AudioPlayer do TIC
    // selecionado (e toca um PREVIEW de 1 s — o dono OUVE que importou)
    if (g_applyAsk.kind == 'a') {
        Tic* tsel = g_scene.get(g_editor.selected);
        AudioPlayer* au = tsel ? tsel->getComponent<AudioPlayer>() : nullptr;
        if (au) {
            au->clipPath = g_applyAsk.rel;
            char msg[96];
            std::snprintf(msg, sizeof(msg), "clip atribuido: %s",
                          g_applyAsk.rel.c_str());
            showToast(msg);
            elog::info("audio: clip '%s' atribuido ao TIC '%s'",
                       g_applyAsk.rel.c_str(), tsel->name.c_str());
        } else {
            showToast("selecione um TIC de Audio");
            elog::warn("audio: aplicar sem AudioPlayer no TIC selecionado");
        }
        g_applyAsk.open = false;
        g_editor.applyAsk = false;
        return;
    }
    // F3 (ANIM-IMPORT) — O KIND 'g' (animação .gm sozinha): o attach é
    // DIRETO pelo caminho (o .gm não vive no catálogo de meshes/texturas
    // — o dialogo veio do import só-animações) e o RETARGETING é por NOME
    // de joint ao esqueleto do TIC selecionado (attachGAnim conta e loga
    // o que não mapear — o toast diz o número)
    if (g_applyAsk.kind == 'g') {
        Tic* tsel = g_scene.get(g_editor.selected);
        if (tsel) {
            GAnimFile anim;
            std::string aerr;
            std::vector<u8> gmb;
            if (g_storage && g_storage->exists(g_applyAsk.rel) &&
                g_storage->readBytes(g_applyAsk.rel, gmb) && !gmb.empty() &&
                readGAnim(gmb.data(), gmb.size(), anim, aerr)) {
                u32 unmapped = 0;
                const u32 nClips = attachGAnim(g_scene, g_editor.selected,
                                               anim, &unmapped);
                if (nClips > 0) {
                    char msg[128];
                    if (unmapped > 0) {
                        std::snprintf(msg, sizeof(msg),
                                      "%u clip(s) — %u joint(s) sem "
                                      "correspondência (engine.log)",
                                      nClips, unmapped);
                    } else {
                        std::snprintf(msg, sizeof(msg),
                                      "%u clip(s) importados (timeline)",
                                      nClips);
                    }
                    showToast(msg);
                    LOGI("editor: %u clip(s) do %s no TIC '%s' (retarget "
                         "por nome; %u sem correspondência)",
                         nClips, g_applyAsk.rel.c_str(), tsel->name.c_str(),
                         unmapped);
                    const editor::TicSnap uBefore =
                        editor::snapTic(g_scene, g_editor.selected);
                    pushUndo(uBefore, g_scene.get(g_editor.selected));
                } else {
                    showToast("clips não entraram (nomes duplicados?)");
                    elog::warn("anim: 0 clips entraram do %s (todos "
                               "duplicados ou vazios?)",
                               g_applyAsk.rel.c_str());
                }
            } else {
                showToast("o .gm não relê (causa no engine.log)");
                elog::warn("anim: %s não relê (%s)",
                           g_applyAsk.rel.c_str(), aerr.c_str());
            }
        } else {
            showToast("selecione um TIC");
            elog::warn("anim: aplicar sem TIC selecionado");
        }
        g_applyAsk.open = false;
        g_editor.applyAsk = false;
        return;
    }
    // 0.8.10: as entradas do catálogo são CAMINHOS COMPLETOS — o match é
    // direto (a ref veio do import: assets/<x>.gmesh / .gtext)
    const std::vector<std::string>& cat =
        g_applyAsk.kind == 'm' ? g_catalog.meshes : g_catalog.textures;
    bool applied = false;
    for (size_t i = 0; i < cat.size(); ++i) {
        if (cat[i] == g_applyAsk.rel) {
            const int menuKind = g_applyAsk.kind == 'm' ? 1 : 2;
            // 0.8.12 — o pick do ficheiro i: picker de MESH tem none(1) +
            // cube(2) antes dos ficheiros (i+3); o de TEXTURA só none(1)
            // antes (i+2)
            const int pickOf = static_cast<int>(i) +
                               (g_applyAsk.kind == 'm' ? 3 : 2);
            elog::info("import: aplicando %s ao TIC selecionado (pick %d)",
                       g_applyAsk.rel.c_str(), pickOf);
            const editor::TicSnap uBefore =
                editor::snapTic(g_scene, g_editor.selected);
            const editor::AssetPickOutcome out = editor::applyAssetPick(
                g_scene, g_editor.selected, menuKind, pickOf, g_catalog,
                makeAssetResolvers(), g_editor.inspTexSlot);
            applied = out.applied;
            if (out.applied) {
                pushUndo(uBefore, g_scene.get(g_editor.selected));
            }
            if (out.toast[0] != '\0') {
                showToast(out.toast);
            }
            if (out.log[0] != '\0') {
                elog::info("%s", out.log);   // 0.8.9: idem (o "Sim" do import prova o fit uniforme no log)
            }
            // 0.10.6 (SAF-SEAM) — a CAUSA no toast quando o mesh FALHOU
            // («asset corrompido, reimporta» + o catálogo re-listado)
            if (!out.applied) {
                reportMeshPickFailure(menuKind);
            }
            // 0.8.7 — contagens do mesh APLICADO (o TIC tem meshes reais no
            // caminho do import; o applyAssetPick é puro — não desreferencia)
            if (out.applied) {
                if (const Tic* tNew = g_scene.get(g_editor.selected)) {
                    if (const MeshRenderer* mrNew =
                            tNew->getComponent<MeshRenderer>()) {
                        if (mrNew->mesh) {
                            elog::info("import: aplicado verts=%u idx=%u",
                                       mrNew->mesh->vertexCount(),
                                       mrNew->mesh->indexCount());
                        }
                    }
                }
            }
            // 0.8.10: ref CONVERTIDA (.gmesh) → clips+esqueleto do .gm
            // irmão (o mesmo attach do load de cenas); ref LEGADA
            // (gltf/glb) → o caminho de sempre (parse do modelo)
            if (g_applyAsk.kind == 'm') {
                const std::string gmRel = convert::ganimSiblingOf(
                    g_applyAsk.rel);
                GAnimFile anim;
                std::string aerr;
                std::vector<u8> gmb;
                if (!gmRel.empty() && g_storage && g_storage->exists(gmRel) &&
                    g_storage->readBytes(gmRel, gmb) && !gmb.empty() &&
                    readGAnim(gmb.data(), gmb.size(), anim, aerr)) {
                    const u32 nClips =
                        attachGAnim(g_scene, g_editor.selected, anim);
                    if (nClips > 0) {
                        showToast("clips importados (timeline)");
                        LOGI("editor: %u clip(s) do %s importados",
                             nClips, gmRel.c_str());
                    }
                } else {
                    std::string merr;
                    if (auto mdl = g_resources.model(g_applyAsk.rel, merr)) {
                        // 0.8.2 (F7): SKIN primeiro (os clips de JOINT
                        // só entram com o esqueleto presente)
                        const u32 nJoints =
                            gltfAttachSkin(g_scene, g_editor.selected, *mdl);
                        if (nJoints > 0) {
                            LOGI("editor: esqueleto importado (%u joints)",
                                 nJoints);
                        }
                        if (!mdl->animations.empty()) {
                            const u32 nClips = gltfAttachClips(
                                g_scene, g_editor.selected, *mdl);
                            if (nClips > 0) {
                                showToast("clips importados (timeline)");
                                LOGI("editor: %u clip(s) de animação "
                                     "importados de %s",
                                     nClips, g_applyAsk.rel.c_str());
                            }
                        }
                    }
                }
            }
            break;
        }
    }
    if (!applied) {
        // o catálogo não tem a ref (refresh falhou?): HONESTO no log — o
        // ficheiro está no projeto e aplica-se depois pelo seletor
        elog::warn("import: '%s' NÃO aplicado — fora do catálogo (aplique "
                   "pelo seletor do Inspector)",
                   g_applyAsk.rel.c_str());
    }
    g_applyAsk.open = false;
    g_editor.applyAsk = false;   // 0.8.7: as DUAS juntas — um stuck aqui é
                                 // um modal INVISÍVEL para sempre (backdrop
                                 // opaco sobre o editor = "engine travada")
}

// ---- F5.2: All Files Access — import/export por File API direta -------------

// forward: usado pelo handler de retorno e pelas tentativas
void beginExportToDownloads();

// F5.5 — LOG DE TRANSIÇÃO do all-files ("storage: all-files granted=1/0" —
// visível no log viewer do C33). force=true nos pontos onde TODO o valor
// observado deve sair (boot, retorno das definições, re-verificação no
// resume); nas tentativas de import/export só quando MUDA desde a última
// linha (sem spam — a mesma verificação corre a cada tentativa).
int g_grantedLogged = -1;   // último granted=N logado (-1 = nunca)

void logAllFilesGranted(bool granted, const char* where, bool force = false) {
    const int g = granted ? 1 : 0;
    if (!force && g == g_grantedLogged) {
        return;
    }
    g_grantedLogged = g;
    elog::info("storage: all-files granted=%d (%s)", g, where);
}

// VERIFICAÇÃO fresca da permissão (1 chamada JNI estática por tentativa —
// o utilizador pode ter ativado as definições sem voltar pela app)
bool storageGrantedNow(bool* outSupported) {
    bool mgr = false;
    const bool supported = storage::jniStorageApiSupported(&mgr);
    if (outSupported) {
        *outSupported = supported;
    }
    if (supported) {
        g_perm.setMode(mgr ? storage::Mode::AllFiles : storage::Mode::AppPrivate);
    }
    // F5.5: transição detetada numa TENTATIVA (ex.: o utilizador concedeu/
    // revogou nas definições do sistema e voltou sem passar pelo fluxo da
    // app) — só loga quando o valor é DIFERENTE da última linha.
    logAllFilesGranted(supported && mgr, "verificacao por tentativa");
    return supported && mgr;
}

// F5.5 — CAUDA do retorno das definições (toast claro + ação retomada 1×),
// SEM transição de estado: o chamador já fez onSettingsReturn (o
// onStorageResult diretamente, ou o resumeRecheck do APP_CMD_RESUME).
// A recusa NUNCA relança as definições (nenhum loop — a próxima tentativa
// é SEMPRE iniciada pelo utilizador).
void resumePendingAfterReturn(bool granted) {
    if (!granted) {
        showToast("acesso não ativado — modo app-private");
        return;
    }
    showToast("acesso concedido — File API direta");
    // retoma a ação que abriu o diálogo (1 import, 2 export; None = foi
    // aberto pelo Settings "Acesso a ficheiros…" — nada a retomar)
    const storage::Action act = g_perm.takePendingAction();
    if (act == storage::Action::Import) {
        // 0.8.7: retoma COMO O TOQUE original — o NAVEGADOR abre (as duas
        // flags; o mesmo caminho do attemptImport concedido, não o scan
        // antigo — o dono escolhe de ONDE for, galeria incluída)
        browserOpen(std::string(fileapi::kExternalRoot) + "/Download");
        g_editor.fileBrowser = true;
        elog::info("import: navegador ABERTO pos-concessao — retoma do "
                   "dialogo (flag fileBrowser=1)");
    } else if (act == storage::Action::Export) {
        beginExportToDownloads();
    }
}

// F5.5 — transição COMPLETA do retorno das definições (concedido ou não),
// pelo onActivityResult (onStorageResult): estado + toast + ação retomada.
void finishStorageReturn(bool granted) {
    g_perm.onSettingsReturn(granted);
    resumePendingAfterReturn(granted);
}

// handler injetado — chamado pelo bridge quando a Activity volta das
// definições (kReqAllFiles). NO THREAD DA ENGINE (pollResult no loop):
// re-verifica isExternalStorageManager e retoma a ação pendente.
void onStorageResult(void* /*user*/, const saf::SafResult& r) {
    if (r.request != storage::kReqAllFiles) {
        elog::warn("storage: resultado de req=%d ignorado (esperado %d)",
                   r.request, storage::kReqAllFiles);
        return;
    }
    bool mgr = false;
    const bool supported = storage::jniStorageApiSupported(&mgr);
    const bool granted = supported && mgr;
    logAllFilesGranted(granted, "retorno das definicoes", /*force=*/true);
    // F5.5: a transição inteira (estado + toast + ação retomada) vive em
    // finishStorageReturn — partilhada com a re-verificação do RESUME
    finishStorageReturn(granted);
    elog::info("storage: retorno das definicoes — supported=%d mgr=%d → %s "
               "(modo %s)", supported ? 1 : 0, mgr ? 1 : 0,
               granted ? "CONCEDIDO" : "negado/sem accao",
               storage::modeLabel(g_perm.mode()));
}

// 0.8.7: openImportScan (varredura Download/Documents + overlay de
// candidatos) foi REMOVIDO — o import é o NAVEGADOR 0.7.2 desde sempre no
// caminho concedido; a retoma pós-diálogo abre o MESMO navegador (o
// overlay de candidatos e o importCandidate ficam p/ o histórico dos
// testes do browser).

// EXPORT: mesh do TIC selecionado → /storage/emulated/0/Download/GOneVV/
// export/export_<nome>.obj (File API direta, visível no gestor de ficheiros)
// 0.10-M (PASSO 4): um mesh DE BLOCOS exporta pela TABELA (um bloco de
// cada vez materializado, numeração global — o pico de RAM é 1 bloco,
// nunca o modelo inteiro; o caminho do mesh único fica para os de sempre).
void beginExportToDownloads() {
    Tic* tsel = g_scene.get(g_editor.selected);
    MeshRenderer* mrs = tsel ? tsel->getComponent<MeshRenderer>() : nullptr;
    if (!mrs) {
        showToast("selecione um TIC com mesh");
        return;
    }
    std::string err;
    const MeshData* src = nullptr;
    MeshData cubeCopy;
    BlockMesh* bm = nullptr;
    if (!mrs->meshPath.empty()) {
        // o caminho dos blocos primeiro (a TABELA — sem carregar nada)
        bm = g_gpu.blockMeshIfOpen(mrs->meshPath);
        if (!bm) {
            g_gpu.mesh(mrs->meshPath);   // abre (se for o caminho de blocos)
            bm = g_gpu.blockMeshIfOpen(mrs->meshPath);
        }
        if (!bm) {
            src = g_resources.mesh(mrs->meshPath, err);   // mesh único
        }
    } else if (mrs->mesh == &g_cubeMesh) {
        cubeCopy = cubeToMeshData();
        src = &cubeCopy;
    }
    if (!bm && (!src || !src->ok())) {
        showToast("mesh não disponível p/ export");
        return;
    }
    char nameBuf[40];
    std::snprintf(nameBuf, sizeof(nameBuf), "%.30s", tsel->name.c_str());
    std::string outName = "export_" + std::string(nameBuf) + ".obj";
    for (char& c : outName) {
        if (c == '/' || c == '\\' || c == ':' || c == '#') c = '_';
    }
    std::string obj;
    if (bm) {
        // o STREAM por blocos: a TABELA manda, 1 bloco materializado de
        // cada vez (o pico é o bloco, não o modelo — o contrato do PASSO 4)
        ObjStreamBlock stream;
        objStreamBegin(stream, tsel->name);
        MeshData part;
        for (size_t bi = 0; bi < bm->table().size(); ++bi) {
            if (!bm->materializeBlock(bi, part, err)) {
                elog::error("fileapi: export %s FALHOU no bloco %zu — %s",
                            outName.c_str(), bi, err.c_str());
                showToast("falha ao exportar (causa no engine.log)");
                return;
            }
            const GMeshV3Block& blk = bm->table()[bi];
            const std::string mat = blk.materialIndex < bm->materials().size()
                ? bm->materials()[static_cast<size_t>(blk.materialIndex)]
                : std::string();
            objStreamAppend(stream, part,
                            "bloco " + std::to_string(bi), mat);
            part = MeshData{};   // o bloco morre AGORA (pico = 1 bloco)
        }
        obj = std::move(stream.out);
        elog::info("fileapi: export por BLOCOS de '%s' — %u blocos, %llu "
                   "verts, %llu tris (pico de RAM = 1 bloco)",
                   mrs->meshPath.c_str(), stream.blocks,
                   static_cast<unsigned long long>(stream.verts),
                   static_cast<unsigned long long>(stream.tris));
    } else {
        obj = exportObj(*src);
    }
    const std::string path = std::string(fileapi::kExternalRoot) + "/" +
                             fileapi::kExportRelDir + "/" + outName;
    if (fileapi::writeAll(path, obj.data(), obj.size())) {
        char msg[96];
        std::snprintf(msg, sizeof(msg), "exportado: %s/%s",
                      fileapi::kExportRelDir, outName.c_str());
        showToast(msg);
        elog::info("fileapi: export %s (%zu bytes) — File API direta",
                   path.c_str(), obj.size());
    } else {
        showToast("falha ao exportar (causa no engine.log)");
        elog::error("fileapi: export %s FALHOU — %s", path.c_str(),
                    fileapi::errnoText().c_str());
    }
}

// TENTATIVA de import: concedido → abre o NAVEGADOR (0.7.2: qualquer pasta
// + galeria, com o caminho visível); senão → DIÁLOGO (1ª vez do fluxo) com a
// ação pendente; bloqueado → mensagem HONESTA com a causa real
void attemptImport() {
    elog::info("import: toque no botão (projeto=%d granted-? a verificar)",
               g_projectReady ? 1 : 0);
    if (!g_projectReady) {
        showToast("sem projeto — import indisponível");
        elog::warn("import: SEM projeto — botão não faz nada (crie/abra um)");
        return;
    }
    bool supported = false;
    if (storageGrantedNow(&supported)) {
        // 0.8.7 (fix do wiring MORTO do C33 — "o botão Import não abre
        // nada"): o browserOpen põe g_browser.open mas o OVERLAY só desenha
        // com g_editor.fileBrowser TAMBÉM a true (gate do frame:
        // `g_editor.fileBrowser && g_browser.open`). Sem a segunda flag o
        // navegador "abria" INVISÍVEL — o toque chegava ao handler, o
        // estado abria, nada aparecia. As DUAS juntas, SEMPRE (o outro
        // call-site do seletor de textura já fazia assim — era o único
        // caminho que funcionava).
        browserOpen(std::string(fileapi::kExternalRoot) + "/Download");
        g_editor.fileBrowser = true;
        elog::info("import: navegador ABERTO (Download) — flag fileBrowser=1 "
                   "(o overlay desenha neste frame)");
        return;
    }
    const storage::BlockReason why =
        storage::blockReason(storage::handshakeOk(), supported);
    if (why == storage::BlockReason::None) {
        if (g_perm.requestAction(storage::Action::Import, true)) {
            g_editor.storageDialog = true;   // o main desenha o diálogo
            elog::info("storage: diálogo All Files aberto (import pendente)");
        }
        return;
    }
    showToast(storage::blockMessage(why));
    elog::error("storage: import bloqueado — %s", storage::blockMessage(why));
    if (why == storage::BlockReason::Unsupported) {
        // marca o estado Unsupported no fluxo (o Settings mostra app-private)
        g_perm.requestAction(storage::Action::Import, false);
    }
}

// TENTATIVA de export (mesma forma do import — mensagens honestas)
void attemptExport() {
    bool supported = false;
    if (storageGrantedNow(&supported)) {
        beginExportToDownloads();
        return;
    }
    const storage::BlockReason why =
        storage::blockReason(storage::handshakeOk(), supported);
    if (why == storage::BlockReason::None) {
        if (g_perm.requestAction(storage::Action::Export, true)) {
            g_editor.storageDialog = true;
            elog::info("storage: diálogo All Files aberto (export pendente)");
        }
        return;
    }
    showToast(storage::blockMessage(why));
    elog::error("storage: export bloqueado — %s", storage::blockMessage(why));
    if (why == storage::BlockReason::Unsupported) {
        g_perm.requestAction(storage::Action::Export, false);
    }
}

// escolha do DIÁLOGO ("Permitir"/"Cancelar") — processada no frame em que
// drawStorageDialog devolve != 0. O diálogo só existe pós-handshake, mas a
// Activity pode ter sido recriada entretanto — a falha do lançamento é
// diagnosticada com a causa REAL (handshake vs intent).
void onStorageDialogChoice(int choice) {
    if (choice == 1) {
        g_perm.dialogAccept();
        if (g_perm.consumeOpenSettings()) {
            if (storage::jniOpenAllFilesSettings()) {
                elog::info("storage: %s lançada — à espera do retorno",
                           storage::kSettingsAction);
            } else {
                g_perm.dialogCancel();
                if (!storage::handshakeOk()) {
                    showToast("ponte Java indisponível (handshake)");
                    elog::error("storage: lançamento de %s FALHOU — ponte Java "
                                "indisponível (handshake)",
                                storage::kSettingsAction);
                } else {
                    showToast("não consegui abrir as definições");
                    elog::error("storage: lançamento de %s FALHOU (handshake "
                                "OK — intent sem activity no aparelho?)",
                                storage::kSettingsAction);
                }
            }
        }
    } else if (choice == 2) {
        g_perm.dialogCancel();
        showToast("sem acesso — modo app-private");
        elog::info("storage: utilizador recusou (modo app-private)");
    }
}

// IMPORT: copia o candidato escolhido para o projeto (por extensão:
// obj/gltf/glb → meshes/, png → textures/) — File API lê, FsStorage grava
void importCandidate(size_t idx) {
    if (idx >= g_importCands.size() || !g_storage) {
        return;
    }
    const fileapi::Candidate& c = g_importCands[idx];
    std::vector<u8> bytes;
    if (!fileapi::readAll(c.path, bytes) || bytes.empty()) {
        showToast("leitura falhou (causa no engine.log)");
        return;
    }
    const char* dir = (c.kind == 'm') ? Project::kDirMeshes
                                      : Project::kDirTextures;
    // nome de destino sanitizado
    std::string safe = c.name;
    for (char& ch : safe) {
        if (ch == '/' || ch == '\\' || ch == ':') ch = '_';
    }
    const std::string rel = std::string(dir) + "/" + safe;
    if (g_storage->writeBytes(rel, bytes.data(), bytes.size())) {
        refreshCatalog();
        elog::info("fileapi: import %s (%zu bytes) de %s", rel.c_str(),
                   bytes.size(), c.path.c_str());
        // 0.8.5: MESMO wiring do browserImportFile — aplicar-após-import
        // com o diálogo (as DUAS flags: g_applyAsk E g_editor.applyAsk; era
        // o 2.º caminho de import que também nunca perguntava)
        Tic* tsel = g_scene.get(g_editor.selected);
        if (tsel && tsel->getComponent<MeshRenderer>()) {
            g_applyAsk.open = true;
            g_applyAsk.kind = c.kind;
            g_applyAsk.rel = rel;
            g_applyAsk.fileName = c.name;
            g_editor.applyAsk = true;
        } else {
            char msg[96];
            std::snprintf(msg, sizeof(msg), "importado: %s", rel.c_str());
            showToast(msg);
        }
    } else {
        showToast("falha ao gravar no projeto");
        elog::error("fileapi: import %s — gravação no projeto falhou",
                    rel.c_str());
    }
}

// rótulo curto do formato p/ a status line (F5.1-D)
const char* shortTexFormat(CompressedFormat f) {
    switch (f) {
        case CompressedFormat::RGBA8:     return "rgba";
        case CompressedFormat::ETC2_RGB:  return "etc2";
        case CompressedFormat::ETC2_RGBA: return "eac";
        case CompressedFormat::ASTC_4x4:  return "astc4";
        case CompressedFormat::ASTC_6x6:  return "astc6";
        default:                          return "?";
    }
}

// 0.6.8: ENTRA no play — snapshot da pose + menus fechados (em play não há
// edição; ao parar, os PAINÉIS voltam exatamente — scroll/seleção vivem
// fora das flags de overlay e ficam intactos)
void enterPlayMode() {
    g_editor.playMode = true;
    g_editor.paused = false;   // FASE UI B: o play arranca A CORRER
    g_playWindow = PlayWindowState{};   // 1.2.29: a janela da sessão
                                         // ANTERIOR morre (a UI publica a
                                         // NOVA ao montar — sem isto o
                                         // Play nascia JÁ recortado ao
                                         // rect VELHO por 1-2 frames)
    editor::closeAllOverlays(g_editor);
    g_playUi.armed = false;   // 0.7.0: nenhum on-click armado atravessa a transição
    closePlayInputText();   // 1.2.7: nenhum foco atravessa a transição
    g_playScroll = ui::ScrollDrag{};   // ...nem um drag de scroll a meio
    g_playValue = ui::ValueWidgetDrag{};   // 1.2.22: ...nem um slider/toggle
    // 0.8.0 (F7): o preview da timeline MORRE na transição (restaura a pose
    // de editor ANTES do snapshot — o play de jogo captura a pose limpa)
    timeline::stopPreview(g_scene, g_timeline.previewTic, g_timeline);
    playSnapshotCapture(g_scene, g_playSnap);
    // 0.8.0 (F7): TODOS os players arrancam do zero em Play (o critério de
    // aceitação: "em Play objeto/UI anima")
    auto& players = g_scene.components().animators();
    for (u32 i = 0; i < players.size(); ++i) {
        AnimationPlayer& pl = players.at(i);
        const Tic* ownerTic = g_scene.get(players.owner(i));
        pl.playing = ownerTic && ownerTic->active;
        pl.time = 0.0f;
        pl.resetDir();
    }
    g_animSystem.enabled = true;
    g_voni.playEnabled = true;   // 0.9.2: scripts arrancam (autoPlay)
    audioEnterPlay();   // 0.8.11: autoplay dos AudioPlayers
    LOGI("ui: modo play — snapshot de %u transforms / %u bodies / %u ui-elems; "
         "%u animation player(s) a tocar",
         (unsigned)g_playSnap.transforms.size(),
         (unsigned)g_playSnap.bodies.size(),
         (unsigned)g_playSnap.uiElems.size(),
         (unsigned)players.size());
}

// 0.6.8: SAI do play — repõe a pose de editor (PlaySnapshot intacto) e a UI
// de EDITOR volta com os painéis nos seus sítios exatos
// 1.2.12 (ADR-008 · FASE 5) — O PASSO DOS NPCs em Play: DEPOIS da física
// (o anel de triggers está fresco: a área de deteção é um Collider trigger
// do TIC; a deteção conta os pares DELE). O Y segue o terreno ATIVO (o
// MESMO terrainWorldHeight dos corpos); o diálogo ligado abre 1× por
// entrada. Função SÉPARADA porque o harness do c33_virtual não passa pelo
// android_main — chama este passo DIRETO (o MESMO código do device).
static void npcPlayStep(f32 dt) {
    const auto& evs = g_physics.lastTriggerEvents();
    auto& npcsAll = g_scene.components().npcs();
    for (u32 i = 0; i < npcsAll.size(); ++i) {
        Tic* nTic = g_scene.get(npcsAll.owner(i));
        if (!nTic || !nTic->active) {
            continue;
        }
        NpcComp& nc = npcsAll.at(i);
        npc::Step st;
        for (const auto& ev : evs) {
            if (ev.triggerOwner != nTic->handle) {
                continue;
            }
            if (ev.enter) {
                ++st.enters;
            } else {
                ++st.exits;
            }
        }
        npc::tick(
            g_scene, *nTic, nc, dt, st, nullptr,
            [](void*, const char* nome) {
                std::string err;
                if (!dialogOpenByName(nome, err)) {
                    elog::warn("npc: o diálogo '%s' não abriu — %s",
                               nome, err.c_str());
                } else {
                    LOGI("npc: diálogo '%s' aberto pela deteção", nome);
                }
                return true;
            },
            [](void*, f32 x, f32 z, f32* outY) {
                // o terreno ATIVO (o MESMO dos corpos — 1.º terreno
                // visível/ativo da cena)
                auto& ts = g_scene.components().terrains();
                for (u32 ti = 0; ti < ts.size(); ++ti) {
                    const Handle th = ts.owner(ti);
                    Tic* tTic = g_scene.get(th);
                    const TerrainComp* tc = &ts.at(ti);
                    const Transform3D* ttr =
                        g_scene.components().transforms().find(th);
                    if (!tTic || !tTic->active || !tTic->visible ||
                        !tc->active || !ttr) {
                        continue;
                    }
                    const f32 hY = terrain::terrainWorldHeight(*tc, *ttr,
                                                               x, z);
                    if (hY > -1e29f) {
                        *outY = hY;
                        return true;
                    }
                }
                return false;   // sem terreno — o Y do autor fica
            });
    }
}

void leavePlayMode() {
    g_editor.playMode = false;
    g_editor.paused = false;   // FASE UI B: sair do play descongela o mundo
    g_playWindow = PlayWindowState{};   // 1.2.29: a janela morre com o Play
                                         // (o editor volta ao rect DELE — o
                                         // buraco publicado pela UI; nunca
                                         // um rect de jogo no editor)
    g_playWindowDiag = PlayWindowDiagState{};   // 1.2.30: o contorno idem —
                                         // o flag nunca fica pendurado true
                                         // depois do Play (o harness aferra)
    closePlayInputText();   // 1.2.7: o foco/teclado morrem com o Play
    g_playScroll = ui::ScrollDrag{};   // ...e o drag de scroll com ele
    g_playValue = ui::ValueWidgetDrag{};   // 1.2.22: ...e o gesto de valor
    g_uiPresses.clear();   // 1.2.11: os presses não sobrevivem ao Play
    dialogCloseAll();   // 1.2.12: o painel de diálogo e as vozes das escolhas morrem com o Play
    audioLeavePlay();   // 0.8.11: o sandbox de áudio também morre
    g_animSystem.enabled = false;   // 0.8.0: animação só avança em Play
    g_voni.playEnabled = false;   // 0.9.2: runs de Play morrem (as do
    g_voni.stopPlayRuns();        // editor Run continuam até o Stop)
    playSnapshotRestore(g_scene, g_playSnap);
    // 0.8.0 (F7): players PARADOS no zero (o Play é sandbox — o estado de
    // edição nunca herda "a meio de um clip")
    auto& players = g_scene.components().animators();
    for (u32 i = 0; i < players.size(); ++i) {
        AnimationPlayer& pl = players.at(i);
        pl.playing = false;
        pl.time = 0.0f;
        pl.resetDir();
    }
    LOGI("ui: modo editor — pose restaurada (%u transforms, %u ui-elems)",
         (unsigned)g_playSnap.transforms.size(),
         (unsigned)g_playSnap.uiElems.size());
}

// F4: alimenta os TouchControls ativos (só em modo Play) e devolve a máscara
// de slots reclamados (a câmara ignora esses dedos)
// 0.12-X — O OLHAR (camdrag): o acumulador + o rasto por slot dos dedos de
// olhar. O frame() soma o delta (pos-atual − pos-anterior) dos dedos que a
// UI NÃO reclamou (controlos/canvas/gizmo), SÓ em Play; o tick da V.ONI
// consome pelo Host::lookDelta (o padrão do g_physics.frame.fwd — o frame
// alimenta, o passo fixo seguinte consome). O dedo nasce com a máscara do
// frame do press: se nasceu num controlo, NUNCA é olhar (a regra F3 do dono
// do gesto).
struct LookTrack {
    bool down = false;       // o slot está a ser rastreado (nasceu livre)
    bool claimed = false;    // nasceu reclamado pela UI — nunca é olhar
    f32  x = 0.0f, y = 0.0f; // último pos (px ecrã)
};
LookTrack g_lookTrack[kMaxPointerSlots];   // o acumulador (g_lookDx/Dy)
                                           // vive junto ao voniInstallHooks

// 0.12-Z F1 — O RESET DOS CACHES DE HIT-TEST (o retângulo da viewport e o
// estado do gizmo recalculam no resume/resize — os caches de ecrã velhos
// apontavam janelas que já não existem)
void editorRecalcHitCaches() {
    g_gizmo = gizmo::GizmoState{};
    g_grab = gizmo::Grab{};
    g_gizmoBeforeValid = false;
    for (int s = 0; s < static_cast<int>(kMaxPointerSlots); ++s) {
        g_lookTrack[s] = LookTrack{};
    }
}

// 0.12-Z F3 — A DETEÇÃO E A RECUPERAÇÃO DO CONTEXTO PERDIDO (o dono):
// sondas BARATAS por frame (o contexto/surface EGL vivos + glIsProgram do
// shader principal + glIsTexture de uma textura-chave) e o glGetError em
// SÉRIE (um erro isolado NÃO é perda — o GLES tem erros benignos nas
// bordas; 30 seguidos sim). A recuperação reusa o gestor da F1: invalida
// TUDO, recria a partir de CPU/ficheiros, repõe a câmara e o estado de
// interação. O indicador de saúde mostra «GL: RECRIADO n» (o dono vê).
u32 g_contextRecreations = 0;   // o contador do indicador de saúde
} // namespace — F4-Z2: a caixa negra vive FORA do unnamed (o harness
             // inclui main.cpp dentro de UM namespace anónimo: um namespace
             // vv daqui dentro criava o unnamed::vv ambíguo)
namespace vv { namespace blackbox {

// LINKAGE INTERNO (static): main.cpp é incluído como TU único pelos
// harnesses (o padrão da casa) — símbolos externos aqui = multiple
// definition na ligação dos testes. Cada TU tem a sua cópia.
static void arm(const char* why) {
    std::snprintf(g_blackboxWhy, sizeof(g_blackboxWhy), "%s", why);
    g_blackboxPending.store(true);
}

static const char* hostDir() {
    return elog::dir();
}

static std::string buildText() {
    // a hora local (o snapshot é um documento — leva selo de tempo)
    char quando[64];
    {
        std::time_t t = ::time(nullptr);
        struct tm tmv;
        ::localtime_r(&t, &tmv);
        std::strftime(quando, sizeof(quando), "%Y-%m-%d %H:%M:%S", &tmv);
    }
    char linha[512];
    std::string out;
    out.reserve(8192);
    out += "== CAIXA NEGRA G.ONE VV ==\n";
    std::snprintf(linha, sizeof(linha), "gatilho: %s\n", g_blackboxWhy);
    out += linha;
    std::snprintf(linha, sizeof(linha), "quando: %s\n", quando);
    out += linha;
    std::snprintf(linha, sizeof(linha), "GL_RENDERER: %s\n",
                  g_bbGlRenderer[0] ? g_bbGlRenderer : "(sem GL no frame)");
    out += linha;
    std::snprintf(linha, sizeof(linha), "GL_VERSION: %s\n",
                  g_bbGlVersion[0] ? g_bbGlVersion : "(sem GL no frame)");
    out += linha;
    std::snprintf(linha, sizeof(linha),
                  "contexto: %u recriacoe(s) desde o boot\n",
                  g_contextRecreations);
    out += linha;
    std::snprintf(linha, sizeof(linha), "estado do frame: %s\n",
                  g_statusLine[0] ? g_statusLine : "(sem status)");
    out += linha;
    std::snprintf(linha, sizeof(linha),
                  "camara: target=(%.2f, %.2f, %.2f) yaw=%.4f pitch=%.4f "
                  "dist=%.3f fovY=%.4f near=%.3f far=%.1f\n",
                  (double)g_camera.target.x, (double)g_camera.target.y,
                  (double)g_camera.target.z, (double)g_camera.yaw,
                  (double)g_camera.pitch, (double)g_camera.dist,
                  (double)g_camera.fovY, (double)g_camera.nearZ,
                  (double)g_camera.farZ);
    out += linha;
    std::snprintf(linha, sizeof(linha),
                  "viewport 3D: (%.0f, %.0f, %.0f x %.0f)%s\n",
                  (double)g_bbVpRect.x, (double)g_bbVpRect.y,
                  (double)g_bbVpRect.w, (double)g_bbVpRect.h,
                  g_bbVpValid ? "" : " (ainda sem rect)");
    out += linha;
    static const char* kGizmoModo[] = {"Mover", "Rodar", "Escalar"};
    const u32 gm = static_cast<u32>(g_gizmo.mode);
    std::snprintf(linha, sizeof(linha),
                  "gizmo: modo=%s eixoAtivo=%d hover=%d\n",
                  gm < 3u ? kGizmoModo[gm] : "?",
                  static_cast<int>(g_gizmo.active),
                  static_cast<int>(g_gizmo.hovered));
    out += linha;
    {
        u32 vivos = 0;
        char ptrs[256];
        ptrs[0] = 0;
        size_t used = 0;
        for (u32 sl = 0; sl < kMaxPointerSlots; ++sl) {
            if (!g_input.pressed(sl)) continue;
            f32 px = 0.0f, py = 0.0f;
            g_input.pos(sl, px, py);
            int n = std::snprintf(ptrs + used, sizeof(ptrs) - used,
                                  "%s%u(%.0f,%.0f)", vivos ? " " : "", sl,
                                  (double)px, (double)py);
            if (n < 0 || used + static_cast<size_t>(n) >= sizeof(ptrs)) break;
            used += static_cast<size_t>(n);
            ++vivos;
        }
        std::snprintf(linha, sizeof(linha),
                      "ponteiros: %u vivo(s)%s%s\n", vivos,
                      vivos ? " — " : "", ptrs);
        out += linha;
    }
    {
        const Tic* tsel = g_scene.get(g_editor.selected);
        const Environment* env = tsel ? tsel->getComponent<Environment>()
                                      : nullptr;
        if (env) {
            std::snprintf(linha, sizeof(linha),
                          "WE (TIC selecionado): skyType=%u fogDensity=%.4f "
                          "ambient=%.3f\n",
                          static_cast<unsigned>(env->skyType),
                          (double)env->fogDensity, (double)env->ambient);
        } else {
            std::snprintf(linha, sizeof(linha),
                          "WE (TIC selecionado): sem Environment\n");
        }
        out += linha;
    }
    std::snprintf(linha, sizeof(linha),
                  "recursos GL (nascidos/mortos): Program %u/%u Buffer %u/%u "
                  "Vao %u/%u Texture %u/%u Fbo %u/%u\n",
                  gldbg::createdOf(gldbg::Kind::Program),
                  gldbg::destroyedOf(gldbg::Kind::Program),
                  gldbg::createdOf(gldbg::Kind::Buffer),
                  gldbg::destroyedOf(gldbg::Kind::Buffer),
                  gldbg::createdOf(gldbg::Kind::Vao),
                  gldbg::destroyedOf(gldbg::Kind::Vao),
                  gldbg::createdOf(gldbg::Kind::Texture),
                  gldbg::destroyedOf(gldbg::Kind::Texture),
                  gldbg::createdOf(gldbg::Kind::Fbo),
                  gldbg::destroyedOf(gldbg::Kind::Fbo));
    out += linha;
    out += "== ULTIMAS 200 LINHAS DO ENGINE.LOG ==\n";
    std::vector<std::string> tail;
    elog::readTail(tail, 200);
    for (const std::string& ln : tail) {
        out += ln;
        out += "\n";
    }
    return out;
}

static bool waitIdle(int timeoutMs) {
    // só testes/harness: espera o job terminar (o CI não faz spin forever)
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - t0)
               .count() < timeoutMs) {
        if (!g_blackboxJob.active.load() ||
            (g_blackboxJob.active.load() && g_blackboxJob.done.load())) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return !g_blackboxJob.active.load();
}

}} // namespace vv::blackbox


namespace {  // F4-Z2: reabre o unnamed do main
u32 g_glErrorStreak = 0;        // os glGetError seguidos (o limiar 30)
u32 g_recoveryCooldown = 0;     // os frames de espera entre tentativas
u32 g_simulateLossFrames = 0;   // 0.12-Z F4: o botão «simular perda»
                                // (1 frame de sonda morta — a recuperação
                                // REAL corre o ciclo completo, sem atalho)

static constexpr u32 kGlErrorStreakMax = 30;   // ~0.5 s a 60 fps
static constexpr u32 kRecoveryCooldownFrames = 30;

bool contextLostNow() {
    // 0.12-Z F4: a SIMULAÇÃO (o botão do dono) — o teste da recuperação
    // sem matar o EGL de verdade: 1 frame com a sonda a ver morte
    if (g_simulateLossFrames > 0) {
        --g_simulateLossFrames;
        return true;
    }
    // (1) o EGL: contexto/surface nulos = perdido (a sonda mais barata)
    if (eglGetCurrentContext() == EGL_NO_CONTEXT ||
        eglGetCurrentSurface(EGL_DRAW) == EGL_NO_SURFACE) {
        return true;
    }
    // (2) as sondas GL: o programa da UI e a textura branca (o handle 0
    //     depois do boot é perdido por definição)
    if (glIsProgram(g_renderer.uiProgram()) != GL_TRUE ||
        glIsTexture(g_renderer.whiteTexture()) != GL_TRUE) {
        return true;
    }
    // (3) 0.12-Z2-F1BIS: o RETORNO do último eglSwapBuffers (o achado da
    // auditoria — o EGL_FALSE era ignorado; hoje alimenta a sonda).
    // F1-R AFIADO POR CAUSA: só EGL_CONTEXT_LOST/EGL_BAD_ALLOC são perda
    // de contexto por spec (EGL 1.5 §2.4) — o BAD_SURFACE/
    // BAD_NATIVE_WINDOW é a JANELA morta e espera o TERM/INIT do sistema
    // (o desenho do swapAndWatch; a sonda NÃO recupera a surface sem o
    // ANativeWindow novo). O ackSwapLoss do contextRecover impede a
    // sonda de re-ver a falha ANTIGA já tratada no mesmo frame.
    if (!g_egl.lastSwapOk()) {
        const EGLint swErr = g_egl.lastSwapError();
        if (swErr == EGL_CONTEXT_LOST || swErr == EGL_BAD_ALLOC) {
            return true;
        }
    }
    return false;
}

void contextRecover(const char* why) {
    ++g_contextRecreations;
    elog::warn("gldebug: CONTEXTO PERDIDO (%s) — a recuperação #%u começa",
               why, g_contextRecreations);
    // 0.12-Z2 F1-R: a perda do swap foi ACEITE (o swapAndWatch ou esta
    // sonda tratou-na) — o lastSwapOk_ volta a true para a sonda do
    // frame seguinte NÃO re-disparar a falha antiga (o lastSwapError_
    // fica: o pin troca-o a ferro — «nunca esquece»)
    g_egl.ackSwapLoss();
    // o reset do ESTADO DE INTERAÇÃO na perda (o dono: o gesto atual, os
    // ponteiros, o gizmo agarrado, o eixo, o drag, a hit-test cache)
    editorRecalcHitCaches();
    g_input.resetAll();
    // os assets da GPU ficam órfãos — os MeshRenderers desligam e o
    // GpuAssets liberta (o recarregamento é LAZY pela CPU, como no term)
    detachRenderersFromGpu();
    g_gpu.releaseAll();
    // 0.12-Z2-F1BIS (auditoria, achado 2): os MESHES DE PRIM morrem AQUI
    // também — o term chama primMeshesDestroyAll() e a recuperação NÃO
    // chamava: os VAO/VBO/EBO dos prims ficavam órfãos até à cova correr
    // num frame posterior (o delete de ids mortos é no-op por spec, mas é
    // a única família fora da sincronia do ciclo)
    primMeshesDestroyAll();
    // as camadas (fontes/quad/grid/sky/partículas/renderer) pela FONTE
    // ÚNICA da F1
    g_glResources.invalidateAll();
    if (!g_glResources.recreateAll()) {
        elog::error("gldebug: a recuperação #%u FALHOU (%s) — nova "
                    "tentativa em %u frames",
                    g_contextRecreations, g_glResources.lastFailed(),
                    kRecoveryCooldownFrames);
        g_recoveryCooldown = kRecoveryCooldownFrames;
        return;
    }
    cameraEnsureSane();
    // F4-Z2 (o contrato do vidro — Renderer.h:67): o MUNDO atrás mudou
    // (todos os objetos GL recriados) — o vidro invalida; o consumidor
    // (captureGlass) está dormente desde o D-2, o sinal fica pronto
    g_renderer.glassInvalidate();
    // F4-Z2: o AUTO-SAVE da caixa negra na RECRIAÇÃO de contexto (o dono:
    // «auto-save … quando o contexto é recriado») — o snapshot sai no fim
    // do frame corrente (o primeiro frame da vida nova do GL)
    {
        char bbw[96];
        std::snprintf(bbw, sizeof(bbw), "contexto recriado #%u",
                      g_contextRecreations);
        blackbox::arm(bbw);
    }
    elog::warn("gldebug: recuperação #%u COMPLETA (as sondas voltaram)",
               g_contextRecreations);
}

// a sonda por frame (o TOPO do frame() — barata: 2 chamadas EGL + 2 glIs*)
void contextEnsureAlive() {
    if (g_recoveryCooldown > 0) {
        --g_recoveryCooldown;
        return;
    }
    if (contextLostNow()) {
        contextRecover("sonda (contexto/programa/textura mortos)");
        return;
    }
    // o glGetError em série (o dono pede-o por frame; o limiar é a cura
    // do falso positivo dos erros benignos)
    if (glGetError() != GL_NO_ERROR) {
        if (++g_glErrorStreak >= kGlErrorStreakMax) {
            g_glErrorStreak = 0;
            contextRecover("glGetError em série");
        }
    } else {
        g_glErrorStreak = 0;
    }
}

// 0.12-Z2 F1: O SWAP TRATADO — eglSwapBuffers devolve EGL_FALSE com
// EGL_CONTEXT_LOST (0x300E) quando a GPU do device morre; o retorno era
// IGNORADO (a perda só era apanhada pela sonda do frame SEGUINTE — e só
// se o glIsProgram visse a morte). AQUI: a falha é observada no MESMO
// frame; EGL_CONTEXT_LOST/EGL_BAD_ALLOC (perda de contexto por spec do
// EGL 1.5 §2.4) disparam a recuperação REAL (o gestor da F1 — as camadas
// recriadas no MESMO frame, a cena religada pelo rebind); os outros
// erros (BAD_SURFACE/BAD_NATIVE_WINDOW — a JANELA morreu, não o
// contexto) ficam no log e esperam o TERM/INIT que o sistema manda
// (recuperar a surface SEM o ANativeWindow novo é impossível por
// construção — a recuperação parcial deixaria um swap morto em loop).
void swapAndWatch() {
    if (g_egl.swap()) {
        g_viewportRenderMeter.present(nowSeconds());
        return;
    }
    g_viewportRenderMeter.reset();
    const EGLint err = g_egl.lastSwapError();
    elog::warn("gldebug: o swap FALHOU (0x%x) — %s", err,
               err == EGL_CONTEXT_LOST ? "CONTEXTO PERDIDO" : "surface");
    if (err == EGL_CONTEXT_LOST || err == EGL_BAD_ALLOC) {
        contextRecover("EGL_CONTEXT_LOST no eglSwapBuffers");
    }
}

u32 feedTouchControls(f32 w, f32 h, bool& outDrawn, TouchControls** outTc,
                      u32 preClaimed = 0) {
    u32 claimed = 0;
    outDrawn = false;
    *outTc = nullptr;
    if (!g_editor.playMode) {   // 0.6.8: modo de UI no EditorState
        return 0;
    }
    auto& tcs = g_scene.components().touchControls();
    TouchControls* first = nullptr;
    for (u32 i = 0; i < tcs.size(); ++i) {
        Tic* t = g_scene.get(tcs.owner(i));
        if (!t || !t->active) {
            continue;
        }
        TouchControls& tc = tcs.at(i);
        if (!first) {
            first = &tc;
            *outTc = &tc;
            outDrawn = true;
        }
        for (u32 s = 0; s < kMaxPointerSlots; ++s) {
            // 1.2.7 (ADR-005 P1): os slots do TECLADO in-app NUNCA chegam
            // aqui (o pre-claim do diálogo — é do PRESS EDGE: um dedo JÁ no
            // joystick continua dele; o joystick segue livre FORA do diálogo)
            if (preClaimed & (1u << s)) {
                continue;
            }
            // F4.2: w/h chegam como ÁREA ÚTIL; o toque vem em coords de ecrã
            // → converte para o espaço do layout dos controlos (mesma
            // transformação que drawTouchControls usa ao desenhar)
            if (g_input.pressed(s)) {
                f32 x, y;
                g_input.pos(s, x, y);
                if (tc.touchBegin(s, x - g_ui.safeLeft(), y - g_ui.safeTop(), w, h)) {
                    claimed |= (1u << s);
                }
            } else if (g_input.down(s) && tc.ownsSlot(s)) {
                f32 x, y;
                g_input.pos(s, x, y);
                tc.touchMove(s, x - g_ui.safeLeft(), y - g_ui.safeTop());
                claimed |= (1u << s);
            }
            if (g_input.released(s) || (!g_input.down(s) && tc.ownsSlot(s))) {
                tc.touchEnd(s);
            }
        }
    }
    return claimed;
}
// ---------------------------------------------------------------------------

f32    g_fps = 0.0f;
double g_fpsAccum = 0.0;
u32    g_fpsFrames = 0;
// 0.12-Z2 F2: o detector do DUPLO TOQUE no vazio (o Repor câmara)
double s_lastEmptyTapT = 0.0;
f32    s_lastEmptyTapX = 0.0f;
f32    s_lastEmptyTapY = 0.0f;

// 1.2.28 (R-086): a sonda glcaps da 1.2.26 SAIU do caminho crítico (a
// regra do hotfix: o boot volta ao nível da 1.2.25 — NADA entre o EGL
// init e a cena além dos passos de sempre). As capacidades do driver
// continuam acessíveis pelo diagnóstico do Settings quando o motor JÁ
// está vivo; o boot NÃO pergunta nada ao GL além dos passos de sempre.

void onAppCmd(android_app* app, i32 cmd) {
    switch (cmd) {
        case APP_CMD_INIT_WINDOW: {
            // 0.6.7 — diagnóstico do lifecycle: o 2º (e seguintes)
            // INIT_WINDOW nesta execução são RE-CRIAÇÕES do contexto EGL
            // (voltar do fundo/recents/reentrar no editor sem matar a app).
            // Neste caso NENHUM recurso GL do ciclo anterior sobrevive — o
            // TERM_WINDOW destruiu-os todos — e o boot abaixo re-cria e
            // re-upe TUDO (fonte, cubo, grid, renderer, assets do g_gpu).
            const bool contextRecreated = (g_windowTerms > 0);
            ++g_windowInits;
            if (contextRecreated) {
                elog::warn("lifecycle: INIT_WINDOW #%u (+%.2fs desde o "
                           "boot) — contexto EGL RE-CRIADO (janela re-aberta "
                           "sem matar a app; recursos GL do ciclo anterior "
                           "foram libertos no TERM_WINDOW #%u — re-upload de "
                           "tudo)", g_windowInits, nowSeconds() - g_bootTime,
                           g_windowTerms);
            }
            // F5.1-hotfix: boot em passos numerados — cada passo escreve
            // "[boot N/6] <nome> OK/FALHOU" no engine.log. A ordem dentro
            // do INIT_WINDOW segue a numeração (contentRect → fonts →
            // renderer → scene); storage/physics já correram no android_main.
            // 1.2.28 (R-086 · O BOOT PASSIVO): os marcadores seguem (o
            // engine.log + o boot-trace.txt + os átomicos do BootTrace —
            // ZERO mutex no caminho); o watchdog e o publishBootState da
            // 1.2.26/1.2.27 SAÍRAM (a regra do hotfix: o nível da 1.2.25).
            // A RE-ARMAÇÃO do poll: CADA ciclo de boot volta a permitir o
            // snapshot mínimo na thread do POLL (a rotação que falha a meio
            // NÃO deixa a UI com o snapshot velho ready=true; o 1.º publish
            // completo desarma — um store relaxado, zero mutex).
            boottrace::setPollBoot(true);
            boottrace::setStep(boottrace::kStep1);
            if (!g_egl.init(app->window)) {
                elog::error("[boot 1/6] contentRect FALHOU (EGL init)");
                bootMark(1, "contentRect (EGL init)", false,
                         "eglInitialize falhou — o passo 1 do arranque");
                break;
            }
            g_renderer.resize(g_egl.width(), g_egl.height());
            applyContentRect(app);   // F4.2: safe-area desde o primeiro frame
            elog::info("[boot 1/6] contentRect OK (surface %dx%d)",
                       (int)g_egl.width(), (int)g_egl.height());
            bootMark(1, "contentRect (EGL init)", true);
            boottrace::setStep(boottrace::kStep3);
            // F1 sem assets: fonte do sistema (primeira que existir vence).
            // 0.6.7: após TERM_WINDOW o atlas está destruído (tex_ == 0) →
            // isto é um RE-BAKE + RE-UPLOAD no contexto novo. O guard do
            // loadFromPaths só evita o upload duplicado no MESMO contexto.
            // 0.12-Z F1: a fonte recria PELO GESTOR (a camada "font")
            if (!g_glResources.recreateLayer("font")) {
                elog::error("[boot 3/6] fonts FALHOU — nenhuma fonte do sistema — UI sem texto");
                bootMark(3, "fontes", false,
                         "nenhuma fonte do sistema — a UI fica sem texto");
            } else {
                elog::info("[boot 3/6] fonts OK (sistema, 28px)%s",
                           contextRecreated
                               ? " — RE-UPLOAD no contexto novo (lifecycle)"
                               : "");
                bootMark(3, "fontes", true);
            }
            g_ui.init();
            g_ui.setFont(&g_font);
            // FASE UI H: o 2.º ATLAS — o MONO do código (o editor de
            // script). Falhou (OEM enxuto/hospedeiro)? O monoMode cai para
            // o sans de sempre — o editor NUNCA fica sem texto.
            // 0.12-Z F1: PELO GESTOR (a camada "font-mono"; a falha é
            // ACEITÁVEL — o mono cai para o sans de sempre)
            if (g_glResources.recreateLayer("font-mono")) {
                elog::info("[boot 3/6] font MONO OK (o código do editor em "
                           "mono)");
            } else {
                elog::warn("[boot 3/6] font MONO FALHOU — o código do "
                           "editor segue no sans (degradação honesta)");
            }
            g_ui.setMonoFont(&g_fontMono);
            // 0.7.0: resolver de texturas da UI criável (elemento Image — ref
            // relativa → Texture do GpuAssets; o mesmo cache do material)
            g_ui.setImageResolver([](const std::string& ref) -> const Texture* {
                std::string warn;
                return g_gpu.texture(ref, &warn);
            });
            // F3: geometria procedural do viewport — 0.12-Z F1: TODAS as
            // camadas recriam PELO GESTOR (a camada "renderer" por ÚLTIMO,
            // a ordem do registo; o falhar de uma camada degrada e AVISA —
            // nunca morre silenciosamente)
            // 1.2.28 (R-086 · AS CAMADAS ESTACIONADAS): a lista volta à da
            // 1.2.25 — as camadas ropes/agua/vegetacao NÃO SE REGISTAM no
            // gestor enquanto estacionadas (core/Parked.h) e por isso NÃO
            // ESTÃO aqui (o recreateLayer de uma camada não registada só
            // daria o warn). O código delas fica compilado e as cenas
            // antigas carregam sem crash — o DrawDiag avisa «componente
            // estacionado» no 1.º draw. A REATIVAÇÃO repõe os registos +
            // as 3 linhas desta lista.
            {
                struct BootLayer {
                    const char* name;
                    const char* step;
                };
                const BootLayer bootLayers[] = {
                    {"gpu-cube", "mesh do cubo"},
                    {"grid", "grid de chão"},
                    {"sky", "céu procedural"},
                    {"particles", "partículas GPU"},
                    {"renderer", "shaders/materiais"},
                };
                bool rendererOk = false;
                for (const BootLayer& bl : bootLayers) {
                    if (!g_glResources.recreateLayer(bl.name)) {
                        elog::error("[boot 4/6] renderer FALHOU no passo: %s",
                                    bl.step);
                        bootMark(4, bl.step, false,
                                 "o init falhou — camada desativada, o boot segue");
                        continue;
                    }
                    bootMark(4, bl.step, true);
                    if (std::strcmp(bl.name, "renderer") == 0) {
                        rendererOk = true;
                    }
                }
                if (!rendererOk) {
                    // o renderer é OBRIGATÓRIO — sem ele não há frame (o
                    // comportamento de SEMPRE: o boot para aqui, sem
                    // g_ready — a janela tenta de novo no próximo INIT
                    // que o SISTEMA mandar; a 1.2.25 pura)
                    bootMark(4, "renderer (shaders/materiais)", false,
                             "sem shaders não há frame — o boot para");
                    break;
                }
            }
            // F5-E: caches de assets ligados ao storage do projeto (F5.2:
            // app-private — o SAF router foi removido)
            if (g_storage) {
                g_resources.setStorage(g_storage.get());
                g_gpu.init(&g_resources);
                if (g_pipeline) {
                    // F5.1-A: ASTC só quando a extensão KHR existe (C33/Mali
                    // tem; sem a extensão o HardwareCompressor cai p/ ETC2)
                    const bool astc = glAstcSupported();
                    g_hwCompressor.setAstcSupported(astc);
                    // 0.10-M (PASSO 5A): o TETO FÍSICO do device — uma
                    // textura maior que GL_MAX_TEXTURE_SIZE nunca crasha:
                    // o pipeline halva do ORIGINAL e loga «teto do device»
                    GLint maxTex = 0;
#ifdef GL_MAX_TEXTURE_SIZE
                    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
#endif
                    if (maxTex > 0) {
                        g_pipeline->setMaxTextureSize(
                            static_cast<u32>(maxTex));
                    }
                    // o perfil do projeto re-aplica (a ordem load do projeto
                    // × boot GL varia com o lifecycle — idempotente)
                    g_pipeline->setPerfil(g_texPerfil);
                    g_gpu.setPipeline(g_pipeline.get());
                    g_texCache->resetStats();
                    elog::info("f5.1: compressão de texturas ativa — ASTC %s (fallback ETC2), cache %s, GL_MAX_TEXTURE_SIZE=%d, perfil %s",
                               astc ? "SIM" : "não",
                               g_projectReady ? "textures/cache" : "off",
                               static_cast<int>(maxTex),
                               texPerfilName(g_texPerfil));
                }
            }
            elog::info("[boot 4/6] renderer OK (shaders, materiais, geometria)");
            // 0.8.11: backend de áudio (AAudio; fallback AudioTrack) — o
            // misturador já vive no callback desde o arranque
            audioBackendBoot();
            // 1.2.28 (R-086): o passo 6/6 nos átomicos passivos (o poll da
            // UI lê-o; ZERO mutex — o publishBootNow da 1.2.27 SAIU do
            // caminho crítico)
            boottrace::setStep(boottrace::kStep6);
            // F5-A/3: recarrega a CENA ATIVA do projeto (refs relativos
            // intactos; resolvers de mesh chegam na F5-E — por agora o
            // LoadCtx liga o cubo procedural, tag "cube" das cenas antigas)
            if (g_projectReady) {
                // 0.8.12 — A SELEÇÃO SOBREVIVE ao ciclo de lifecycle: o
                // reload re-cria os TICs com handles NOVOS (o handle antigo
                // morre); guardamos o NOME do TIC selecionado ANTES do load
                // e RE-VALIDAMOS/RE-MAPEAMOS depois (o Inspector deixava a
                // seleção morrer silenciosamente — o dono re-selecionava a
                // cada fundo/recents do Android).
                char selName[64] = {0};
                if (const Tic* selTic = g_scene.get(g_editor.selected)) {
                    std::snprintf(selName, sizeof(selName), "%.60s",
                                  selTic->name.c_str());
                }
                primMeshesToGrave();   // 0.8.10: posse antiga p/ cova (boot)
                const SceneSerializer::LoadCtx ctx = makeLoadCtx();
                if (g_project.loadActiveScene(*g_storage, g_scene, ctx)) {
                    postLoadMigrateAndFixup();   // 0.8.10: migração silenciosa
                    environmentApplyHdri();   // 0.12-Y: o ambient dos HDRIs
                    autoSaveOnSceneLoaded();   // 0.12-QoL D: o baseline do
                                               // dirty + a recuperação 1×
                    // 0.8.12 — RE-VALIDA o handle (re-mapeia por nome se o
                    // reload re-criou os TICs; mantém se o handle vivo).
                    // O ELEMENTO de UI selecionado não sobrevive (o índice
                    // pós-reload pode apontar outro elemento — reset honesto;
                    // o TIC continua selecionado).
                    const Handle revalidated = editor::revalidateSelection(
                        g_scene, g_editor.selected, selName);
                    if (revalidated.valid() &&
                        revalidated != g_editor.selected) {
                        editor::selectTic(g_editor, revalidated);
                        elog::info("lifecycle: seleção re-validada pós-INIT "
                                   "WINDOW (re-mapeada por nome '%s')",
                                   selName);
                    } else if (!revalidated.valid() &&
                               g_editor.selected.valid()) {
                        elog::info("lifecycle: seleção pós-INIT WINDOW "
                                   "dispensada (TIC '%s' não existe na cena "
                                   "recarregada)", selName);
                        editor::clearSelection(g_editor);
                    }
                    g_editor.selElement = -1;
                    elog::info("[boot 6/6] scene OK → editor ('%s', %u tics)",
                               g_project.activeScenePath()->c_str(), g_scene.count());
                    bootMark(6, "cena", true);
                } else {
                    elog::error("[boot 6/6] scene FALHOU ('%s') — editor arranca com cena vazia",
                                g_project.activeScenePath()->c_str());
                    bootMark(6, "cena", false,
                             "o load falhou — o editor arranca com a cena vazia");
                }
                // FASE 9 (G0-1): o EDITOR DE SCRIPT/janela de texto abertos
                // sobrevivem ao ciclo — o HANDLE do TIC dono é re-validado
                // por NOME (o reload re-criou os TICs) e o IME é RE-PEDIDO
                // (o showSoftInput do arranque foi contra a janela
                // PRÉ-rotação — a rotação é o próprio TERM→INIT; sem isto o
                // teclado não voltava e o editor parecia morto)
                if (g_editor.scriptWin.open) {
                    if (editor::scriptwin::revalidateTic(g_editor.scriptWin,
                                                         g_scene)) {
                        elog::info("lifecycle: editor de script re-validado "
                                   "pós-INIT WINDOW (TIC '%s' por nome)",
                                   g_editor.scriptWin.ticName);
                    }
                    storage::jniImeShow();
                    elog::info("lifecycle: IME re-pedido pós-INIT (editor de "
                               "script aberto)");
                }
                if (g_editor.textWin.open) {
                    storage::jniImeShow();
                }
            } else {
                elog::warn("[boot 6/6] scene SEM PROJETO — editor sem persistência");
                bootMark(6, "cena", true);   // não é falha: o editor arranca
                                              // sem projeto (a degradação de
                                              // sempre, agora marcada)
            }
            g_ready = true;
            // 1.2.28 (R-086 · O BOOT PASSIVO): o arranque ACABOU — o
            // átomico ready segue (o poll da UI vê-o no snapshot mínimo
            // até o 1.º frameTick publicar o completo; o anel EngineLoopDiag
            // e o publishBootNow da 1.2.26/1.2.27 SAÍRAM do caminho)
            boottrace::setReady(true);
            logBootMemory("fim do boot");
            {
                // 0.12-Z F0: o INVENTÁRIO GL do boot — quantos recursos
                // cada ciclo criou/destruiu (o dono compara term↔init)
                char inv[160];
                gldbg::summaryLine(inv, sizeof(inv));
                elog::info("lifecycle: recursos GL do processo: %s", inv);
            }
            cameraEnsureSane();       // 0.12-Z F1: a câmara SÃ no boot
            editorRecalcHitCaches();  // 0.12-Z F1: os caches de ecrã frescos
            elog::info("boot: janela pronta %dx%d", (int)g_egl.width(), (int)g_egl.height());
            break;
        }
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED:
            g_egl.refreshSize();
            g_renderer.resize(g_egl.width(), g_egl.height());
            cameraEnsureSane();       // 0.12-Z F1: a câmara SÃ no resize
            editorRecalcHitCaches();  // 0.12-Z F1: o rect/hit-test frescos
            applyContentRect(app);   // F4.2: barras podem ter mudado
            break;
        case APP_CMD_CONTENT_RECT_CHANGED:
            // F4.2 (fix raiz do B1): o sistema avisou que a área desenhável
            // mudou (nav/status bar a aparecer/esconder) → reinsetar TUDO
            applyContentRect(app);
            break;
        case APP_CMD_PAUSE:
            // 0.12-Z F3: o reset do ESTADO DE INTERAÇÃO (o dono: «gesto
            // atual, ponteiros ativos, gizmo agarrado, eixo ativo, drag em
            // curso, seleção temporária e hit-test em cache»)
            editorRecalcHitCaches();
            g_input.resetAll();
            // FASE 9 (G1-5): flush do debounce ao sair para segundo plano
            // (o write pendente NÃO se perde)
            if (g_layoutSaveTimer > 0.0f) {
                g_layoutSaveTimer = 0.0f;
                saveLayoutNow("saída para segundo plano");
            }
            // 0.8.11 — o áudio segue o lifecycle da activity: fundo =
            // PAUSA do stream (AAudio/AudioTrack pausam DEBAIXO da mesma
            // interface; o misturador NÃO esquece vozes — o resume continua
            // de onde estava)
            if (g_audioOut && g_audioBackendReady) {
                g_audioOut->pause();
                elog::info("audio: PAUSE (activity em fundo)");
            }
            break;
        case APP_CMD_RESUME: {
            // 0.12-Z F1: a CÂMARA SÃ + os caches de hit-test FRESCOS no
            // resume (o gesto a meio de um term não sobrevive — o dono:
            // «validar a câmara; se inválida, repor a padrão sem apagar
            // a cena»)
            cameraEnsureSane();
            editorRecalcHitCaches();
            // F5.5 — All Files Access: RE-VERIFICAÇÃO NO RETORNO (o
            // "re-verificar no onResume" do fluxo). O caminho normal do
            // retorno das definições é o onActivityResult (o Java corre-o
            // ANTES do onResume), que enfileira p/ ESTE thread — a fila é
            // drenada AQUI primeiro para que o retorno seja tratado pelo
            // onStorageResult (a ordem natural; o drain é a mesma chamada
            // do loop da engine, fila mutex-guarded). Se DEPOIS do drain o
            // fluxo continua PendingSettings (ecrã de settings OEM que
            // termina SEM setResult / volta pelos recents), a verificação
            // FRESCA de isExternalStorageManager decide AGORA via
            // resumeRecheck (política pura afervel no CI):
            //   concedido → Granted + ação pendente RETOMADA (o import
            //              prossegue sem re-pedir — o caminho feliz);
            //   recusado → Idle + toast claro "acesso não ativado" SEM
            //              relançar as definições (nenhum loop).
            // Nada corre sem fluxo pendente (arranque frio e voltas do
            // fundo incluídas — o guard é o estado do fluxo, não o cmd).
            // NOTA: SEM setMode aqui antes do recheck — setMode(AllFiles)
            // põe o estado em Granted e o recheck tem de ver PendingSettings.
            while (storage::pollResult()) {
            }
            if (g_perm.state() == storage::FlowState::PendingSettings) {
                bool mgr = false;
                const bool supported = storage::jniStorageApiSupported(&mgr);
                if (storage::resumeRecheck(g_perm, supported, mgr)) {
                    // concedido ⟺ modo ficou AllFiles (PendingSettings
                    // implica que NÃO era AllFiles antes do recheck)
                    const bool granted =
                        g_perm.mode() == storage::Mode::AllFiles;
                    logAllFilesGranted(granted, "re-verificacao no resume",
                                       /*force=*/true);
                    elog::info("storage: resume sem onActivityResult — "
                               "decisao aqui (supported=%d mgr=%d → modo %s)",
                               supported ? 1 : 0, mgr ? 1 : 0,
                               storage::modeLabel(g_perm.mode()));
                    resumePendingAfterReturn(granted);
                }
            }
            // 0.8.11 — o áudio ACORDA com a activity (o pause do fundo
            // parou o stream; vozes/cursor ficaram intactos)
            if (g_audioOut && g_audioBackendReady) {
                g_audioOut->resume();
                elog::info("audio: RESUME (activity de volta)");
            }
            break;
        }
        case APP_CMD_TERM_WINDOW:
            // 0.6.7 (fix dos "cubinhos"): o EglContext::shutdown destrói a
            // SURFACE E O CONTEXTO — TODOS os ids GL ficam órfãos. O código
            // antigo só libertava cubo/grid/renderer: o atlas da fonte
            // (tex_ != 0 stale → o guard saltava o re-upload) e os mapas do
            // GpuAssets (Mesh*/Texture* com handles mortos) sobreviviam ao
            // term e o próximo INIT_WINDOW usava-os → texto branco em quads
            // e draws contra ids inválidos.
            //
            // Ordem obrigatória (tudo com o contexto AINDA corrente, o
            // g_egl.shutdown é o ÚLTIMO a correr):
            //   1. detach dos MeshRenderers (ponteiros de GPU vão morrer);
            //   2. g_gpu.releaseAll() — glDelete* dos meshes/texturas;
            //   3. g_font.destroy() — glDeleteTextures do atlas + reset;
            //   4. cubo/grid/renderer (como antes);
            //   5. EGL por fim.
            // NENHUM recurso GL é assumido vivo entre term/init — o boot do
            // INIT_WINDOW re-cria e re-upe tudo (fonte incluída).
            g_ready = false;
            // 1.2.28 (R-086): o átomico do boot segue o lifecycle (o anel
            // EngineLoopDiag da 1.2.26 SAIU; o ready passivo alimenta o
            // relógio de stall da UI — um TERM durante o arranque conta)
            boottrace::setReady(false);
            boottrace::setStep(boottrace::kStepPre);
            {
                // 0.12-Z2 F1 + F1BIS (a mesma cura, achada 2× em
                // paralelo): o reset do ESTADO DE INTERAÇÃO no TERM — o
                // PAUSE e o LOST_FOCUS já repunham, mas o term A MEIO de
                // um gesto (o Android pode destruir a janela sem
                // ACTION_CANCEL garantido) deixava o ponteiro "down"
                // com coordenadas mortas a SOBREVIVER à recriação — o
                // dedo fantasma arrastava a câmara no 1.º toque
                // pós-regresso. O dono: o reset é «em pausa, perda de
                // foco, PERDA DE CONTEXTO, ACTION_CANCEL e
                // redimensionamento» — o term É a perda.
                editorRecalcHitCaches();
                g_input.resetAll();
                const u32 detached = detachRenderersFromGpu();
                const u32 gpuMeshes = g_gpu.meshCount();
                const u32 gpuTextures = g_gpu.textureCount();
                g_gpu.releaseAll();          // unique_ptr → ~Mesh/~Texture → glDelete*
                // 0.12-Z F1: o GESTOR manda — as camadas pela ORDEM da
                // 0.6.7 (font, font-mono, cube, imp-quad, grid, sky,
                // particles — a partícula FALTAVA na lista manual —,
                // renderer), tudo com o contexto AINDA corrente
                g_glResources.invalidateAll();
                primMeshesDestroyAll();      // 0.8.10: prims SEM cache (posse)
                if (g_audioOut) {           // 0.8.11: áudio sai com o contexto
                    g_audioOut->stop();
                    g_audioBackendReady = false;
                }
                g_egl.shutdown();            // POR FIM: surface + contexto morrem
                ++g_windowTerms;
                elog::info("lifecycle: TERM_WINDOW #%u (+%.2fs desde o "
                           "boot) — contexto EGL destruído",
                           g_windowTerms, nowSeconds() - g_bootTime);
                elog::info("lifecycle: TERM_WINDOW #%u — contexto EGL destruído; "
                           "libertados: %u mesh(es) gpu, %u textura(s) gpu, "
                           "atlas da fonte (re-bake no próximo init), %u "
                           "MeshRenderer(es) desligados; NENHUM recurso GL "
                           "assumido vivo no próximo INIT_WINDOW",
                           g_windowTerms, gpuMeshes, gpuTextures, detached);
            }
            break;
        case APP_CMD_LOST_FOCUS:   // 0.12-Z F0: o log que não existia
            elog::info("lifecycle: LOST_FOCUS (+%.2fs desde o boot)",
                       nowSeconds() - g_bootTime);
            editorRecalcHitCaches();   // 0.12-Z F3: o gesto não sobrevive
            g_input.resetAll();
            break;
        case APP_CMD_GAINED_FOCUS:
            elog::info("lifecycle: GAINED_FOCUS (+%.2fs desde o boot)",
                       nowSeconds() - g_bootTime);
            break;
        // 0.12-Z2 F1: os COMANDOS que faltavam no switch — cada um com o
        // seu registo honesto (o dono pediu a tabela COMPLETA do ciclo de
        // vida). SEM efeito GL por construção: START/STOP são transições
        // de VISIBILIDADE da activity (o EGL só morre no TERM_WINDOW; o
        // input morre no PAUSE/LOST_FOCUS que o sistema manda ANTES);
        // SAVE_STATE não transporta nada (o projeto persiste por FICHEIROS
        // — o savedState do Android não é usado); LOW_MEMORY não toca no
        // contexto (o kill de activity é que manda o TERM) — libertar os
        // recursos GPU sem o ciclo completo deixaria o frame a mentir.
        case APP_CMD_START:
            elog::info("lifecycle: START (+%.2fs) — activity visível",
                       nowSeconds() - g_bootTime);
            break;
        case APP_CMD_STOP:
            elog::info("lifecycle: STOP (+%.2fs) — activity invisível "
                       "(o EGL segue VIVO — o contexto só morre no "
                       "TERM_WINDOW)",
                       nowSeconds() - g_bootTime);
            break;
        case APP_CMD_SAVE_STATE:
            // o ANativeActivity chama-o a QUALQUER momento (até no meio do
            // frame) — NADA de GL aqui por princípio; o estado do projeto
            // vive nos ficheiros (auto-save 180s + o save do dono)
            elog::info("lifecycle: SAVE_STATE — nada a gravar no bundle "
                       "do Android (o projeto persiste por ficheiros)");
            break;
        case APP_CMD_LOW_MEMORY:
            // o sistema está a apertar: o REGISTO com os contadores (o
            // dono lê a correlação no engine.log). Recursos: os meshes de
            // prim na cova são o ÚNICO CPU-cache seguro de largar JÁ (os
            // GpuAssets re-carregam lazy; a cena/grelha/UI não se tocam —
            // soltar GPU sem o ciclo completo corrói o frame vivo)
            elog::warn("lifecycle: LOW_MEMORY (+%.2fs) — inits=%u terms=%u "
                       "recuperacoes=%u; a cova de prim liberta",
                       nowSeconds() - g_bootTime, g_windowInits,
                       g_windowTerms, g_contextRecreations);
            primGraveDig();
            break;
        case APP_CMD_DESTROY:
            g_ready = false;
            break;
        default:
            break;
    }
}

i32 onInputEvent(android_app* /*app*/, AInputEvent* event) {
    return g_input.process(event) ? 1 : 0;
}

// pass 3D: desenha TODOS os TICs com MeshRenderer (F3) — já não é um cubo
// hardcoded: o modelo vem do Transform3D do mesmo dono (cache world).
// 0.7.0: TIC INVISÍVEL não desenha (gestão de TICs — física/lógica
// continuam; só o render salta) e o TINT do MeshRenderer (cor por TIC,
// sliders R/G/B do Inspector) vai ao drawMesh.
// 0.10-M (PASSO 4): o caminho dos BLOCOS primeiro — mr->blocks (o
// BlockMesh do meshPath, ligado pelo blockRebind do ponto seguro) desenha
// BLOCO A BLOCO (frustum por AABB + lazy + LRU); o mr->mesh desses TICs é
// o HULL de bounds (nunca desenhado — fica para cena/fit/gizmo).
// 0.11-T (FASE 3.5a): (a) o SKINNED CULL do lado do DRAW — um TIC skinado
// cujo AABB (inchado 25%) está TODO fora do frustum deste frame não
// desenha e não paga computeSkinMatrices (o AnimationSystem já saltou o
// avanço dele; este é o mesmo teste com os planos FRESCOS do frame — o
// ping-pong de planos evita o pop de 1 frame); (b) o LOD por distância —
// camEye + mr->lodDistance vão ao blocks->draw (o .gmesh sem cauda GLOD
// ignora — byte a byte). Conta skinados/culled para o HUD/engine.log.
// 0.12-Y (3.Y-D): o 3.º argumento é a VISTA (a fonte da BASE da câmara —
// sky::viewBasis; a orbit e a câmara de jogo passam as duas por lookAt).
// O CÉU PROCEDURAL desenha PRIMEIRO no bloco do Environment (o clear de
// sempre fica byte a byte — o quad pinta POR CIMA dele com skyType 1).
// 0.12-W-1: a GRELHA desenha DENTRO do passe, logo a seguir ao céu e ANTES
// da geometria (a janela GL do dono: depth OFF/cull OFF/blend ON durante —
// a oclusão dos TICs vem da ORDEM DE PINTURA; ver Grid::draw) e o
// camFocus alimenta o passo adaptativo (o zoom da câmara manda no step).
// stGridOut recebe as métricas da grelha (o chamador soma na statusLine).
DrawStats drawTics(const Mat4& vp, const Vec3& camEye, const Mat4& view,
                   const Mat4& proj, f32 partMinW, f32 camFocus = 0.0f,
                   DrawStats* stGridOut = nullptr) {
    DrawStats st{};
    if (stGridOut) {
        *stGridOut = DrawStats{};
    }
    g_blockFrame = BlockFrameStats{};   // as métricas DO frame (HUD/log)
    g_skinFrame = SkinFrameStats{};
    g_impFrame = ImpostorFrameStats{};
    g_authoredLightingCpuMs = -1.0f;
    g_authoredLightingSubmitted = 0;
    // 0.12-Z F0 — OS INTERRUPTORES POR PASSE: com o mestre OFF o render é
    // o de SEMPRE (cada show* é true — os gates abaixo são mortos). Com o
    // mestre ON, só os passes ligados desenham (o isolamento do dono).
    const bool dbg = gldbg::g_masks.master;
    const bool showEnv  = !dbg || gldbg::g_masks.worldEnv;
    const bool showSky  = !dbg || gldbg::g_masks.sky;
    const bool showGeom = !dbg || gldbg::g_masks.geometry;
    const bool showPart = !dbg || gldbg::g_masks.geometry ||
                          gldbg::g_masks.post;   // as partículas pertencem ao
                          // bloco 3D (o toggle "pós" é no-op; a geometria manda)
    // 0.12-Z F2 (o dono: «repor explicitamente o estado GL à entrada de
    // cada passe»): o DEPTH FUNC de sempre — qualquer passe que o tenha
    // mudado não altera o mundo (o test/write/blend já são repostos pelos
    // draws; o func era o único que ninguém repunha)
    glDepthFunc(GL_LESS);
    const gldbg::PassState passIn = gldbg::capture();
    const ComponentStore& comps = g_scene.components();
    // 0.12-Y (3.Y-C): o WORLDENVIRONMENT do frame (o 1.º ATIVO manda — o
    // invariante da câmara ativa). O CÉU é o clear (sobreposto ao token),
    // a NÉVOA exp2 + o AMBIENT (o HDRI ilumina pela média CPU) entram nos
    // uniforms do lit AQUI (1× por frame — os draws só consomem). SEM
    // Environment: os defaults de sempre (density 0 = morta, ambient 1 =
    // o lit byte a byte).
    // 1.2.9 (ADR-006): a grade/sol do céu ficam no ESCOPO do drawTics —
    // o PASSE DA ÁGUA (lá para baixo, nos blends) lê a MESMA grade para
    // o Fresnel de 2 termos (céu+sol do SkyRenderer — a decisão do ADR)
    sky::SkyGrade gradeNow{};
    f32 sunDirNow[3] = {0.4545f, 0.7435f, 0.2891f};
    bool skyCyc = false;
    bool skyDraw = false;
    {
        const Environment* env = nullptr;
        const auto& envs = comps.environments();
        // 0.12-Z F0: com o passe mascarado, a cena corre COMO SE não
        // houvesse Environment (o clear/luz/sky de fábrica) — o dono vê
        // o que o WE acrescenta isolado
        for (u32 i = 0; showEnv && i < envs.size(); ++i) {
            const Tic* t = g_scene.get(envs.owner(i));
            if (t && t->active && envs.at(i).active) {
                env = &envs.at(i);
                break;
            }
        }
        // 0.12-Y-E: a grade do dia/noite + o ângulo do sol — UMA VEZ por
        // frame (a identidade quando não há ciclo: o w=0 do meio-dia
        // devolve as cores do utilizador; a luz recebe o par de sempre)
        // 0.12-W-1: skyDraw estende o skyCyc — o quad do céu também desenha
        // SEM WorldEnvironment (o DEFAULT da casa: o tod 12.0 do dono + a
        // cobertura 0.3; as cores da identidade Y-E). O skyCyc (o SYNC do
        // lit com o sol do ciclo) continua SÓ com o WE procedural — sem WE
        // o lit fica byte a byte (a decisão W-1 é do CÉU, não da luz).
        // 1.2.9: as declarações subiram ao ESCOPO do drawTics (a água lê)
        if (env != nullptr &&
            env->skyType == Environment::kSkyTypeProcedural) {
            skyCyc = true;
            skyDraw = true;
            sky::dayNightGrade(env->timeOfDay, env->skyColorHorizon,
                               env->skyColorZenith, env->sunColor, gradeNow);
            sky::sunDirFromTime(env->timeOfDay, sunDirNow);
        } else if (env == nullptr) {
            // 0.12-W-1 — O DEFAULT SEM WorldEnvironment: a grade do
            // meio-dia sobre as cores da identidade (o w=0 devolve-as
            // exatas) e o sol do relógio default
            skyDraw = true;
            sky::dayNightGrade(sky::kNoEnvTod, Environment::kHorizonDefault,
                               Environment::kZenithDefault,
                               Environment::kSunColDefault, gradeNow);
            sky::sunDirFromTime(sky::kNoEnvTod, sunDirNow);
        }
        // 0.12-Y-F2: o FLASH da TROVOADA — o 1.º AmbientEnvironment ATIVO
        // em STORM manda (o update do timer corre no frame, ANTES do
        // drawTics — o valor aqui é o fresco; SEM STORM: 0.0 = o céu de
        // sempre byte a byte)
        f32 thunderNow = 0.0f;
        {
            const auto& aes = comps.ambients();
            for (u32 i = 0; i < aes.size(); ++i) {
                const Tic* at = g_scene.get(aes.owner(i));
                if (at && at->active && aes.at(i).active &&
                    aes.at(i).weatherType ==
                        AmbientEnvironment::kWeatherStorm) {
                    thunderNow = aes.at(i).thunderFlash;
                    break;
                }
            }
        }
        if (env != nullptr) {
            glClearColor(env->skyColor[0], env->skyColor[1],
                         env->skyColor[2], 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        // 0.12-W-1 (A DECISÃO DE ARQUITETURA DO DONO): o quad do céu
        // desenha com WE procedural (o OVERRIDE — o caminho da Y-D) OU SEM
        // WorldEnvironment NENHUM (o DEFAULT da casa: timeOfDay 12.0,
        // cloudCoverage 0.3 — o mapeamento ÚNICO vive no
        // Params::fromEnvironment, o main e os pins partilham). O WE com céu
        // SÓLIDO mantém o clear de sempre (byte a byte — o quad NEM EXISTE).
        // 0.12-Y-E: as cores chegam JÁ graduadas (a grade corre no CPU 1×
        // por frame, nunca por pixel) + 0.12-W-1: a lua e o limiar/brilho
        // das estrelas viajam nos uniforms novos (o uTime continua o
        // ÚLTIMO 1f — o contrato do pin da D).
        if (skyDraw && g_sky.ok() && showSky) {
            const gldbg::PassState skyIn = gldbg::capture();   // 0.12-Z F0
            SkyRenderer::Params sp;
            sky::viewBasis(view, sp.right, sp.up, sp.fwd);
            sp.aspect = sky::aspectFromProj(proj);
            sp.tanHalfFovY = sky::tanFovYFromProj(proj);
            sp.fromEnvironment(env, gradeNow, thunderNow, g_skyTime);
            g_sky.draw(sp);
            gldbg::passBoundary("ceu", skyIn, gldbg::capture());
            gldbg::checkErrors("ceu");
        }
        const f32 density = env ? env->fogDensity : 0.0f;
        const f32* fogc = env ? env->fogColor : theme::kTheme.bg;
        const f32 amb = env ? env->ambient : 1.0f;
        Material* lit = g_renderer.litMaterial();
        if (lit) {
            lit->use();
            lit->setFog(fogc, density, camEye);
            lit->setAmbientScale(amb);
            // Fase 1: luzes autorais substituem apenas a contribuição direta
            // do sol. O céu, ambient/HDRI e névoa continuam independentes.
            // Medição CPU só da colheita + glUniform; não mede o shader/GPU.
            const bool collectLights = g_authoredLightingEnabled && showGeom;
            const double lightStart = collectLights ? nowSeconds() : 0.0;
            const auto sceneLights = collectLights
                ? authored_lighting::collect(g_scene) : authored_lighting::FrameLights{};
            lit->setSceneLights(sceneLights);
            if (collectLights) {
                g_authoredLightingCpuMs =
                    static_cast<f32>((nowSeconds() - lightStart) * 1000.0);
                g_authoredLightingSubmitted = static_cast<u32>(std::max(sceneLights.count, 0));
            }
            if (sceneLights.count < 0) {
                // Fallback da cena sem Light ativo, ou modo autoral desligado.
                // 0.12-Y-E: preserva o sol do ciclo (cor já graduada), e o
                // par fixo legado quando não há WorldEnvironment procedural.
                if (skyCyc) {
                    lit->setLight(sunDirNow, gradeNow.light);
                } else {
                    constexpr f32 kLitDirId[3] = {0.4545f, 0.7435f, 0.2891f};
                    constexpr f32 kLitColId[3] = {1.0f, 1.0f, 1.0f};
                    lit->setLight(kLitDirId, kLitColId);
                }
            }
        }
    }
    // 0.12-W-1 — A GRELHA (o bug do dono): desenhada DEPOIS do céu e ANTES
    // da geometria, com a janela GL EXATA da W-1 (Grid::draw: depth OFF +
    // cull OFF + blend src-alpha durante; depth ON + cull ON + blend OFF
    // depois — o M-W3 vigia a reposição). A ordem «grelha ANTES do céu» do
    // prompt é IMPOSSÍVEL com o passe fullscreen do céu (o quad depth-OFF
    // apagaria a grelha — a PROVA de píxel vive no raster W-1: a mutação
    // da ordem mata os píxeis da grelha); a ordem câmara→céu→grelha→TICs
    // preserva o corte visual ZERO da Z2-F2 (o tom de chão) e a oclusão
    // dos TICs pela pintura. A PROJEÇÃO é a da câmara do frame (o vp —
    // nunca hardcoded) e o ZOOM manda no passo/fade/extent (Grid.h).
    {
        // 0.12-Z F0: a grelha respeita o toggle (com "tudo off menos a
        // grelha" ela tem de aparecer SEMPRE — o pin isola).
        // 1.3.5 (o print do dono 1.3.4 «a grelha à volta do jogo»): EM
        // PLAY a grelha NÃO desenha (é chrome de EDIÇÃO; o jogo é o dono
        // do ecrã) — SALVO o toggle explícito do chrome (g_playGridOn,
        // a camada session-only "playGrid").
        const bool showGrid = (!gldbg::g_masks.master || gldbg::g_masks.grid) &&
                              (!g_editor.playMode || g_playGridOn);
        const gldbg::PassState gridIn = gldbg::capture();
        const DrawStats stGrid =
            showGrid ? g_grid.draw(vp, camEye, camFocus) : DrawStats{};
        g_stGridLast = stGrid;   // 1.3.5: a prova do harness (o molde do g_st3dLast)
        if (stGridOut) {
            *stGridOut = stGrid;   // as métricas viajam SEPARADAS (a
                                   // statusLine soma st3d + stGrid — a
                                   // contagem da casa fica exata)
        }
        gldbg::passBoundary("grelha", gridIn, gldbg::capture());
        gldbg::checkErrors("grelha");
    }
    // 1.2.9 (ADR-006) — O VENTO DO FRAME: o 1.º WindTIC ATIVO (o MESMO
    // critério da física e do windForce — um vento só). A leitura SUBIU ao
    // topo da geometria: a VEGETAÇÃO (o passe opaco) e a ÁGUA (o passe
    // BLEND) leem-no antes dos seus draws (antes vivia só nas partículas)
    const WindTIC* windTicNow = nullptr;   // null = o silêncio da F1
    {
        const auto& wnds = comps.winds();
        for (u32 i = 0; i < wnds.size(); ++i) {
            const Tic* wt = g_scene.get(wnds.owner(i));
            if (wt && wt->active && wnds.at(i).active) {
                windTicNow = &wnds.at(i);   // a FONTE ÚNICA do campo (o
                                            // pin aferra o caminho)
                break;
            }
        }
    }
    const auto& mrs = comps.meshRenderers();
    f32 skinPlanes[6][4];
    bool skinPlanesReady = false;   // os planos só se extraem com skinados
    // 0.11-W (3.75b): os planos do IMPOSTOR (o MESMO padrão do skin cull —
    // extraem-se UMA vez por frame, e só quando um impostor pergunta)
    f32 impPlanes[6][4];
    bool impPlanesReady = false;
    auto skinCulledNow = [&](Handle h, const MeshRenderer& mr) -> bool {
        if (!(mr.blocks != nullptr ? mr.blocks->skinned()
                                   : (mr.mesh != nullptr &&
                                      mr.mesh->skinned()))) {
            return false;
        }
        ++g_skinFrame.skinados;
        if (!skinPlanesReady) {
            BlockMesh::frustumPlanes(vp, skinPlanes);
            skinPlanesReady = true;
        }
        Vec3 mn{0.0f, 0.0f, 0.0f}, mx{0.0f, 0.0f, 0.0f};
        if (mr.blocks != nullptr) {
            mn = mr.blocks->boundsMin();
            mx = mr.blocks->boundsMax();
        } else {
            mn = mr.mesh->boundsMin();
            mx = mr.mesh->boundsMax();
        }
        const Vec3 ext{(mx.x - mn.x) * BlockMesh::kSkinCullAabbSwell,
                       (mx.y - mn.y) * BlockMesh::kSkinCullAabbSwell,
                       (mx.z - mn.z) * BlockMesh::kSkinCullAabbSwell};
        mn.x -= ext.x; mn.y -= ext.y; mn.z -= ext.z;
        mx.x += ext.x; mx.y += ext.y; mx.z += ext.z;
        Mat4 model = Mat4::identity();
        if (const Transform3D* tr = comps.transforms().find(h)) {
            model = tr->world;
        }
        const bool vis = BlockMesh::worldAabbVisible(model, mn, mx,
                                                      skinPlanes);
        if (!vis) {
            ++g_skinFrame.culled;   // o lado do DRAW também conta (o HUD
                                    // mostra o MAIOR dos dois lados)
        }
        return !vis;
    };
    // ---- 0.11-W (3.5b): o BATCH do instancing ------------------------------
    // A COLHEITA corre por TIC (o MESMO cull/LOD do draw de sempre — a
    // mesma classifyFrame); o AGRUPAMENTO por assinatura (§3.5b.2) e a
    // SUBMISSÃO correm DEPOIS do loop: os opacos fundidos primeiro, os
    // blends por TIC no fim (a ordem longe→perto de sempre dentro de cada
    // TIC — agora DEPOIS de todos os opacos do frame, mais correto para
    // o depth; entre TICs não-instanciados nada muda).
    struct BatchPick {
        BlockMesh* bm;
        u32 entry;
        const Mat4* model;   // o tr->world do store (estável no frame)
        const Texture* tex;
        const f32* tint;
    };
    struct BlendRow {
        BlockMesh* bm;
        const u32* entries;   // as ENTRADAS dos blends deste TIC
        const f32* zNdc;
        u32 count;
        const Mat4* model;
        const Texture* tex;
        const f32* tint;
    };
    std::vector<BatchPick> batch;
    std::vector<std::vector<u32>> blendIdxs;   // dono dos índices por TIC
    std::vector<std::vector<f32>> blendZs;     // dono dos z por TIC
    std::vector<BlendRow> blends;
    std::vector<BlockMesh::InstPick> picks;
    std::vector<const BlockMesh*> counted;   // o storage soma 1× por mesh
    static const Mat4 kIdentityModel = Mat4::identity();
    auto sameKey = [](const BatchPick& a, const BatchPick& b) {
        return a.bm == b.bm && a.entry == b.entry && a.tex == b.tex &&
               std::memcmp(a.tint, b.tint, 3 * sizeof(f32)) == 0;
    };

    for (u32 i = 0; showGeom && i < mrs.size(); ++i) {
        const MeshRenderer& mr = mrs.at(i);
        if (!mr.mesh && !mr.blocks) {
            continue;   // sem mesh (tag "none" de cena antiga) — nada a desenhar
        }
        const Tic* owner = g_scene.get(mrs.owner(i));
        if (owner && !owner->visible) {
            continue;   // 0.7.0: invisível — o editor e o play NÃO desenham
        }
        const Mat4* modelPtr = &kIdentityModel;
        if (const Transform3D* tr = comps.transforms().find(mrs.owner(i))) {
            modelPtr = &tr->world;   // mantido por TransformSystem (grupo Update)
        }
        const Mat4 model = *modelPtr;
        // ---- 0.10-M (PASSO 4): O CAMINHO DOS BLOCOS -----------------------
        if (mr.blocks) {
            // 0.11-T (3.5a): o skinned cull do DRAW (antes do skin
            // compute — o TIC fora do frustum não paga NADA)
            const SkeletonComp* sk = comps.skeletons().find(mrs.owner(i));
            if (sk != nullptr && skinCulledNow(mrs.owner(i), mr)) {
                g_skinFrame.any = true;
                continue;
            }
            // o skin segue o MESMO contrato (esqueleto do TIC + mesh com
            // pele — cada bloco traz aJoints/aWeights próprios)
            Mat4 bones[SkeletonComp::kMaxBones];
            u32 nBones = 0;
            if (sk && mr.blocks->skinned()) {
                g_skinFrame.any = true;
                nBones = computeSkinMatrices(*sk, bones,
                                             SkeletonComp::kMaxBones);
            }
            // ---- 0.11-W (3.75b): o CAMINHO DO IMPOSTOR --------------------
            // O TIC além da distância dele desenha o PNG alfa da silhueta
            // (1 dc) em vez dos blocos. O guard é honesto: skinado NUNCA
            // (a pose é dinâmica — um PNG estático mente); o PNG que não
            // gera NUNCA vira quad (o fallback é o caminho dos blocos de
            // sempre); fora do frustum NADA desenha (o MESMO cull
            // conservativo dos blocos).
            if (mr.impostorDistance > 0.0f && !mr.blocks->skinned()) {
                const Vec3 impMn = mr.blocks->boundsMin();
                const Vec3 impMx = mr.blocks->boundsMax();
                if (impostor::active(model, impMn, impMx, camEye,
                                     mr.impostorDistance)) {
                    const Texture* impTex =
                        mr.meshPath.empty()
                            ? nullptr
                            : g_gpu.impostorTexture(mr.meshPath);
                    if (impTex) {
                        if (!impPlanesReady) {
                            BlockMesh::frustumPlanes(vp, impPlanes);
                            impPlanesReady = true;
                        }
                        if (!BlockMesh::worldAabbVisible(model, impMn,
                                                         impMx,
                                                         impPlanes)) {
                            continue;   // o AABB inteiro fora — o caminho
                                        // dos blocos também não desenharia
                        }
                        Mat4 bill;
                        if (impostor::billboard(model, impMn, impMx,
                                                camEye, bill)) {
                            impostorQuadEnsure();
                            DrawProps impProps;   // os defaults + o MASK
                            impProps.alphaMode = 1;   // o alpha do PNG corta
                            impProps.alphaCutoff = 0.5f;
                            impProps.baseColor[0] = impostor::kImpBaseColor;
                            impProps.baseColor[1] = impostor::kImpBaseColor;
                            impProps.baseColor[2] = impostor::kImpBaseColor;
                            const DrawStats ds = g_renderer.drawMesh(
                                g_impQuad, bill, vp, impTex, mr.tint,
                                nullptr, 0, &impProps);
                            g_impFrame.any = true;
                            ++g_impFrame.drawn;
                            st = st + ds;
                            continue;
                        }
                    }
                    // sem PNG (ou billboard degenerado): cai para o caminho
                    // de sempre — os blocos (o fallback honesto, nunca um
                    // quad branco a mentir a silhueta)
                }
            }
            // ---- 0.11-W (3.5b): a COLHEITA do instancing ----------------
            // Skinado NUNCA funde (a pose é por TIC — §3.5b.2, o pin do
            // skin mismatch); o toggle OFF desenha como sempre. 0.11-W
            // (3.75a): o streaming OFF também sai do batch — desenha
            // individualmente pelo caminho de sempre (o lazy inline com o
            // freeze de sempre — o fallback é o MESMO do instancing OFF).
            // 1.2.6 (A.6): os FACTORES POR TIC também saem — a fusão é por
            // assinatura de material e o override é do TIC.
            if (mr.instancing && mr.streaming && !mr.blocks->skinned() &&
                !mr.matFactorsOn) {
                const u32 n = mr.blocks->collectVisible(
                    model, vp, &camEye, mr.lodDistance, picks);
                if (n > 0) {
                    g_blockFrame.any = true;
                    g_blockFrame.total += static_cast<u32>(
                        mr.blocks->table().size());
                    g_blockFrame.visible += n;
                    // os bytes são DO MESH (não do TIC) — 1× por frame
                    if (std::find(counted.begin(), counted.end(),
                                  mr.blocks) == counted.end()) {
                        counted.push_back(mr.blocks);
                        BlockMesh::Stats ss;
                        mr.blocks->storageStats(ss);
                        g_blockFrame.ramBytes += ss.ramBytes;
                        g_blockFrame.vramBytes += ss.vramBytes;
                    }
                    u32 nBlend = 0;
                    for (const BlockMesh::InstPick& p : picks) {
                        if (p.blend) {
                            ++nBlend;
                        }
                    }
                    if (nBlend > 0) {
                        blendIdxs.emplace_back();
                        blendZs.emplace_back();
                        blendIdxs.back().reserve(nBlend);
                        blendZs.back().reserve(nBlend);
                        for (const BlockMesh::InstPick& p : picks) {
                            if (p.blend) {
                                blendIdxs.back().push_back(p.entry);
                                blendZs.back().push_back(p.zNdc);
                            } else {
                                batch.push_back(BatchPick{
                                    mr.blocks, p.entry, modelPtr, mr.texture,
                                    mr.tint});
                            }
                        }
                        blends.push_back(BlendRow{
                            mr.blocks, blendIdxs.back().data(),
                            blendZs.back().data(), nBlend, modelPtr,
                            mr.texture, mr.tint});
                    } else {
                        for (const BlockMesh::InstPick& p : picks) {
                            batch.push_back(BatchPick{mr.blocks, p.entry,
                                                      modelPtr, mr.texture,
                                                      mr.tint});
                        }
                    }
                }
                continue;
            }
            BlockMesh::Stats bs;
            // 1.2.6 (A.6): o override POR TIC dos factores de material
            // ([metal, rough, emissive rgb]; -1 = mantém o do .gmesh)
            const f32* matf = nullptr;
            f32 matfBuf[5];
            if (mr.matFactorsOn) {
                matfBuf[0] = mr.metalFactor;
                matfBuf[1] = mr.roughFactor;
                matfBuf[2] = mr.emissFactor[0];
                matfBuf[3] = mr.emissFactor[1];
                matfBuf[4] = mr.emissFactor[2];
                matf = matfBuf;
            }
            const DrawStats sb =
                mr.blocks->draw(g_renderer, model, vp, mr.texture, mr.tint,
                                nBones > 0 ? bones : nullptr, nBones, bs,
                                &camEye, mr.lodDistance, matf);
            g_blockFrame.any = true;
            g_blockFrame.total += bs.totalBlocks;
            g_blockFrame.visible += bs.visible;
            g_blockFrame.drawn += bs.drawn;
            g_blockFrame.loaded += bs.loadedThisFrame;
            g_blockFrame.drawCalls += sb.drawCalls;
            g_blockFrame.drawnVerts += sb.vertices;   // índices desenhados
                                                       // (== o st3d do frame)
            g_blockFrame.ramBytes += bs.ramBytes;
            g_blockFrame.vramBytes += bs.vramBytes;
            st = st + sb;
            continue;
        }
        // 0.8.2 (F7): mesh SKINADO com esqueleto → matrizes de skin ao
        // shader (a pose vive nos joints; o TRS do TIC continua a ser o
        // model matrix — o esqueleto é RELATIVO ao TIC)
        const SkeletonComp* sk = comps.skeletons().find(mrs.owner(i));
        if (sk != nullptr && skinCulledNow(mrs.owner(i), mr)) {
            g_skinFrame.any = true;
            continue;   // 0.11-T (3.5a): fora do frustum — nem skin nem draw
        }
        Mat4 bones[SkeletonComp::kMaxBones];
        u32 nBones = 0;
        if (sk && mr.mesh->skinned()) {
            g_skinFrame.any = true;
            nBones = computeSkinMatrices(*sk, bones, SkeletonComp::kMaxBones);
        }
        if (showGeom) {   // 0.12-Z F0: o caminho DIRETO respeita o toggle
            st = st + g_renderer.drawMesh(*mr.mesh, model, vp, mr.texture,
                                          mr.tint,
                                          nBones > 0 ? bones : nullptr,
                                          nBones);
        }
    }

    // ---- fase/terreno T1: OS TERRENOS (o chão esculpível) ------------------
    // O espelho GPU sincroniza AQUI (o único ponto com contexto GL + os dados
    // frescos do frame): a PODA primeiro (a entrada cujo handle já não tem
    // TerrainComp vivo morre — a troca de cena limpa sozinha), o sync depois
    // (cria/redimensiona/sobe os chunks sujos), o draw no fim (cull por chunk
    // + LOD pela distância — só os índices trocam). TIC invisível NÃO desenha
    // (o MESMO contrato do mr de cima); !active também não.
    {
        // o store NÃO-const (o sync limpa o dirty do componente — uma
        // MUTAÇÃO de dados no draw; o MESMO padrão do mr dos skinados)
        auto& ters = g_scene.components().terrains();
        if (ters.size() > 0) {
            for (auto it = g_terrainGpu.begin();
                 it != g_terrainGpu.end(); ) {
                const TerrainComp* alive = ters.find(
                    Handle{static_cast<u32>(it->first & 0xFFFFFFFFu),
                           static_cast<u32>(it->first >> 32)});
                if (alive == nullptr) {
                    it = g_terrainGpu.erase(it);   // a TIC morreu — a vaga
                                                  // limpa os Mesh GL
                } else {
                    ++it;
                }
            }
        }
        for (u32 i = 0; showGeom && i < ters.size(); ++i) {
            const Handle owner = ters.owner(i);
            TerrainComp& tc = ters.at(i);
            const Tic* t = g_scene.get(owner);
            if (t && !t->visible) {
                continue;   // invisível — o editor e o play NÃO desenham
            }
            if (!tc.active) {
                continue;   // o terreno DESLIGADO não desenha (o pick também
                            // não o vê — o contrato do ParticleEmitter)
            }
            if (!terrainGpuSync(owner, tc)) {
                continue;
            }
            const Mat4* modelPtr = &kIdentityModel;
            if (const Transform3D* tr = comps.transforms().find(owner)) {
                modelPtr = &tr->world;   // mantido pelo TransformSystem
            }
            st = st + terrainGpuDraw(tc, g_terrainGpu[terrainKey(owner)],
                                     *modelPtr, vp, camEye);
        }
    }

    // ---- 0.11-W (3.5b): o AGRUPAMENTO dos opacos ------------------------
    // A assinatura (bm, entry, tex, tint) — o MESMO mesh GPU desenha N
    // TICs num draw instanciado (o teto de 64 fatia lá dentro, §3.5b.3).
    // ---- 0.11-W (3.75a): o STREAM dos pendentes (as CAMADAS) ------------
    // Os grupos e os blends NÃO residentes pedem vaga ANTES da submissão:
    // o streamIn ordena por distância (perto primeiro — a distância MÍNIMA
    // dos clones manda) e carrega até ao orçamento do frame; a submissão
    // abaixo SÓ desenha o residente (a PORTA) — o resto conta
    // «a transmitir» e chega nas vagas dos frames seguintes. O lazy inline
    // de sempre fica INTACTO para os chamadores antigos (a porta só existe
    // aqui, no orquestrador).
    auto blockDist = [](BlockMesh* bm, u32 entry, const Mat4& m,
                        const Vec3& eye) -> f32 {
        // o centro do AABB do bloco NORMAL (o MESMO centro que o classify
        // usa para o z dos blends; o LOD partilha-o) transformado pelo
        // model do TIC, contra o camEye — unidades de mundo
        const u32 blockIdx =
            entry < static_cast<u32>(bm->table().size())
                ? entry
                : entry - static_cast<u32>(bm->table().size());
        const GMeshV3Block& blk = bm->table()[blockIdx];
        const f32 cx = (blk.aabbMin.x + blk.aabbMax.x) * 0.5f;
        const f32 cy = (blk.aabbMin.y + blk.aabbMax.y) * 0.5f;
        const f32 cz = (blk.aabbMin.z + blk.aabbMax.z) * 0.5f;
        const f32 px = m.m[0] * cx + m.m[4] * cy + m.m[8] * cz + m.m[12];
        const f32 py = m.m[1] * cx + m.m[5] * cy + m.m[9] * cz + m.m[13];
        const f32 pz = m.m[2] * cx + m.m[6] * cy + m.m[10] * cz + m.m[14];
        const f32 dx = px - eye.x;
        const f32 dy = py - eye.y;
        const f32 dz = pz - eye.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    std::vector<BlockMesh::StreamReq> reqs;
    u32 pendingAll = 0;
    if (!batch.empty()) {
        std::stable_sort(batch.begin(), batch.end(),
                         [](const BatchPick& a, const BatchPick& b) {
                             if (a.bm != b.bm) return a.bm < b.bm;
                             if (a.entry != b.entry) return a.entry < b.entry;
                             if (a.tex != b.tex) return a.tex < b.tex;
                             return std::memcmp(a.tint, b.tint,
                                                3 * sizeof(f32)) < 0;
                         });
        size_t k = 0;
        while (k < batch.size()) {
            size_t j = k + 1;
            while (j < batch.size() && sameKey(batch[j], batch[k])) {
                ++j;
            }
            BlockMesh* bm = batch[k].bm;
            const u32 entry = batch[k].entry;
            if (!bm->resident(entry)) {
                f32 dmin = blockDist(bm, entry, *batch[k].model, camEye);
                for (size_t t = k + 1; t < j; ++t) {
                    const f32 d =
                        blockDist(bm, entry, *batch[t].model, camEye);
                    if (d < dmin) dmin = d;
                }
                reqs.push_back(BlockMesh::StreamReq{bm, entry, dmin});
            }
            k = j;
        }
    }
    // os blends pendentes também pedem vaga (a porta da submissão é a
    // mesma — senão um blend fora da cache nunca chegava)
    for (const BlendRow& b : blends) {
        for (u32 t = 0; t < b.count; ++t) {
            if (!b.bm->resident(b.entries[t])) {
                reqs.push_back(BlockMesh::StreamReq{
                    b.bm, b.entries[t],
                    blockDist(b.bm, b.entries[t], *b.model, camEye)});
            }
        }
    }
    if (!reqs.empty()) {
        g_blockFrame.loaded += BlockMesh::streamIn(
            reqs.data(), static_cast<u32>(reqs.size()),
            BlockMesh::kBlockStreamBudgetPerFrame);
    }

    // ---- 0.11-W (3.5b): a SUBMISSÃO dos opacos (3.75a: com a PORTA) -----
    if (!batch.empty()) {
        std::vector<Mat4> mats;
        size_t k = 0;
        while (k < batch.size()) {
            size_t j = k + 1;
            while (j < batch.size() && sameKey(batch[j], batch[k])) {
                ++j;
            }
            const u32 n = static_cast<u32>(j - k);
            if (!batch[k].bm->resident(batch[k].entry)) {
                pendingAll += n;   // «a transmitir» — a vaga chega; NADA
                                   // desenhado nem carregado inline
                k = j;
                continue;
            }
            mats.clear();
            mats.reserve(n);
            for (size_t t = k; t < j; ++t) {
                mats.push_back(*batch[t].model);
            }
            BlockMesh::Stats ss;
            const DrawStats ds = batch[k].bm->drawInstancedGroup(
                g_renderer, batch[k].entry, mats.data(), n, vp, batch[k].tex,
                batch[k].tint, ss);
            g_blockFrame.drawn += ss.drawn;
            g_blockFrame.loaded += ss.loadedThisFrame;
            g_blockFrame.drawCalls += ds.drawCalls;
            g_blockFrame.drawnVerts += ds.vertices;
            g_blockFrame.instancesMerged += ds.instancesMerged;
            st = st + ds;
            k = j;
        }
    }
    g_blockFrame.pending += pendingAll;

    // ---- 1.2.9 (ADR-006) — O PASSE DA VEGETAÇÃO (opaco com MASK: o FS
    // descarta (discard) e o depth write fica ON — o caminho barato do
    // GE8320, SEM ordenação de transparência; DEPOIS dos opacos, ANTES
    // dos blends). O PLANTIO corre AQUI por TIC (o vegPlant PURO da
    // semente — determinístico, re-nasce por frame: a escultura do
    // terreno acompanha SEM estado pendurado); a altura vem do 1.º
    // terreno ATIVO (terrainWorldHeight — o MESMO dos corpos) ou da
    // origem Y do TIC. O vento é o CAMPO do frame (windTicNow) com o
    // PERFIL do tipo («folha» p/ capim+arbusto, «árvore» p/ árvore — a
    // tabela kWindProfiles) e o RELÓGIO é o da FÍSICA (um vento só).
    // 1.2.14 (Bloco B): O MOTIVO POR TIC da vegetação (a aferição é
    // FORA do gate do renderer — o motivo não depende do shader)
    {
        char motivoVeg[224];
        const auto& vegsD = comps.vegetations();
        for (u32 i = 0; i < vegsD.size(); ++i) {
            const Tic* vtD = g_scene.get(vegsD.owner(i));
            const VegetationComp& vcD = vegsD.at(i);
            const Transform3D* trD =
                comps.transforms().find(vegsD.owner(i));
            const char* motivo = nullptr;
            if (!vtD || !vtD->active || !vtD->visible || !vcD.active ||
                !trD) {
                motivo = !vtD ? "o TIC já não existe na cena"
                         : !vtD->active ? "o TIC está desativado"
                         : !vtD->visible
                             ? "o TIC está invisível (o olho da Hierarquia)"
                         : !vcD.active
                             ? "o componente está inativo (o campo «ativa» "
                               "do Inspector)"
                               : "sem Transform3D (a vegetação não sabe "
                                 "onde plantar)";
            } else if (veg::vegCount(vcD.density, vcD.radius) == 0) {
                std::snprintf(motivoVeg, sizeof(motivoVeg),
                              "densidade×raio dá 0 plantas (densidade %.1f, "
                              "raio %.1f — aumente no Inspector)",
                              vcD.density, vcD.radius);
                motivo = motivoVeg;
            } else if (!g_veg.ok()) {
                // 1.2.28 (R-086): estacionada — o MOTIVO honesto (o código
                // está lá, o boot não o inicializa por hotfix)
                std::snprintf(motivoVeg, sizeof(motivoVeg), "%s",
                              parked::kVegetacao ? parked::kMotivo
                              : (g_veg.initError() ? g_veg.initError()
                                : "o renderizador da vegetação não "
                                  "inicializou"));
                motivo = motivoVeg;
            } else if (!showGeom) {
                motivo = "a camada da geometria está desligada (o olho da "
                         "toolbar)";
            }
            drawdiag::report(diagKeyOf(vegsD.owner(i)),
                             vtD ? vtD->name.c_str() : "?", "Vegetação",
                             motivo);
        }
    }
    if (g_veg.ok() && showGeom && comps.vegetations().size() > 0) {
        const auto& vegs = comps.vegetations();
        // os terrenos ativos p/ o plantio (o MESMO recolhimento da física)
        struct Terreno { const TerrainComp* tc; const Transform3D* tr; };
        std::vector<Terreno> terrenos;
        {
            const auto& ts = comps.terrains();
            for (u32 i = 0; i < ts.size(); ++i) {
                const Tic* tt = g_scene.get(ts.owner(i));
                const TerrainComp* tc = &ts.at(i);
                const Transform3D* tr = comps.transforms().find(ts.owner(i));
                if (tt && tt->active && tt->visible && tc->active && tr) {
                    terrenos.push_back({tc, tr});
                }
            }
        }
        static veg::VegInstance sPlantadas[veg::kMaxInstances];
        for (u32 i = 0; i < vegs.size(); ++i) {
            const Tic* vt = g_scene.get(vegs.owner(i));
            const VegetationComp& vc = vegs.at(i);
            const Transform3D* tr = comps.transforms().find(vegs.owner(i));
            if (!vt || !vt->active || !vt->visible || !vc.active || !tr) {
                continue;   // o motivo já foi reportado na aferição de cima
            }
            const u32 n = veg::vegCount(vc.density, vc.radius);
            if (n == 0) {
                continue;   // idem (o motivo subiu)
            }
            const f32 oy = tr->world.m[13];   // a origem Y (sem terreno)
            struct Cb { std::vector<Terreno>* ts; f32 oy; };
            Cb cb{&terrenos, oy};
            auto heightAt = [](f32 x, f32 z, void* c) -> f32 {
                const Cb* d = static_cast<const Cb*>(c);
                for (const Terreno& t : *d->ts) {
                    const f32 h = terrain::terrainWorldHeight(*t.tc, *t.tr,
                                                              x, z);
                    if (h > -1e29f) {
                        return h;
                    }
                }
                return d->oy;
            };
            veg::vegPlant(vc, tr->world.m[12], tr->world.m[14], oy,
                          heightAt, &cb, sPlantadas, n);
            VegetationRender::Params vp2;
            vp2.vp = vp.m;
            vp2.eye[0] = camEye.x;
            vp2.eye[1] = camEye.y;
            vp2.eye[2] = camEye.z;
            vp2.plants = sPlantadas;
            vp2.count = n;
            vp2.kind = vc.kind;
            // a dimensão do tipo × a ESCALA do TIC (o y escala a altura)
            f32 sw = 0.5f;
            f32 sh = 0.35f;
            veg::vegSize(vc.kind, sw, sh);
            const f32 sy = tr->scale.y >= 0.0f ? tr->scale.y : -tr->scale.y;
            const f32 sxz = (tr->scale.x >= 0.0f ? tr->scale.x
                                                 : -tr->scale.x);
            vp2.sizeW = sw * (sxz > 1e-4f ? sxz : 1.0f);
            vp2.sizeH = sh * (sy > 1e-4f ? sy : 1.0f);
            vp2.swayA =
                kWindProfiles[static_cast<u8>(veg::vegWindProfile(vc.kind))]
                    .swayA;
            vp2.windDir[0] = windTicNow ? windTicNow->windDirection[0]
                                        : 0.0f;
            vp2.windDir[1] = windTicNow ? windTicNow->windDirection[1]
                                        : 0.0f;
            vp2.windDir[2] = windTicNow ? windTicNow->windDirection[2]
                                        : 0.0f;
            vp2.windStrength = windTicNow ? windTicNow->windStrength : 0.0f;
            vp2.windGust[0] = windTicNow ? windTicNow->gustStrength : 0.0f;
            vp2.windGust[1] = windTicNow ? windTicNow->gustFreq : 0.0f;
            vp2.windNoise[0] = windTicNow ? windTicNow->noiseScale : 0.0f;
            vp2.windNoise[1] = windTicNow ? windTicNow->noiseSpeed : 0.0f;
            vp2.time = g_physics.windTime;
            const DrawStats stV = g_veg.draw(vp2);
            st = st + stV;
            // 1.2.20 (Bloco A): a linha POSITIVA da vegetação (idem água)
            {
                const f32 posV[3] = {tr->world.m[12], tr->world.m[13],
                                    tr->world.m[14]};
                const f32 sclV[3] = {tr->scale.x, tr->scale.y, tr->scale.z};
                // 1.2.26 (Bloco 1): a NOTA — as INSTÂNCIAS REAIS do draw
                // (o pedido do dono: «confirma que desenha instâncias
                // reais») e o aviso se o shader é o SIMPLES de fallback
                char notaVeg[96];
                std::snprintf(notaVeg, sizeof(notaVeg), "%u plantas%s",
                              n,
                              g_veg.fallbackActive()
                                  ? " (shader simples — sem vento/procedural)"
                                  : "");
                drawdiag::reportDrawn(diagKeyOf(vegs.owner(i)),
                                      vt->name.c_str(), "Vegetação",
                                      stV.drawCalls, stV.vertices, posV,
                                      sclV, notaVeg);
            }
            firstDrawGlCheck(1, "vegetação");
        }
    }
    // os blends colhidos (a ordem longe→perto DENTRO de cada TIC; a
    // submissão corre DEPOIS de todos os opacos — a única ordem em que a
    // mistura clássica é correta para o frame inteiro). 0.11-W (3.75a): a
    // PORTA do stream — só o residente entra; o filtro é ESTÁVEL (a ordem
    // longe→perto sobrevive) e o pendente conta «a transmitir».
    std::vector<u32> blendKeep;
    std::vector<u32> blendEntF;
    std::vector<f32> blendZF;
    for (const BlendRow& b : blends) {
        blendKeep.clear();
        for (u32 t = 0; t < b.count; ++t) {
            if (b.bm->resident(b.entries[t])) {
                blendKeep.push_back(t);
            }
        }
        pendingAll = b.count - static_cast<u32>(blendKeep.size());
        g_blockFrame.pending += pendingAll;
        if (blendKeep.empty()) {
            continue;   // nada residente neste TIC — a vaga chega
        }
        blendEntF.clear();
        blendZF.clear();
        blendEntF.reserve(blendKeep.size());
        blendZF.reserve(blendKeep.size());
        for (u32 t : blendKeep) {
            blendEntF.push_back(b.entries[t]);
            blendZF.push_back(b.zNdc[t]);
        }
        BlockMesh::Stats ss;
        const DrawStats ds = b.bm->drawBlendPicks(
            g_renderer, blendEntF.data(), b.model, blendZF.data(),
            static_cast<u32>(blendEntF.size()), vp, b.tex, b.tint, ss);
        g_blockFrame.drawn += ss.drawn;
        g_blockFrame.loaded += ss.loadedThisFrame;
        g_blockFrame.drawCalls += ds.drawCalls;
        g_blockFrame.drawnVerts += ds.vertices;
        st = st + ds;
    }

    // ---- 1.2.9 (ADR-006) — O PASSE DA ÁGUA (transparente — DENTRO do
    // passe da geometria, DEPOIS dos blends, SEM render target extra: a
    // decisão do ADR — o nível SIMPLES). A água lê a GRADE DO CÉU/SOL do
    // frame (gradeNow/sunDirNow — o Fresnel de 2 termos do FS) e o VENTO
    // do windTicNow (a direção de viagem das ondas — o padrão uWind×t). O
    // RELÓGIO é o da FÍSICA (g_physics.windTime — o MESMO da flutuação:
    // física e visual NUNCA divergem; fora do Play fica congelado, o
    // contrato declarado do windForce). Múltiplos TICs ordenam LONGE→PERTO
    // (a NORMA do passe — sem exceções à regra da casa).
    // 1.2.14 (Bloco B): O MOTIVO POR TIC — a linha honesta na Consola. A
    // AFERIÇÃO é FORA do gate do renderer (o motivo NÃO depende do
    // shader; o draw sim): cada água diz O SEU motivo — o estado do TIC,
    // a pegada, o renderer morto ou a camada desligada (a MAIS
    // ESPECÍFICA ganha)
    {
        char motivoAgua[224];
        const auto& wats = comps.waters();
        for (u32 i = 0; i < wats.size(); ++i) {
            const Tic* wt2 = g_scene.get(wats.owner(i));
            const WaterComp* wc = &wats.at(i);
            const Transform3D* tr = comps.transforms().find(wats.owner(i));
            const char* motivo = nullptr;
            if (!wt2 || !wt2->active || !wt2->visible || !wc->active ||
                !tr) {
                motivo = !wt2 ? "o TIC já não existe na cena"
                         : !wt2->active ? "o TIC está desativado"
                         : !wt2->visible
                             ? "o TIC está invisível (o olho da Hierarquia)"
                         : !wc->active
                             ? "o componente está inativo (o campo «ativa» "
                               "do Inspector)"
                               : "sem Transform3D (a água não sabe onde ficar)";
            } else {
                const f32 halfX =
                    tr->scale.x >= 0.0f ? tr->scale.x : -tr->scale.x;
                const f32 halfZ =
                    tr->scale.z >= 0.0f ? tr->scale.z : -tr->scale.z;
                if (halfX <= 1e-4f || halfZ <= 1e-4f) {
                    std::snprintf(motivoAgua, sizeof(motivoAgua),
                                  "a pegada (escala XZ do TIC) é ZERO — "
                                  "escala (%.1f, %.1f, %.1f), pos (%.1f, "
                                  "%.1f, %.1f); aumente a escala no "
                                  "Transform (a água ocupa |escala| XZ)",
                                  tr->scale.x, tr->scale.y, tr->scale.z,
                                  tr->world.m[12], tr->world.m[13],
                                  tr->world.m[14]);
                    motivo = motivoAgua;
                } else if (!g_water.ok()) {
                    // 1.2.28 (R-086): estacionada — o MOTIVO honesto
                    std::snprintf(motivoAgua, sizeof(motivoAgua), "%s",
                                  parked::kAgua ? parked::kMotivo
                                  : (g_water.initError() ? g_water.initError()
                                    : "o renderizador da água não "
                                      "inicializou"));
                    motivo = motivoAgua;
                } else if (!showGeom) {
                    motivo = "a camada da geometria está desligada (o olho "
                             "da toolbar)";
                }
            }
            drawdiag::report(diagKeyOf(wats.owner(i)),
                             wt2 ? wt2->name.c_str() : "?", "Água", motivo);
        }
    }
    if (g_water.ok() && showGeom && comps.waters().size() > 0) {
        struct AguaPick {
            const WaterComp* wc;
            const Transform3D* tr;
            const Tic* t;
            Handle h;
            f32 z;
        };
        std::vector<AguaPick> aguasDraw;
        const auto& wats = comps.waters();
        for (u32 i = 0; i < wats.size(); ++i) {
            const Tic* wt2 = g_scene.get(wats.owner(i));
            const WaterComp* wc = &wats.at(i);
            const Transform3D* tr = comps.transforms().find(wats.owner(i));
            if (!wt2 || !wt2->active || !wt2->visible || !wc->active ||
                !tr) {
                continue;
            }
            const f32 halfX =
                tr->scale.x >= 0.0f ? tr->scale.x : -tr->scale.x;
            const f32 halfZ =
                tr->scale.z >= 0.0f ? tr->scale.z : -tr->scale.z;
            if (halfX <= 1e-4f || halfZ <= 1e-4f) {
                continue;
            }
            // o z de NDC do centro (a ordem longe→perto — o MESMO critério
            // dos blends da casa)
            const Mat4 mvp = Mat4::mul(vp, tr->world);
            const f32 zNdc = mvp.m[3] * 0.0f + mvp.m[7] * 0.0f +
                             mvp.m[11] * wc->waveHeight +
                             mvp.m[15];   // w do clip do centro (0, wave, 0)
            aguasDraw.push_back({wc, tr, wt2, wats.owner(i), zNdc});
        }
        std::stable_sort(aguasDraw.begin(), aguasDraw.end(),
                         [](const AguaPick& a, const AguaPick& b) {
                             return a.z < b.z;   // longe (z pequeno) primeiro
                         });
        for (const AguaPick& ap : aguasDraw) {
            WaterRender::Params wp2;
            wp2.vp = vp.m;
            wp2.origin[0] = ap.tr->world.m[12];
            wp2.origin[1] = ap.tr->world.m[13];
            wp2.origin[2] = ap.tr->world.m[14];
            wp2.half[0] = ap.tr->scale.x >= 0.0f ? ap.tr->scale.x
                                                 : -ap.tr->scale.x;
            wp2.half[1] = ap.tr->scale.z >= 0.0f ? ap.tr->scale.z
                                                 : -ap.tr->scale.z;
            wp2.waveHeight = ap.wc->waveHeight;
            wp2.color[0] = ap.wc->color[0];
            wp2.color[1] = ap.wc->color[1];
            wp2.color[2] = ap.wc->color[2];
            wp2.alpha = ap.wc->alpha;
            wp2.windDir[0] = windTicNow ? windTicNow->windDirection[0]
                                        : 1.0f;
            wp2.windDir[1] = windTicNow ? windTicNow->windDirection[1]
                                        : 0.0f;
            wp2.windDir[2] = windTicNow ? windTicNow->windDirection[2]
                                        : 0.0f;
            wp2.time = g_physics.windTime;
            wp2.eye[0] = camEye.x;
            wp2.eye[1] = camEye.y;
            wp2.eye[2] = camEye.z;
            for (int c = 0; c < 3; ++c) {
                wp2.horizon[c] = gradeNow.hor[c];
                wp2.zenith[c] = gradeNow.zen[c];
                wp2.sunCol[c] = gradeNow.sun[c];
            }
            wp2.sunDir[0] = sunDirNow[0];
            wp2.sunDir[1] = sunDirNow[1];
            wp2.sunDir[2] = sunDirNow[2];
            drainGlErrors();   // 1.2.14: os pecados de trás não são da água
            const DrawStats stW = g_water.draw(wp2);
            st = st + stW;
            // 1.2.20 (Bloco A): a linha POSITIVA — draws/vértices/pos/
            // escala na Consola (o dono VÊ o que o passe fez)
            {
                const f32 posW[3] = {ap.tr->world.m[12], ap.tr->world.m[13],
                                    ap.tr->world.m[14]};
                const f32 sclW[3] = {ap.tr->scale.x, ap.tr->scale.y,
                                     ap.tr->scale.z};
                drawdiag::reportDrawn(diagKeyOf(ap.h),
                                      ap.t ? ap.t->name.c_str() : "?",
                                      "Água", stW.drawCalls, stW.vertices,
                                      posW, sclW,
                                      g_water.fallbackActive()
                                          ? "shader simples (sem Fresnel)"
                                          : nullptr);
            }
            firstDrawGlCheck(0, "água");
        }
    }

    // ---- 0.12-Y-F1: o PASSE das PARTÍCULAS (transparentes — DEPOIS dos
    // opacos; depth test ON, depth write OFF). O uTime é o g_fxTime (o
    // relógio do frame real: a pausa congela — a mesma honra do céu) e a
    // base da câmara é a MESMA extração do céu (sky::viewBasis).
    // ---- 1.2.8 (ADR-011): O VENTO COMO CAMPO — o windTicNow já foi lido
    // no TOPO da geometria (a leitura SUBIU na 1.2.9: a vegetação e a
    // água também o leem; o campo viaja nos Params das partículas e o VS
    // calcula o windAt do VÉRTICE com a MESMA fórmula da CPU). O FLASH da
    // trovoada já foi lido no bloco do Environment (o céu desenha ANTES
    // das partículas — a ordem do frame).
    // 1.2.8 (ADR-011) — AS CORDAS: o render POR LINHA no fim do passe da
    // geometria (as linhas TESTAM depth e vivem NO MUNDO — os TICs
    // tapam-nas como a qualquer corpo; o âmbar da casa, SEM cor nova
    // fora do Theme). Sem física (editor): a corda desenha a pose do
    // último tick (a de nascimento é esticada ao alto — honesta).
    // 1.2.14 (Bloco B): A CORDA — o NASCIMENTO e os MOTIVOS fora do gate
    // do renderer (a geometria é do COMPONENTE; só o draw é do shader).
    // A CAUSA PROVADA do print do dono: a física só avança em Play
    // (g_physics.enabled = playMode) — o nascimento vivia DENTRO do tick,
    // logo o editor ficava SEM corda até ao 1.º Play. AGORA a birthPose
    // (a FONTE ÚNICA da física) nasce NO DRAW do editor: a corda esticada
    // do prego desde o 1.º frame, honesta.
    {
        char motivoCorda[224];
        auto& rpsN = g_scene.components().ropes();
        for (u32 i = 0; i < rpsN.size(); ++i) {
            const Tic* rtN = g_scene.get(rpsN.owner(i));
            const Transform3D* rtrN =
                comps.transforms().find(rpsN.owner(i));
            const char* motivo = nullptr;
            if (!rtN || !rtN->active || !rtN->visible) {
                motivo = !rtN ? "o TIC já não existe na cena"
                         : !rtN->active ? "o TIC está desativado"
                                        : "o TIC está invisível (o olho da "
                                          "Hierarquia)";
            } else if (rtrN == nullptr) {
                motivo = "sem Transform3D (a corda não sabe onde pendurar "
                         "o prego)";
            } else {
                RopeComp& rcN = rpsN.at(i);
                // o NASCIMENTO do editor (sem física): a pose da FONTE
                // ÚNICA — a geometria EXISTE mesmo com o renderer morto
                if (!rcN.init || rcN.pts.size() < 2) {
                    rcN.birthPose(Vec3{rtrN->world.m[12], rtrN->world.m[13],
                                       rtrN->world.m[14]});
                }
                if (!g_ropes.ok()) {
                    // 1.2.28 (R-086): estacionada — o MOTIVO honesto
                    std::snprintf(motivoCorda, sizeof(motivoCorda), "%s",
                                  parked::kCorda ? parked::kMotivo
                                  : (g_ropes.initError() ? g_ropes.initError()
                                    : "o renderizador da corda não "
                                      "inicializou"));
                    motivo = motivoCorda;
                }
            }
            drawdiag::report(diagKeyOf(rpsN.owner(i)),
                             rtN ? rtN->name.c_str() : "?", "Corda", motivo);
        }
    }
    if (g_ropes.ok()) {
        const auto& rps = comps.ropes();
        for (u32 i = 0; i < rps.size(); ++i) {
            const Tic* rt = g_scene.get(rps.owner(i));
            if (!rt || !rt->active || !rt->visible) {
                continue;   // o motivo já foi reportado na aferição
            }
            const RopeComp* rc = &rps.at(i);
            if (rc->pts.size() < 2) {
                continue;   // idem
            }
            drainGlErrors();   // 1.2.14: os pecados de trás não são da corda
            g_ropes.draw(vp.m, rc->pts.data(),
                         static_cast<u32>(rc->pts.size()),
                         theme::kTheme.accent);
            // 1.2.20 (Bloco A): a linha POSITIVA da corda (idem água)
            {
                const Transform3D* rtr =
                    comps.transforms().find(rps.owner(i));
                const f32 posR[3] = {rtr ? rtr->world.m[12] : 0.0f,
                                     rtr ? rtr->world.m[13] : 0.0f,
                                     rtr ? rtr->world.m[14] : 0.0f};
                const f32 sclR[3] = {
                    rtr ? rtr->scale.x : 1.0f, rtr ? rtr->scale.y : 1.0f,
                    rtr ? rtr->scale.z : 1.0f};
                drawdiag::reportDrawn(diagKeyOf(rps.owner(i)),
                                      rt->name.c_str(), "Corda", 1u,
                                      static_cast<u32>(rc->pts.size()),
                                      posR, sclR);
            }
            firstDrawGlCheck(2, "corda");
        }
    }
    gldbg::passBoundary("geometria", passIn, gldbg::capture());   // 0.12-Z F0
    gldbg::checkErrors("geometria");
    if (g_particles.ok() && showPart) {
        const gldbg::PassState partIn = gldbg::capture();   // 0.12-Z F0
        const auto& pes = comps.particleEmitters();
        for (u32 i = 0; i < pes.size(); ++i) {
            const Tic* pt = g_scene.get(pes.owner(i));
            if (!pt || !pt->active || !pes.at(i).active) {
                continue;   // o MESMO invariante dos outros componentes
            }
            // 0.12-Z2 F3: O CLIMA SEGUE A CÂMARA — o TIC com
            // AmbientEnvironment ATIVO e weatherType != NONE vive À VOLTA
            // do observador (fx::followOrigin — o volume do mundo); o
            // jorro do UTILIZADOR fica na origem do TIC (byte a byte). O
            // orçamento do FPS toca SÓ o clima.
            // 0.12-W-1: o clima também vive no EMISSOR ALVO — o TIC cujo
            // NOME é o targetEmitter de um AmbientEnvironment ATIVO (o
            // fluxo dos DOIS TICs: o "RainEmitter" controlado pelo
            // "WeatherController" segue a câmara e paga o orçamento como
            // o clima da Y-F2; o jorro do utilizador — sem AE no TIC e sem
            // nome de alvo — fica na origem, byte a byte)
            const AmbientEnvironment* ae =
                pt->getComponent<AmbientEnvironment>();
            bool isWeather =
                ae && ae->active &&
                ae->weatherType != AmbientEnvironment::kWeatherNone;
            if (!isWeather) {
                const auto& aesW = comps.ambients();
                for (u32 a = 0; a < aesW.size(); ++a) {
                    const Tic* at = g_scene.get(aesW.owner(a));
                    if (at && at->active && aesW.at(a).active &&
                        aesW.at(a).weatherType !=
                            AmbientEnvironment::kWeatherNone &&
                        aesW.at(a).targetEmitter == pt->name) {
                        isWeather = true;
                        break;
                    }
                }
            }
            const Transform3D* tr = pt->getComponent<Transform3D>();
            if (!tr && !isWeather) {
                continue;   // sem Transform não há origem (o preset SEMPRE
                            // traz um — o .goni à mão pode não ter)
            }
            ParticleRenderer::Params pp;
            pp.vp = vp.m;
            // a base da câmara pela FONTE ÚNICA (o Vec3 da casa; o
            // Params usa f32[3] — a cópia é a ponte honesta; o fwd serve
            // ao ALVO do clima em Play)
            Vec3 rightV, upV, fwdV;
            sky::viewBasis(view, rightV, upV, fwdV);
            pp.right[0] = rightV.x;
            pp.right[1] = rightV.y;
            pp.right[2] = rightV.z;
            pp.up[0] = upV.x;
            pp.up[1] = upV.y;
            pp.up[2] = upV.z;
            if (isWeather) {
                // 0.12-Z2 F3: o ALVO do clima — À VOLTA do que a câmara
                // OLHA: no editor a orbit mira o target (eye + fwd·dist =
                // o target exato pela MESMA base), em Play a câmara de
                // cena olha à frente (eye + fwd·meio volume). A 1.ª run do
                // --clima PROVOU que seguir o OLHO põe o volume fora do
                // frustum descendente (0 px de chuva).
                const f32 aimDist = g_editor.playMode
                                        ? pes.at(i).spawnRadius * 0.5f
                                        : g_camera.dist;
                const f32 aim[3] = {camEye.x + fwdV.x * aimDist,
                                    camEye.y + fwdV.y * aimDist,
                                    camEye.z + fwdV.z * aimDist};
                f32 origem[3];
                fx::followOrigin(aim, pes.at(i).spawnRadius, origem);
                pp.pos[0] = origem[0];
                pp.pos[1] = origem[1];
                pp.pos[2] = origem[2];
                // o volume: o buffer nasce unitário ×kSpawnRadius — o
                // raio do clima escala o offset no VS (uSpawnScale)
                pp.spawnScale = fx::spawnScale(pes.at(i).spawnRadius,
                                               fx::kSpawnRadius);
            } else {
                pp.pos[0] = tr->world.m[12];   // a coluna da TRANSLAÇÃO (a
                pp.pos[1] = tr->world.m[13];   // mesma leitura do impostor)
                pp.pos[2] = tr->world.m[14];
            }
            pp.time = g_fxTime;
            // 1.2.8 (ADR-011): o CAMPO inteiro viaja nos Params — o VS
            // calcula o windAt do vértice (a MESMA fórmula da CPU; sem
            // WindTIC: tudo zero — a F1 byte a byte)
            pp.windDir[0] = windTicNow ? windTicNow->windDirection[0]
                                       : 0.0f;
            pp.windDir[1] = windTicNow ? windTicNow->windDirection[1]
                                       : 0.0f;
            pp.windDir[2] = windTicNow ? windTicNow->windDirection[2]
                                       : 0.0f;
            pp.windStrength = windTicNow ? windTicNow->windStrength : 0.0f;
            pp.windGust[0] =
                windTicNow ? windTicNow->gustStrength : 0.0f;
            pp.windGust[1] = windTicNow ? windTicNow->gustFreq : 0.0f;
            pp.windNoise[0] =
                windTicNow ? windTicNow->noiseScale : 0.0f;
            pp.windNoise[1] =
                windTicNow ? windTicNow->noiseSpeed : 0.0f;
            const ParticleEmitter& pe = pes.at(i);
            pp.lifetime = pe.lifetime;
            pp.vel[0] = pe.velocity[0];
            pp.vel[1] = pe.velocity[1];
            pp.vel[2] = pe.velocity[2];
            pp.grav[0] = pe.gravity[0];
            pp.grav[1] = pe.gravity[1];
            pp.grav[2] = pe.gravity[2];
            pp.startSize = pe.startSize;
            pp.endSize = pe.endSize;
            // 0.12-Z2 F3: O PISO EM PÍXEIS — o tamanho-mundo de
            // kMinParticlePx píxeis à profundidade do centro (a pura
            // fx::minWorldPerDepth; 0.0 = o piso morto de sempre)
            pp.minWorldPerDepth = partMinW;
            for (int c = 0; c < 4; ++c) {
                pp.startCol[c] = pe.startColor[c];
                pp.endCol[c] = pe.endColor[c];
            }
            pp.maxParticles = pe.maxParticles;
            // o ORÇAMENTO do FPS: o count do CLIMA degrada/recupera (a
            // EMA do frame real; o piso 0.25 — nunca zero; o utilizador
            // fora)
            if (isWeather) {
                pp.maxParticles = g_weatherBudget.count(pp.maxParticles);
            }
            // a textura LAZY (o cache pelo path vive no renderer; o path
            // vazio = o sprite procedural — uHasTex 0)
            if (!pe.texturePath.empty() && g_storage) {
                g_particles.setTexture(g_storage.get(), pe.texturePath);
                pp.hasTex = true;
            }
            const DrawStats ds = g_particles.draw(pp);
            st = st + ds;
        }
        gldbg::passBoundary("particulas", partIn, gldbg::capture());
        gldbg::checkErrors("particulas");
    }
    gldbg::passBoundary("pass3D", passIn, gldbg::capture());   // 0.12-Z F0
    gldbg::checkErrors("pass3D");
    return st;
}

void drawToast() {
    if (g_toastT <= 0.0f || !g_ui.hasFont()) {
        return;
    }
    const f32 alpha = g_toastT < 1.0f ? g_toastT : 1.0f;
    // F4.2: toast dentro da safe-area (acima da status line, que também vive
    // no contentRect)
    const f32 ox = g_ui.safeLeft();
    const f32 oy = g_ui.safeTop();
    const f32 aw = static_cast<f32>(g_egl.width()) - ox - g_ui.safeRight();
    const f32 ah = static_cast<f32>(g_egl.height()) - oy - g_ui.safeBottom();
    // F4.2/B2: o texto do toast nunca excede a área útil menos as margens
    char toastFit[sizeof(g_toast)];
    textfit::ellipsize(g_toast, aw - theme::dp(64.0f),
                       [](const char* s) { return g_ui.fontWidth(s); },
                       toastFit, sizeof(toastFit));
    // 0.9.0 (spec M): BOTTOM-CENTER, ≥48dp de altura, SURFACE-2 com raio
    // 8dp, auto-3s (g_toastT já é o relógio de 3 s de sempre), text-1.
    // 0.11-Y (Y-2): as medidas passam pela dp() — A LEI R-018 (eram px
    // crus: a 2.0 o toast media metade e o kBottomTabH cru subtraía 32px
    // de uma faixa de 64 — o toast MERGULHAVA na tab bar; a varredura da
    // FASE 31 apanhou-o ao vivo)
    const f32 tw = g_ui.fontWidth(toastFit);
    const f32 bw = tw + theme::dp(48.0f);
    const f32 bh2 = theme::dp(48.0f);
    const f32 bx = ox + (aw - bw) * 0.5f;
    // por CIMA da tab bar do painel de baixo (spec E) — 16dp de folga
    const f32 by = oy + ah - bh2 - theme::dp(safe::kBottomTabH) -
                   theme::dp(safe::kStatusH) - theme::dp(16.0f);
    // 0.12-B (B-3): o toast é OPACO — a FONTE ÚNICA vpchrome::toastColors
    // (o vidro 0.86 com o fade misturava a cena e o «joystick adicionado»
    // ficava ilegível; o contraste ≥4.5 agora não depende do que está por
    // baixo — os pins aferem a fonte, o M-B3b devolve o cinza-vidro)
    f32 bg[4];
    f32 tx[4];
    editor::vpchrome::toastColors(bg, tx);
    (void)alpha;
    // 0.11-Y (Y-2): o scope do OVERLAY de propósito — o toast é «por CIMA
    // da tab bar» POR DESENHO (a decisão da casa, FASEs 15.x: «fora da
    // conta»); o audit marca as entradas overlay=true e o validador não
    // as conta como cruzamento
    g_ui.auditOverlayBegin();
    g_ui.panelRounded(bx, by, bw, bh2, theme::kRadiusCard, bg);
    g_ui.label(bx + theme::dp(24.0f),
               by + (bh2 - g_ui.textMetrics().block()) * 0.5f +
                   g_ui.textMetrics().ascent,
               toastFit, tx);
    g_ui.auditOverlayEnd();
}

// 0.6.8: status line inferior partilhada pelos DOIS modos (fps/tics/verts/
// dc/formato/cache — em play também é útil e não é painel de edição).
// 0.10-M (PASSO 4): os BLOCOS do frame — «bl desenhados/totais» (a métrica
// real do render por blocos, coerente com o dc/verts da MESMA linha; sem
// blocos em cena o campo não aparece — a linha de sempre fica intacta).
void statusLine(const DrawStats& st3d, const DrawStats& stGrid) {
    const DrawStats total = st3d + stGrid + g_lastUiStats;
    char status[192];
    if (g_blockFrame.any) {
        std::snprintf(status, sizeof(status),
                      "fps %d  tics %u  verts %u  dc %u  bl %u/%u  am %u at %u"
                      "  %s c%u/%u",
                      static_cast<int>(g_fps + 0.5f), g_scene.count(),
                      total.vertices, total.drawCalls, g_blockFrame.drawn,
                      g_blockFrame.total, g_gpu.meshCount(),
                      g_gpu.textureCount(),
                      shortTexFormat(g_hwCompressor.lastFormat()),
                      g_texCache ? g_texCache->hits() : 0u,
                      g_texCache ? g_texCache->misses() : 0u);
    } else {
        std::snprintf(status, sizeof(status),
                      "fps %d  tics %u  verts %u  dc %u  am %u at %u  %s c%u/%u",
                      static_cast<int>(g_fps + 0.5f), g_scene.count(),
                      total.vertices, total.drawCalls,
                      g_gpu.meshCount(), g_gpu.textureCount(),
                      shortTexFormat(g_hwCompressor.lastFormat()),
                      g_texCache ? g_texCache->hits() : 0u,
                      g_texCache ? g_texCache->misses() : 0u);
    }
    // 0.12-Z F3 — O INDICADOR DE SAÚDE DO RENDERER (SÓ no debug — o mestre
    // ON): «GL: OK» ou «GL: RECRIADO n» — o dono vê o ciclo de vida sem
    // abrir o log
    if (gldbg::g_masks.master) {
        const size_t len = std::strlen(status);
        std::snprintf(status + len, sizeof(status) - len, "  GL: %s",
                      g_contextRecreations == 0
                          ? "OK"
                          : ([&] {
                                static char buf[32];
                                std::snprintf(buf, sizeof(buf),
                                              "RECRIADO %u",
                                              g_contextRecreations);
                                return buf;
                            })());
    }
    // 0.11-T (FASE 3.5a): o chip do SKINNED CULL — «skinned: culled %u/%u»
    // (os skinados que o frame NÃO desenhou por estarem fora do frustum,
    // sobre os skinados em cena — o padrão do chip bl desenhados/totais;
    // SÓ nasce com skinados em cena: sem eles a linha fica byte a byte).
    if (g_skinFrame.any) {
        const size_t len = std::strlen(status);
        std::snprintf(status + len, sizeof(status) - len,
                      "  skinned: culled %u/%u", g_skinFrame.culled,
                      g_skinFrame.skinados);
    }
    // 0.11-W (3.75b): o chip do IMPOSTOR — «imp %u» (os TICs que este
    // frame desenhou como PNG alfa; SÓ nasce com impostores ativos: sem
    // eles a linha fica byte a byte — o MESMO padrão do chip skinned)
    if (g_impFrame.any) {
        const size_t len = std::strlen(status);
        std::snprintf(status + len, sizeof(status) - len, "  imp %u",
                      g_impFrame.drawn);
    }
    g_ui.statusLine(status);
    std::snprintf(g_statusLine, sizeof(g_statusLine), "%s", status);
}

// 0.9.0 (spec F) — captura da MINIATURA no fim do frame de um save.
// Ponto SEGURO: depois do endFrame (frame completo no backbuffer, nada em
// vias de desenho) e antes do swap (o conteúdo ainda está no buffer traseiro
// — depois do swap o conteúdo é indefinido por definição EGL). Lê SÓ a
// viewport central (a área 3D entre os painéis — SEM chrome; em Play, o
// contentRect inteiro). 0.9.6.18 (HOTFIX D7): o frame SÓ faz o glReadPixels
// (ms); o flip+crop+downsample (256×144)+encode PNG+escrita correm no
// THREAD DE JOBS (o padrão ImportJob) — o hot path do render NUNCA espera
// pelo encode, e o save NUNCA bloqueia.
static void captureThumbIfPending(f32 w, f32 h) {
    if (!g_thumbPending) {
        return;
    }
    // D16: o frame do gesto (menu aberto) cede a vez ao frame seguinte
    if (g_thumbArmDelay > 0) {
        --g_thumbArmDelay;
        return;
    }
    // D16: a captura é da CENA — um frame com overlay modal (menu,
    // settings, browser, teclado, backdrop opaco) NUNCA é capturado;
    // espera o primeiro frame limpo (re-arma; se o teardown chegar
    // antes, o thumbJobWait loga a captura abandonada)
    if (editor::anyOverlayOpen(g_editor)) {
        return;
    }
    g_thumbPending = false;
    if (!g_projectReady || !g_storage) {
        elog::warn("thumb: captura falhou (sem projeto/storage)");
        return;
    }
    // um job anterior ainda a correr? o NOVO save não o espera: arma de
    // novo no próximo frame (o save mais recente vence — o buffer só é
    // capturado quando o worker está livre)
    if (g_thumbJob.active.load()) {
        g_thumbPending = true;
        return;
    }
    const UiRect r = g_editor.playMode
        ? safe::contentRect(w, h, g_ui.safeArea())
        : safe::centerRect(w, h, g_ui.safeArea(), currentDrawerH(),
                           g_editor.showInspector, g_editor.hierW,
                           g_editor.inspW);
    const u32 rw = static_cast<u32>(r.w);
    const u32 rh = static_cast<u32>(r.h);
    if (rw < 16 || rh < 16) {
        // viewport degenerado (transição/lifecycle) — sem thumb
        elog::warn("thumb: captura falhou (viewport degenerado %ux%u)",
                   rw, rh);
        return;
    }
    // o TRABALHO DO FRAME: um glReadPixels (o mesmo ponto seguro de
    // sempre — o frame completo está no backbuffer, ainda não passou ao
    // ecrã); o buffer passa a ser DO worker
    g_thumbJob.rgba.assign(static_cast<size_t>(rw) * rh * 4u, 0u);
#ifndef GL_PACK_ALIGNMENT
#define GL_PACK_ALIGNMENT 0x0D05   // stub do CI não define (GLES3 real define)
#endif
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(static_cast<GLint>(r.x),
                 static_cast<GLint>(h - r.y - r.h),
                 static_cast<GLsizei>(rw), static_cast<GLsizei>(rh),
                 GL_RGBA, GL_UNSIGNED_BYTE, g_thumbJob.rgba.data());
    g_thumbJob.rw = rw;
    g_thumbJob.rh = rh;
    g_thumbJob.ok = false;
    g_thumbJob.done.store(false);
    g_thumbJob.active.store(true);
    g_thumbJob.worker = std::thread(thumbJobWorker, std::ref(g_thumbJob));
    elog::info("thumb: captura %ux%u lida no fim do frame — encode OFF-"
               "thread (o render não espera)");
}

// ---- 0.9.6.5 (GRUPO B): O LAYOUT EXPORTADO + A AUDITORIA --------------------

// o nome do ecrã ATIVO (a ordem é a dos fullscreen primeiro — o gating do
// modalOpen já garante que só UM ecrã desenha; o nome documenta QUAL)
static const char* currentScreenName() {
    const editor::EditorState& st = g_editor;
    if (g_importJob.active.load()) return "import";
    if (st.playMode) return "play";
    if (st.scriptWin.open) return "script";
    if (st.docsScreen.open) return "docs";
    if (st.settingsMenu) return "settings";
    if (st.textWin.open) return "texto";
    if (st.fileBrowser) return "browser";
    if (st.logViewer) return "logs";
    if (st.scenesMenu) return "cenas";
    if (st.applyAsk) return "aplicar";
    if (st.assetMenu != 0) return "seletor";
    if (st.storageDialog) return "storage";
    if (st.importMenu) return "menu_import";
    if (st.fileMenu) return "menu_ficheiro";
    if (st.plusMenu) return "menu_mais";
    if (st.contextMenu) return "menu_contexto";
    if (st.removeDialog) return "remover";
    if (st.textInput) return "entrada_texto";
    if (st.audioMode) return "audio";
    if (st.uiMode) return "ui2d";
    return "editor";
}

// escreve bytes no projeto (o padrão thumb: makeDirs do pai + stream)
static bool layoutWriteFile(const char* rel, const u8* data, size_t n) {
    std::string p(rel);
    const size_t slash = p.rfind('/');
    if (slash != std::string::npos) {
        g_storage->makeDirs(p.substr(0, slash));
    }
    const int hs = g_storage->openWriteStream(rel);
    if (hs <= 0) {
        elog::error("layout: openWriteStream %s falhou", rel);
        return false;
    }
    if (!g_storage->writeStreamChunk(hs, data, n)) {
        elog::error("layout: escrita %s falhou (%zu B)", rel, n);
        g_storage->closeWriteStream(hs);
        return false;
    }
    g_storage->closeWriteStream(hs);
    return true;
}

// o consumidor do pedido: corre no FIM do frame (frame COMPLETO no
// backbuffer, antes do swap). PNG full-res + JSON das entradas; com o
// audit pedido, o validador corre e o relatório vai para o log + projeto.
static void layoutDumpIfPending(f32 w, f32 h) {
    if (!g_layoutExportPending && !g_layoutAuditPending) {
        return;
    }
    if (!g_layoutFrameAudited) {
        // armado A MEIO deste frame (o botão do Settings disparou no draw):
        // o registo atual é do ecrã ANTERIOR — NÃO consumir; o próximo frame
        // desenha já com o audit ligado e é ele que exporta
        return;
    }
    g_layoutExportPending = false;
    const bool audit = g_layoutAuditPending;
    g_layoutAuditPending = false;
    if (!g_projectReady || !g_storage) {
        elog::error("layout: sem projeto/storage — export cancelado");
        return;
    }
    const layout::Record& rec = g_ui.auditRecord();
    if (rec.entries.empty()) {
        elog::error("layout: registo vazio (o audit não correu neste frame)");
        return;
    }
    const u32 iw = static_cast<u32>(w);
    const u32 ih = static_cast<u32>(h);
    if (iw < 16 || ih < 16) {
        elog::error("layout: superfície degenerada %ux%u", iw, ih);
        return;
    }
    // ---- o PNG: o backbuffer INTEIRO (o ecrã como o dono o vê) ----------
    std::vector<u8> rgba(static_cast<size_t>(iw) * ih * 4u);
#ifndef GL_PACK_ALIGNMENT
#define GL_PACK_ALIGNMENT 0x0D05
#endif
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, static_cast<GLint>(iw), static_cast<GLint>(ih),
                 GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    thumb::flipVerticalRgba(rgba.data(), iw, ih);   // GL é bottom-up
    std::vector<u8> rgb(static_cast<size_t>(iw) * ih * 3u);
    for (size_t i = 0; i < static_cast<size_t>(iw) * ih; ++i) {
        rgb[i * 3u + 0u] = rgba[i * 4u + 0u];
        rgb[i * 3u + 1u] = rgba[i * 4u + 1u];
        rgb[i * 3u + 2u] = rgba[i * 4u + 2u];
    }
    const std::vector<u8> png = thumb::encodePngRgb(rgb.data(), iw, ih);
    if (png.empty()) {
        elog::error("layout: encode PNG falhou (%ux%u)", iw, ih);
        return;
    }
    // ---- o JSON: as entradas REAIS do frame ------------------------------
    const std::string json = layout::toJson(rec).dump();
    char pngPath[96], jsonPath[96];
    std::snprintf(pngPath, sizeof(pngPath), "layout/%s.png", rec.screen);
    std::snprintf(jsonPath, sizeof(jsonPath), "layout/%s.json", rec.screen);
    const bool okP = layoutWriteFile(pngPath, png.data(), png.size());
    const bool okJ = layoutWriteFile(jsonPath,
                                     reinterpret_cast<const u8*>(json.data()),
                                     json.size());
    elog::info("layout: export do ecrã \"%s\" — %s (%ux%u, %zu B) + %s "
               "(%zu entradas, %zu B)",
               rec.screen, okP ? pngPath : "PNG FALHOU", iw, ih, png.size(),
               okJ ? jsonPath : "JSON FALHOU", rec.entries.size(), json.size());
    // ---- a auditoria (o validador da casa sobre o ecrã REAL) -------------
    if (audit) {
        const std::vector<layout::Problem> ps = layout::validate(rec);
        const std::string rep = layout::report(rec, ps);
        elog::info("layout: AUDITORIA do ecrã \"%s\": %u ERRO(s), %u aviso(s)",
                   rec.screen,
                   [&]{ u32 n=0; for (auto& p:ps) if (p.sev==layout::Problem::Erro) ++n; return n; }(),
                   [&]{ u32 n=0; for (auto& p:ps) if (p.sev==layout::Problem::Aviso) ++n; return n; }());
        for (const layout::Problem& p : ps) {
            const std::string line = layout::describe(rec, p);
            if (p.sev == layout::Problem::Erro) {
                elog::error("layout: %s", line.c_str());
            } else {
                elog::info("layout: %s", line.c_str());
            }
        }
        char audPath[96];
        std::snprintf(audPath, sizeof(audPath), "layout/auditoria-%s.txt",
                      rec.screen);
        const bool okA = layoutWriteFile(
            audPath, reinterpret_cast<const u8*>(rep.data()), rep.size());
        if (ps.empty()) {
            showToast("auditoria: VERDE (relatório no projeto)");
        } else {
            char t[80];
            u32 erros = 0, avisos = 0;
            for (auto& p : ps) {
                if (p.sev == layout::Problem::Erro) ++erros; else ++avisos;
            }
            std::snprintf(t, sizeof(t), "auditoria: %u erro(s), %u aviso(s)",
                          erros, avisos);
            showToast(t);
        }
        elog::info("layout: relatório %s (%zu B)%s", audPath, rep.size(),
                   okA ? "" : " — ESCRITA FALHOU");
    } else {
        showToast("layout exportado (layout/ do projeto)");
    }
}

// 1.2.28 (R-086 · O BOOT PASSIVO): o TICK VISÍVEL do loop — um fetch_add
// RELAXED num átomico (zero lock, zero alocação). Chamado em TODOS os
// exits do frame() (o modal, o play, o overlay Compose, o caminho
// completo): um frame desenhado é um frame CONTADO — o relógio de stall
// da UI (o fingerprint de frames no EditorClient) lê-o pelo snapshot.
// (O frameEndBookkeeping da 1.2.26 — com o retrato por frame do anel
// EngineLoopDiag sob MUTEX — SAIU do caminho por frame.)
static void frameEndBookkeeping() {
    boottrace::countFrame();
}

void frame() {
    // 0.12-Z F3: A SONDA DO CONTEXTO (o dono: «verificação por frame
    // barata») — se o contexto morreu, a recuperação corre AQUI e o frame
    // segue com o contexto novo (o dono: «detetar, recuperar sozinho e
    // avisar» — o log + o indicador de saúde)
    contextEnsureAlive();
    const f32 w = static_cast<f32>(g_egl.width());
    const f32 h = static_cast<f32>(g_egl.height());
    g_layoutFrameAudited = false;   // GRUPO B: só o auditBegin deste frame acende

    // 0.9.6.18 (HOTFIX D7): junta o job de thumb terminado (o frame NUNCA
    // espera — só colhe o resultado se o worker já acabou)
    thumbJobReap();
    blackboxReap();   // F4-Z2: o join do job da caixa negra

    // 0.9.0 (spec E): o estado do drawer alimenta os rects dos painéis/
    // viewport neste frame (a fonte é o BottomState — persistente)
    g_editor.drawerH = currentDrawerH();

    // 0.8.10 — O PONTO SEGURO DO FRAME (antes de QUALQUER submissão GL):
    //   (1) COVA: liberta os meshes de prim reformados no frame ANTERIOR
    //       (deferred free — os seus comandos já saíram);
    //   (2) FLUSH: sobe os pedidos pendentes (pick/params/load/preset) pelo
    //       caminho ÚNICO gera→valida→upload→self-check→bind.
    // Aqui NADA foi desenhado ainda neste frame — um upload nunca colide
    // com draws em curso, e um glDelete* nunca apanha buffers em voo.
    primGraveDig();
    primFlushPending();
    blockRebind();   // 0.10-M (PASSO 4): os BlockMesh* do frame (meshPath)

    // 0.8.10 — IMPORT JOB: o worker sinalizou done? join + finalize
    // (catálogo/diálogo) AQUI, na thread da UI — nunca no worker.
    if (g_importJob.active.load() && g_importJob.done.load()) {
        importJobFinish();
    }

    // 0.10-M HOTFIX P0 — O TICK DO EXPAND (o MESMO ponto seguro): UM lote
    // por frame fora do caminho quente (a cura (a) do ANR); o overlay
    // mostra o progresso e o cancelamento limpa (o finalize corre na
    // última tick — o MESMO estado final do caminho síncrono de sempre)
    expandJobTick();

    // 0.7.1 — TRANSIÇÃO DE CENA: avança o relógio e faz o SWAP no ponto
    // médio (com o ecrã tapado — doSwitchScene guarda/carrega as cenas)
    if (ui::transitionStep(g_sceneTrans, g_frameDt)) {
        if (g_sceneTransIdx < g_project.scenes.size()) {
            doSwitchScene(g_sceneTransIdx);
        }
        g_sceneTransIdx = 0xFFFFFFFFu;
    }

    // 0.10.7 HOTFIX SELEÇÃO-ÚNICA (cura 2 — o AUDIT DO FRAME): o id
    // pendurado NÃO é seleção. Os jobs de cima (import/expand/transição)
    // podem ter destruído TICs — o handle marcado pode estar MORTO. A
    // auditoria corre AQUI, antes do PRIMEIRO leitor do frame (o gizmo em
    // baixo), e devolve a cena limpa a TODOS (gizmo, deselect, hierarquia,
    // inspector leem O MESMO estado neste frame). Os órfãos do multiSelect
    // saem por compação (o chip «N x» nunca conta fantasmas).
    if (editor::selectionAudit(g_scene, g_editor)) {
        elog::info("seleção: audit do frame limpou id pendurado");
    }

    // F4: TouchControls primeiro (só em modo Play) — os dedos que nasceram
    // nos controlos não vão para a câmara
    // REPARAÇÃO CI (ANIM-IMPORT): a limpeza dos slots INJETADOS corre SÓ
    // na TRANSIÇÃO da rota da bridge (aberta→fechada — o overlay desligou
    // ou o modo saiu de Play/UI a MEIO de um gesto do Compose: o slot
    // injectado ficaria DOWN para sempre porque o handleTouch nunca mais
    // lhe manda o Up; O cancel da 1.2.2 RC limpava TODOS os frames com a
    // rota fechada e MATAVA os hooks de TESTE do InputState — o c33_virtual
    // e o test_core injetam com overlay DESLIGADO em modo editor e viam
    // TODOS os toques cancelados ao início de CADA frame (o replay da
    // FASE 2 ao crash da FASE 18 e o viewport_drag_sem_teleporte eram
    // ISTO). No device a rota fechada em regime PERMANENTE não tem nada
    // injectado (o handleTouch retorna cedo com o overlay desligado) —
    // a limpeza por transição cobre o caso real sem tocar no harness.
    const bool overlayActive = bridge::composeOverlayActive();
    // 1.2.29 — A JANELA DE PLAY, LIDA ANTES DO 1.º LEITOR DO FRAME: o
    // rect publicado pela UI Compose (playWindowRect) com o clamp ao
    // content (o MESMO contrato do buraco do editor: sanidade na bridge,
    // clamp QUEM conhece os insets). ANTES DOS FEEDS porque TODOS os
    // leitores do input de jogo (o claim do teclado, o feed do diálogo,
    // o feed dos TouchControls, o feed do canvas) e TODOS os draws do
    // Play usam o MESMO espaço — o LOCAL da janela; SEM publicação (a UI
    // C++ clássica, o harness sem o comando, a bridge velha) o
    // g_playWindow.valid fica FALSE e TODO o Play segue no ecrã inteiro
    // de sempre BYTE A BYTE — a coexistência, nunca a rutura.
    if (g_editor.playMode) {
        f32 pw[4];
        if (bridge::composePlayWindowRect(pw) &&
            playwin::clampToContent(pw[0], pw[1], pw[2], pw[3],
                                    static_cast<f32>(w),
                                    static_cast<f32>(h), pw)) {
            if (!g_playWindow.valid ||
                g_playWindow.x != pw[0] || g_playWindow.y != pw[1] ||
                g_playWindow.w != pw[2] || g_playWindow.h != pw[3]) {
                g_playWindow.x = pw[0]; g_playWindow.y = pw[1];
                g_playWindow.w = pw[2]; g_playWindow.h = pw[3];
                g_playWindow.valid = true;
                elog::info("playWindow USADA %.0fx%.0f em (%.0f,%.0f) px",
                           (double)pw[2], (double)pw[3],
                           (double)pw[0], (double)pw[1]);
                // o PALCO da UI de jogo mudou (o uiTree do snapshot resolve
                // pelo uiStage = a janela): o snapshot do frame seguinte
                // tem de nascer FRESCO — sem isto a UI lia os rects do
                // palco VELHO (a janela monta 1-2 frames depois do comando
                // e o Canoa/Canva via âncoras desatualizadas)
                bridge::markSnapshotDirty();
            }
        } else {
            if (g_playWindow.valid) {
                elog::info("playWindow FECHADA (sem publicação — o Play "
                           "segue no ecrã inteiro)");
                bridge::markSnapshotDirty();   // idem: o palco voltou ao ecrã
            }
            g_playWindow.valid = false;
        }
    }
    // 1.2.29 — o espaço do input/draw de jogo: em janela é o LOCAL DELA
    // (os feeds e o draw do Play consomem ESTES valores — a fonte única
    // do espaço); sem janela é o ecrã útil de sempre
    const bool playWinOn =
        g_editor.playMode && g_playWindow.valid &&
        g_playWindow.w > 1.0f && g_playWindow.h > 1.0f;
    const f32 playUiW = playWinOn ? g_playWindow.w : w;
    const f32 playUiH = playWinOn ? g_playWindow.h : h;
    const bool bridgeRouteOpen =
        overlayActive && (g_editor.playMode || g_editor.uiMode);
    static bool s_bridgeRouteWasOpen = bridgeRouteOpen;   // a 1.ª observação
    if (s_bridgeRouteWasOpen && !bridgeRouteOpen) {
        for (u32 slot = 0; slot < kMaxPointerSlots; ++slot) {
            if (g_input.isInjected(slot)) g_input.injectCancel(slot);
        }
    }
    s_bridgeRouteWasOpen = bridgeRouteOpen;
    bool tcDrawn = false;
    TouchControls* tcDraw = nullptr;
    // F4.2: área útil — 1.2.29: em janela é o LOCAL DELA (o feed e o draw
    // partilham o MESMO espaço; o toque chega convertido pelo handleTouch)
    const f32 tcW = playWinOn ? g_playWindow.w
                              : w - g_ui.safeLeft() - g_ui.safeRight();
    const f32 tcH = playWinOn ? g_playWindow.h
                              : h - g_ui.safeTop() - g_ui.safeBottom();
    // 1.2.7 (ADR-005 P1): o TECLADO in-app do InputText focado reclama os
    // seus dedos ANTES de todos (o press que nasce DENTRO do diálogo é do
    // teclado; o joystick segue LIVRE fora dele — o critério do ADR-005)
    u32 kbClaimed = 0;
    if (g_editor.playMode && g_editor.textInput &&
        g_editor.textPurpose == 19 && g_playInputTic.valid()) {
        kbClaimed = ui::playKbClaimedSlots(g_input, playUiW, playUiH,
                                           g_ui.safeArea());
    }
    // 1.2.12 (ADR-008 · FASE 5): o PAINEL DE DIÁLOGO reclama os dedos que
    // NASCEM dentro dele ANTES de todos (o critério do ADR — o joystick
    // segue LIVRE fora do painel; o MESMO protocolo do teclado do InputText)
    u32 dlgClaimed = 0;
    if (g_editor.playMode && g_dlg.valid()) {
        std::string dlgErr;
        dlgClaimed = dlg::feed(g_scene, g_dlg, g_input, makeDlgHost(),
                               playUiW, playUiH, g_ui.safeArea(), dlgErr);
        if (!dlgErr.empty()) {
            elog::warn("dlg: %s", dlgErr.c_str());
        }
    }
    u32 claimed =
        feedTouchControls(tcW, tcH, tcDrawn, &tcDraw, kbClaimed | dlgClaimed);

    // 0.7.0: UI criável em PLAY — hit-test por cima dos controlos (press
    // armado; o slot reclamado não vai à câmara); o DRAW acontece no bloco
    // do play (depois da play bar, antes dos TouchControls)
    u32 canvasClaimed = 0;
    if (g_editor.playMode) {
        canvasClaimed = feedCanvasPlay(playUiW, playUiH,
                                       kbClaimed | dlgClaimed);
    } else {
        g_playUi.armed = false;
    }

    // 0.6.9: gizmos — vp/base da câmara ANTES do orbit (o hit-test precisa
    // delas para reclamar o slot que apanha o gizmo). Só em EDITOR com TIC
    // selecionado que tenha Transform3D; o drag escreve no componente via
    // âncoras (feedGizmo) e o slot reclamado NÃO orbita.
    // 0.7.0: também NÃO em modo UI (o viewport central é o editor 2D — os
    // gizmos são 3D; o orbit também fica desligado no modo UI)
    // 0.9.6 (G1-3): e NÃO com overlay aberto — o DRAW já era gated pelo
    // modalOpen desde 0.7.5 mas o INPUT não: com o Settings/Docs/editor
    // abertos, tocar onde o gizmo ESTARIA arrastava o TIC por trás (a
    // "cena mexe-se por trás" do relatório do dono). Input alinhado com
    // o draw — a regra da casa: não desenhado = não interativo.
    // GRUPO D (0.9.6.7): o viewRect (hierarquia|viewport|inspector com as
    // larguras dos DIVISORES) vive AQUI — o gizmo, o orbit, o tap-de-
    // seleção, o scissor e o draw TODOS consomem o MESMO rect; a câmara
    // do editor projeta com o ASPECTO DO RECT (não o ecrã todo — antes o
    // scissor CORTAVA uma faixa central de um ecrã largo: o dono via só
    // ~22% do FOV horizontal no device)
    const bool tlVisible = timeline::visible(g_editor.playMode, g_editor.uiMode,
                                              g_scene, g_editor.selected);
    // 0.9.0: a timeline vive no DRAWER (aba Animação) — o viewport central
    // encolhe pelo drawer (currentDrawerH), não pela strip antiga
    // GRUPO D: larguras de ESTADO (divisores) — o orbit acompanha os painéis
    // PASSO 2 (0.9.6.15): o inspector no TRILHO (sem seleção) devolve a
    // área ao viewport — a MESMA pergunta que o draw (inspectorCollapsed).
    // SÓ no editor 3D: o modo UI tem o contrato próprio (paridade WYSIWYG
    // play/edit — o painel de UI mantém a largura em ambos)
    const bool inspRight =
        g_editor.showInspector &&
        !(g_editor.uiMode || editor::inspectorCollapsed(g_editor));
    // ILLUSION 1.0.0 (STAGE 1) — OVERLAY COMPOSE: com a UI reconstruída
    // ativa (bridge setOverlay), os painéis C++ não existem neste frame e o
    // viewport ganha o CONTENT-RECT inteiro (o MESMO efeito de área do modo
    // Play, sem tocar no playMode — a coexistência do ROADMAP §5-3). Os
    // toques da zona chegam pela bridge (mesmo InputState, mesmo gizmo).
    const bool composeOn =
        overlayActive && !g_editor.playMode && !g_editor.uiMode;
    // 1.2.0 — O RECT PUBLICADO PELA UI COMPOSE (o modelo de medida
    // AUTORITÁTIVO da Stage 1.2): a UI sabe onde está o BURACO do viewport
    // (hierarquia|viewport|inspector com as pegas DELA) e publica o rect em
    // px da SUPERFÍCIE pela bridge; a engine recorta o pass 3D, o aspect da
    // câmara, o gizmo, o orbit e o tap-pick por ESTE rect (TODOS consomem
    // o viewRect — a fonte única de sempre). A 1.1.0 desenhava o 3D no
    // rect LEGADO do editor C++ (a barra de 40dp + a tab de 32dp que já NÃO
    // existem na UI nova): o dono via a cena RECORTADA atrás dos painéis,
    // com o aspect do ecrã INTEIRO num buraco de 216dp e uma faixa preta
    // de 10dp por cima da status bar — a regressão de landscape. O fallback
    // (rect inválido/ausente — UI 1.1.0 ou bridge sem o comando) mantém o
    // panelsRect de sempre: a coexistição, nunca a rutura.
    UiRect viewRect;
    bool composeRectUsed = false;
    if (composeOn) {
        f32 vr[4];
        if (bridge::composeViewportRect(vr) &&
            bridge::clampViewportToContent(vr[0], vr[1], vr[2], vr[3],
                                           static_cast<f32>(w),
                                           static_cast<f32>(h), vr)) {
            viewRect = {vr[0], vr[1], vr[2], vr[3]};
            composeRectUsed = true;
        } else {
            viewRect = safe::panelsRect(w, h, g_ui.safeArea(), 0.0f);
        }
    } else {
        viewRect = editor::centerRect(
            w, h, g_ui.safeArea(), currentDrawerH(), inspRight,
            g_editor.hierW, g_editor.inspW,
            !g_editor.uiMode && editor::inspectorCollapsed(g_editor));
    }
    // 1.2.29 — o ASPECT DO PLAY EM JANELA: a câmara de jogo projeta com
    // a proporção da JANELA (não a do ecrã) quando ela existe; a UI de
    // jogo desenha pelo MESMO rect (o ScopedScreen lá em baixo) — a
    // janela é o ecrã do jogo, a regra do GRUPO D aplicada ao Play.
    // (o g_playWindow em si é lido LÁ EM CIMA, antes dos feeds — o
    // espaço do input e o do draw têm de ser O MESMO no frame)
    const f32 playWinAspect =
        (g_editor.playMode && g_playWindow.valid &&
         g_playWindow.w > 1.0f && g_playWindow.h > 1.0f)
            ? g_playWindow.w / g_playWindow.h
            : 0.0f;
    // 1.2.1 — A PROVA DO RECT USADO (a cadeia de medida da instrumentação:
    // o «viewport-enviado» no Compose + o «bridge: viewport Compose» da
    // bridge dizem o que CHEGou; AQUI fica o que a engine REALMENTE usa
    // DEPOIS do clamp ao content — só na MUDANÇA, nunca por frame (a
    // mesma cláusula do log da bridge). Com o overlay Compose ativo, este
    // rect tem de COINCIDIR com o buraco publicado; o fallback de sempre
    // também fica visível no log).
    const char* rectSource =
        composeRectUsed ? ", compose" : composeOn ? ", compose fallback" : ", classic";
    {
        static f32 lastUsed[4] = {-1e9f, -1e9f, -1e9f, -1e9f};
        static const char* lastSource = nullptr;
        if (viewRect.x != lastUsed[0] || viewRect.y != lastUsed[1] ||
            viewRect.w != lastUsed[2] || viewRect.h != lastUsed[3] ||
            rectSource != lastSource) {
            lastUsed[0] = viewRect.x; lastUsed[1] = viewRect.y;
            lastUsed[2] = viewRect.w; lastUsed[3] = viewRect.h;
            lastSource = rectSource;
            try {
                elog::info("viewport USADO %.0fx%.0f em (%.0f,%.0f) px "
                           "[content %.0fx%.0f%s]",
                           (double)viewRect.w, (double)viewRect.h,
                           (double)viewRect.x, (double)viewRect.y,
                           (double)w, (double)h,
                           rectSource);
            } catch (...) {
                // O log de diagnóstico não pode interromper o frame.
            }
        }
    }
    // Report what arrived at handleTouch, BEFORE coalescing/replaying it.
    // Use the exact half-open rect this frame's viewport hit-tests use.
    const double touchLogTime = nowSeconds();
    constexpr const char* kActionNames[] = {"down", "move", "up", "cancel"};
    for (u32 slot = 0; slot < kMaxPointerSlots; ++slot) {
        for (u32 action = 0; action < 4; ++action) {
            auto& sample = g_receivedViewportTouch[slot][action];
            if (!sample.pending) continue;
            sample.pending = false;
            if (sample.lastLog >= 0.0 && touchLogTime - sample.lastLog < 0.25) continue;
            sample.lastLog = touchLogTime;
            const bool inside = sample.x >= viewRect.x && sample.y >= viewRect.y &&
                sample.x < viewRect.x + viewRect.w && sample.y < viewRect.y + viewRect.h;
            try {
                elog::info("viewport handleTouch %s slot=%u surfacePx=(%.1f,%.1f) "
                           "inside=%s viewRect=(%.1f,%.1f %.1fx%.1f)%s",
                           kActionNames[action], slot, (double)sample.x,
                           (double)sample.y, inside ? "yes" : "no",
                           (double)viewRect.x, (double)viewRect.y,
                           (double)viewRect.w, (double)viewRect.h, rectSource);
            } catch (...) {
                // Best effort: diagnostic failure cannot interrupt input.
            }
        }
    }
    static bool previousComposeOn = false;
    if (previousComposeOn != composeOn) {
        previousComposeOn = composeOn;
        g_editor.deselectArm = false;
        g_orbit = editor::OrbitState{};
    }
    if (composeOn) g_viewportTouches.advanceFrame();
    else g_viewportTouches.reset();
    const InputState& viewportInput = composeOn ? g_viewportTouches.input() : g_input;
    (void)tlVisible;
    u32 gizmoClaimed = 0;
    Tic* gizmoTic = g_scene.get(g_editor.selected);
    Transform3D* gizmoTr =
        (gizmoTic && gizmoTic->active) ? gizmoTic->getComponent<Transform3D>()
                                        : nullptr;
    // fase/terreno T2 — O ESCULPIR AGORA: com a ferramenta ligada e o
    // terreno selecionado, o gizmo CEDE o dedo à escultura (quem quer MOVER
    // o terreno desliga a ferramenta na toolbar)
    Tic* sculptTic = sculptActiveTic();
    const bool sculptOn = sculptTic != nullptr;
    if (sculptOn) {
        gizmoTr = nullptr;   // o gizmo nem aparece — o dedo é do pincel
    }
    // a pincelada ÓRFÃ morre aqui (desligou a ferramenta/entrou em Play/
    // trocou a seleção a meio do gesto): SEM push de undo (o gesto morreu)
    if (!sculptOn && (g_sculptFeed.armed || g_sculptFeed.stroking)) {
        g_sculptFeed.reset();
    }
    // o feed da escultura (a máquina pura do ui/TerrainSculpt.h — os MESMOS
    // toques do gizmo/orbit; o UI reclamado no slot 0 manda a máquina calar)
    u32 sculptClaimed = 0;
    if (sculptOn && !(claimed & 1u)) {
        TerrainComp* sculptTc = sculptTic->getComponent<TerrainComp>();
        Transform3D* sculptTr = sculptTic->getComponent<Transform3D>();
        sculptClaimed = terrain::sculptFeed(
            g_sculptFeed, g_sculptParams, *sculptTc, *sculptTr, *sculptTic,
            g_camera, viewRect, viewportInput, g_sculptUndo);
    } else if (g_sculptFeed.armed || g_sculptFeed.stroking) {
        g_sculptFeed.reset();   // o UI tomou o dedo — o gesto morre limpo
    }
    if (gizmo::visible(g_editor.playMode || g_editor.uiMode, gizmoTr != nullptr) &&
        g_gizmoMode.mode != editor::toolbar::kGizmoModeSelect &&
        !editor::anyOverlayOpen(g_editor)) {
        // GRUPO D: o aspect DO RECT (a janela é o ecrã da câmara)
        const Mat4 gview = g_camera.view();
        const Mat4 gproj = g_camera.proj(viewRect.w / viewRect.h);
        const Mat4 gvp = Mat4::mul(gproj, gview);
        const gizmo::ViewBasis gbasis =
            gizmo::viewBasis(g_camera, viewRect.w / viewRect.h);
        // 0.12-V — A GEOMETRIA ÚNICA: origem no MUNDO + comprimento pela
        // fórmula do dono (o MESMO par que o draw de baixo consome — o
        // hit-test nunca diverge do desenho)
        f32 gizmoLen = 0.0f;
        const Vec3 gizmoPos = gizmoAnchor(*gizmoTr, gbasis.tanHalfFov,
                                          gizmoLen);
        // sincroniza o modo/snap da toolbar com o estado do gizmo
        g_gizmo.mode = static_cast<gizmo::Mode>(g_gizmoMode.mode);
        g_gizmo.snap = g_gizmoMode.snap;
        gizmoClaimed = feedGizmo(gvp, gizmoPos, gizmoLen, viewRect, gbasis,
                                 viewportInput);
    } else {
        g_gizmo.active = gizmo::Axis::None;
        g_gizmo.hovered = gizmo::Axis::None;
    }

    // 0.12-X: alimenta o OLHAR (camdrag) — a soma do delta dos dedos NÃO
    // reclamados (controlos/canvas/gizmo), SÓ em Play. O tick da V.ONI
    // consome pelo Host::lookDelta no passo fixo seguinte (o padrão do
    // g_physics.frame.fwd); o consumo zera o acumulador. O dedo nasce com
    // a máscara do press: se nasceu reclamado, NUNCA é olhar (a regra F3).
    // 1.3.3 (a linha TPS — AUDITORIA-TPS §3): o CONTROLO DE OLHAR do
    // TouchControls decide QUE dedo é olhar — lookMode 0 = LIVRE (o de
    // sempre, byte a byte: qualquer dedo não reclamado); 1 = a ZONA
    // dedicada; 2 = o joystick direito (o press só é olhar dentro do
    // círculo; o delta escala pelo lookSens — o LIVRE fica CRU ×1).
    if (g_editor.playMode) {
        const u32 uiClaimed = claimed | gizmoClaimed | canvasClaimed;
        for (u32 s = 0; s < kMaxPointerSlots; ++s) {
            if (g_input.released(s)) {
                if (tcDraw) {
                    tcDraw->lookEnd(s);   // o dedo de olhar desarma
                }
                g_lookTrack[s] = LookTrack{};
                continue;
            }
            if (g_input.pressed(s)) {
                f32 x, y;
                g_input.pos(s, x, y);
                g_lookTrack[s].down = true;
                g_lookTrack[s].claimed = (uiClaimed & (1u << s)) != 0;
                if (!g_lookTrack[s].claimed && tcDraw &&
                    !tcDraw->lookPress(s, x - g_ui.safeLeft(),
                                       y - g_ui.safeTop(), tcW, tcH)) {
                    g_lookTrack[s].claimed = true;   // fora da zona ≠ olhar
                }
                g_lookTrack[s].x = x;
                g_lookTrack[s].y = y;
                continue;   // o press não gera delta (a âncora do gesto)
            }
            if (g_input.down(s) && g_lookTrack[s].down &&
                !g_lookTrack[s].claimed) {
                f32 x, y;
                g_input.pos(s, x, y);
                f32 lookK = 1.0f;
                if (tcDraw) {
                    tcDraw->lookMove(s, x - g_ui.safeLeft(),
                                     y - g_ui.safeTop());
                    lookK = tcDraw->lookDeltaScale();   // 1 = CRU (LIVRE)
                }
                g_lookDx += (x - g_lookTrack[s].x) * lookK;
                g_lookDy += (y - g_lookTrack[s].y) * lookK;
                g_lookTrack[s].x = x;
                g_lookTrack[s].y = y;
            }
        }
    } else {
        for (u32 s = 0; s < kMaxPointerSlots; ++s) {
            g_lookTrack[s] = LookTrack{};   // fora do Play o rasto limpa
        }
        g_lookDx = 0.0f;   // e o acumulador idem — o olhar é SÓ de Play
        g_lookDy = 0.0f;
        // 1.3.4: o HUD de jogo idem — a cruz/marcador são de Play (a
        // higiene do olhar: nada sangra para o editor)
        g_playCrosshair = false;
        g_playHitMarker = 0.0f;
    }

    // input do frame anterior → câmara (só gestos nascidos no viewport
    // central da SAFE-AREA — gestos atrás da nav bar não orbitam, F4.2)
    // 0.6.8: orbit DESATIVADO em play (guard playMode dentro — 1 dedo =
    // controlos); lógica extraída p/ editor:: (afervel no CI)
    // 0.6.9: claimed | gizmoClaimed — drag em gizmo NÃO orbita
    // 0.7.0: orbit também DESATIVADO em modo UI (o viewport central é o
    // editor 2D da UI — arrastar elementos não pode orbitar por baixo)
    // 0.12-Y (3.Y-A): g_editor.panMode — a MÃOZINHA (1 dedo = pan em vez
    // de orbit; o pan de 2 dedos é LIVRE e vive dentro do updateCameraOrbit)
    editor::updateCameraOrbit(
        g_camera, g_orbit, viewportInput, viewRect,
        claimed | gizmoClaimed | sculptClaimed | canvasClaimed,
        g_editor.playMode || g_editor.uiMode || g_editor.audioMode ||
            // 0.9.6 (G1-3): overlay aberto = o toque pertence AO overlay —
            // o orbit da câmara por trás morria AQUI (a cena mexia-se por
            // trás do Settings/Docs/editor; o draw do chrome já era gated
            // pelo anyOverlayOpen, o input não)
            editor::anyOverlayOpen(g_editor),
        g_editor.panMode);

    // 0.7.0 — DESSELECCIONAR: tap parado no vazio do viewport 3D limpa a
    // seleção (só em editor 3D; o modo UI desseleciona o ELEMENTO no
    // drawUiViewport, e a Hierarchy trata do seu vazio)
    // 0.7.7 — o MESMO tap pode ter acertado numa câmara: nesse caso
    // SELECIONA o TIC dela. 0.7.10 — PRIORIDADE DE OBJETOS + hit-test
    // RESTRITO: o picker testa primeiro os TICs SELECIONÁVEIS (meshes,
    // centro projetado a 44 px) e SÓ DEPOIS a câmara (CORPO/LENTE apenas
    // — tocar no cone vazio não seleciona nem bloqueia o orbit).
    // 0.8.12 — FIX DA PERDA DE SELEÇÃO DO C33: o deselect NÃO corre com
    // overlays abertos nem no workspace de ÁUDIO. O overlay dos pickers é
    // CENTRADO no viewport — o tap na LINHA do picker ou no backdrop caía
    // DENTRO do viewRect, o deselect armava no press e LIMPAVA a seleção no
    // release DO MESMO FRAME do pick (antes do dispatch, que via seleção
    // morta e logava "ERRO(sem TIC com mesh selecionado)" com de="-" — a
    // evidência exata dos logs 0.8.5/0.8.7/0.8.9/0.8.10). Os botões da UI
    // não reclamam o slot de input externo — o guard é AQUI, no chamador.
    // FASE 9 (G1-6): a seleção ANTES do tap (viewportTapClearsSelection
    // limpa DENTRO — o log do motivo precisa do valor de antes)
    const Handle selAntesTap = g_editor.selected;
    if (!g_editor.playMode && !g_editor.uiMode && !g_editor.audioMode &&
        !editor::anyOverlayOpen(g_editor)) {
        if (editor::viewportTapClearsSelection(
                g_editor, viewportInput, viewRect,
                claimed | gizmoClaimed | sculptClaimed)) {
            // GRUPO D: o tap-de-seleção projeta com o ASPECTO DO RECT e o
            // pick corre RETO-LOCAL (consistente com o render/draw do 3D)
            const Mat4 tapVp =
                Mat4::mul(g_camera.proj(viewRect.w / viewRect.h),
                          g_camera.view());
            f32 px = 0.0f, py = 0.0f;
            viewportInput.pos(0, px, py);
            const Handle hc = camgizmo::pickSceneTic(
                g_scene, tapVp, viewRect.w, viewRect.h, px - viewRect.x,
                py - viewRect.y);
            if (hc.valid()) {
                if (hc != selAntesTap) {
                    const Tic* nt = g_scene.get(hc);
                    elog::info("seleção: TIC '%s' (toque no viewport)",
                               nt ? nt->name.c_str() : "?");
                }
                editor::selectTic(g_editor, hc);
            } else {
                // FASE 9 (G1-6): CADA mudança de seleção LOGA o motivo
                // (selAntesTap: o handle JÁ foi limpo lá dentro)
                if (selAntesTap.valid()) {
                    const Tic* velho = g_scene.get(selAntesTap);
                    elog::info("seleção limpa: toque no vazio do viewport "
                               "(era '%s')",
                               velho ? velho->name.c_str() : "ID órfão");
                }
                editor::clearSelection(g_editor);
                // 0.12-Z2 F2 (o pedido do dono): o DUPLO TOQUE no vazio
                // repõe a câmara (2 toques <350ms e <32dp de distância —
                // o mesmo gesto do sistema; o botão ⌖ da barra é o outro
                // caminho; a reposição automática é a cameraEnsureSane)
                const double nowTap = nowSeconds();
                const f32 dx = px - s_lastEmptyTapX;
                const f32 dy = py - s_lastEmptyTapY;
                if (s_lastEmptyTapT > 0.0 &&
                    (nowTap - s_lastEmptyTapT) < 0.35 &&
                    (dx * dx + dy * dy) <
                        theme::dp(32.0f) * theme::dp(32.0f)) {
                    cameraResetToDefault("o duplo toque no vazio");
                    s_lastEmptyTapT = 0.0;
                } else {
                    s_lastEmptyTapT = nowTap;
                    s_lastEmptyTapX = px;
                    s_lastEmptyTapY = py;
                }
            }
        }
    }

    // F4: base de movimento do input = câmara (stick-cima afasta da câmara).
    // 0.7.7: em PLAY com câmara de jogo ATIVA, a base vem da POSE DELA (o
    // jogador move-se em relação ao que VÊ); sem câmara ativa, a orbit.
    Tic* gameCamTic =
        g_editor.playMode ? findActiveCameraTic(g_scene) : nullptr;
    Transform3D* gameCamTr =
        gameCamTic ? gameCamTic->getComponent<Transform3D>() : nullptr;
    CameraComp* gameCamComp =
        gameCamTic ? gameCamTic->getComponent<CameraComp>() : nullptr;
    if (gameCamTr && gameCamComp) {
        Vec3 fwd = camgizmo::gameForward(*gameCamTr);
        Vec3 right = gameCamTr->rot.rotate(Vec3{1.0f, 0.0f, 0.0f});
        fwd.y = 0.0f;
        right.y = 0.0f;
        fwd = normalized(fwd);
        right = normalized(right);
        if (length(fwd) > 0.5f) {
            g_physics.frame.fwd = fwd;
            g_physics.frame.right = right;
        } else {
            // câmara a olhar para a vertical: fallback da orbit
            const f32 sy = std::sin(g_camera.yaw);
            const f32 cy = std::cos(g_camera.yaw);
            g_physics.frame.fwd = Vec3{-sy, 0.0f, -cy};
            g_physics.frame.right = Vec3{cy, 0.0f, -sy};
        }
    } else {
        const f32 sy = std::sin(g_camera.yaw);
        const f32 cy = std::cos(g_camera.yaw);
        g_physics.frame.fwd = Vec3{-sy, 0.0f, -cy};
        g_physics.frame.right = Vec3{cy, 0.0f, -sy};
    }
    g_physics.enabled = g_editor.playMode;   // física só avança em modo Play
    g_animSystem.enabled = g_editor.playMode;  // 0.8.0: animação idem (F7)
    // 0.8.11 — o coração de áudio por frame: temporizador da gravação,
    // preview do workspace (fim natural do clip), preview do INSPECTOR
    // (o flag do AudioPlayer → misturador) e o listener posicional
    audioRecTick();
    audioPreviewTick();
    if (Tic* selTic = g_scene.get(g_editor.selected)) {
        audioPreviewTick(*selTic);
    }
    audioUpdateListener();   // posicional segue a câmara/TICs vivos

    // ---- pass 3D: clear color+depth, TICs com MeshRenderer + grid com fade
    // 0.7.7 — CÂMARA DE JOGO: em Play a cena renderiza pela câmara ATIVA
    // (pose do Transform3D + parâmetros do CameraComp); sem câmara ativa o
    // fallback é a orbit de edição. O EDITOR mantém a orbit SEMPRE (o
    // frustum é que é o gizmo — nunca o render).
    // 0.8.9 (ESPAÇO SEM TETOS): near/far DINÂMICOS por frame, derivados do
    // ZOOM e do AABB da CENA (distância ao ponto mais longe + folga) — o far
    // CONTÉM sempre a cena (objetos gigantes/longe nunca mais clipam) e o
    // near segue o zoom (rácio saudável a qualquer escala). Recalculado por
    // frame = cobre edição E load por construção.
    Mat4 view;
    Mat4 proj;
    Vec3 camEye;
    f32  camFocus;
    Vec3 sceneMn, sceneMx;
    f32  sceneRadius = 0.0f;
    camerautil::sceneAABB(g_scene, sceneMn, sceneMx, sceneRadius);
    if (gameCamTr && gameCamComp) {
        // Play: far efetivo = max(farZ do dono, olho→mais-longe+10) — o
        // slider do dono é PISO, nunca teto; near com defesa de rácio
        // (≤ 100 000:1 contra z-fighting a distâncias enormes)
        CameraComp playCam = *gameCamComp;
        playCam.farZ = camerautil::playFar(
            *gameCamComp,
            camerautil::aabbFarthestDist(gameCamTr->pos, sceneMn, sceneMx));
        playCam.nearZ = camerautil::playNear(*gameCamComp, playCam.farZ);
        view = camgizmo::gameView(*gameCamTr);
        // 1.2.29 — em JANELA o aspect é o DELA (a proporção das Definições
        // do Projecto é a RAZÃO do pedido do dono — o ecrã inteiro só
        // quando não há janela publicada)
        proj = camgizmo::gameProj(
            playCam, playWinAspect > 0.0f ? playWinAspect : w / h);
        camEye = gameCamTr->pos;
        camFocus = length(gameCamTr->pos);   // fade do grid: dist. ao centro
    } else {
        f32 clipNear = Camera::kDefaultNear, clipFar = Camera::kDefaultFar;
        camerautil::editorClips(
            g_camera.dist, camerautil::sceneFarthest(sceneMn, sceneMx),
            clipNear, clipFar);
        g_camera.setClips(clipNear, clipFar);
        view = g_camera.view();
        // GRUPO D: o EDITOR projeta com o ASPECTO DO RECT da viewport (a
        // janela é o ecrã da câmara — antes era o aspect do ECRÃ TODO e o
        // scissor CORTAVA a faixa central: o dono via ~22% do FOV
        // horizontal no device de 800dp; o harness largo disfarçava)
        // 1.2.29 — o fallback do orbit em PLAY (sem câmara de jogo)
        // acompanha a JANELA quando ela existe (a mesma regra da câmara
        // de jogo em cima)
        proj = g_camera.proj(
            playWinAspect > 0.0f ? playWinAspect : viewRect.w / viewRect.h);
        camEye = g_camera.eye();
        camFocus = g_camera.dist;
    }
    g_renderer.beginFrame();
    const Mat4 vp = Mat4::mul(proj, view);
    // 0.11-T (FASE 3.5a): os planos do VP deste frame para o SKINNED CULL
    // (a MESMA extração do render por blocos) — o AnimationSystem consome
    // -os no frame seguinte (o vp nasce DEPOIS dos systems; o inchamento
    // conservativo do AABB cobre a diferença de 1 frame)
    BlockMesh::frustumPlanes(vp, g_skinFrustum);
    g_skinFrustumValid = true;
    g_animSystem.frustum = g_skinFrustum;
    g_animSystem.frustumValid = true;
    // 0.9.6.1 (G1-3) — O RENDER 3D NÃO SANGRA: no EDITOR o pass 3D (malhas
    // + grid) fica confinado ao retângulo da viewport por SCISSOR — o dono
    // via as linhas azuis do grid POR BAIXO da barra de FPS e na faixa dos
    // botões do sistema (o grid desenhava na superfície TODA). Em Play o
    // render continua FULL-SCREEN (o jogo é dele — com a safe-area da UI).
    // GRUPO D: além do scissor, o VIEWPORT GL passa a ser o RECT — o NDC
    // do 3D mapeia DENTRO da janela (com o aspect do rect, nada fica
    // cortado: a câmara vê a janela INTEIRA com o FOV dela); o beginUiPass
    // repõe o viewport CHEIO para a UI (a fronteira 0.7.8)
    bool scissor3d = false;
    // Keep the projection, interaction and final compositor at the original
    // viewport size. Only the scene pass changes its rendering resolution.
    auto& renderSample = g_viewportRenderMeter.frame;
    renderSample = {};
    if (!composeRectUsed || g_viewportRenderMode == 100) g_viewportFbo.release();
    int renderX = 0, renderY = 0;
    if (!g_editor.playMode) {
        const UiRect& vp3d = viewRect;   // a fonte ÚNICA (gizmo/orbit/tap idem)
        if (vp3d.w > 1.0f && vp3d.h > 1.0f) {
            // 0.12-A (A-3): no modo UI o painel direito vive DENTRO do
            // viewRect (o inspRight é falso em UI) — o SCISSOR reserva a
            // largura dele (a grelha deixa de vazar por trás do vidro do
            // Inspector; o pin grelha_nao_vaza aferra). O glViewport fica
            // no viewRect — só o scissor corta.
            const bool uiPanelRight =
                g_editor.selElement >= 0 || g_editor.selJoystick ||
                g_editor.showInspector;
            const UiRect sc3d = safe::scissor3dRect(
                viewRect, g_editor.uiMode, uiPanelRight, w, h,
                g_ui.safeArea(), currentDrawerH(), g_editor.hierW,
                g_editor.inspW);
            renderX = static_cast<i32>(vp3d.x);
            renderY = static_cast<i32>(h - vp3d.y - vp3d.h);
            const scene_scale::Size viewport{static_cast<i32>(vp3d.w),
                                             static_cast<i32>(vp3d.h)};
            if (composeRectUsed) {
                renderSample = {g_viewportRenderMode, viewport, viewport};
                if (g_viewportRenderMode != 100) {
                    const auto target = g_viewportFbo.plan(viewport, g_viewportRenderMode);
                    renderSample.limited = target.limited;
                    if (g_viewportFbo.begin(target.size)) {
                        renderSample.rendered = target.size;
                        renderSample.offscreen = true;
                    } else {
                        renderSample.fallback = true;
                    }
                }
            }
            if (!renderSample.offscreen) {
                glViewport(renderX, renderY, viewport.width, viewport.height);
                glEnable(GL_SCISSOR_TEST);
                glScissor(static_cast<i32>(sc3d.x),
                          static_cast<i32>(h - sc3d.y - sc3d.h),
                          static_cast<i32>(sc3d.w), static_cast<i32>(sc3d.h));
                scissor3d = true;
            }
            // 0.9.6.12 (GRUPO J3 · R-024) — O LOG DE DIAGNÓSTICO DO RECT: a
            // spec J3 pede «JNI: viewport set to (x, y, w, h)» — a
            // arquitetura REAL não tem esse salto JNI (o glViewport vive no
            // MESMO frame que calcula o rect; não há views Java a
            // redimensionar), e o log equivalente da casa é ESTE: quando o
            // retângulo visível MUDA (painel de baixo abre/fecha, divisores,
            // rotação), a linha aparece com os QUATRO números + o aspect —
            // se NÃO aparecer numa mudança de painéis, o evento não está a
            // chegar ao render. Loga SÓ na mudança (nunca por frame).
            {
                static UiRect s_prevVp{0.0f, 0.0f, 0.0f, 0.0f};
                static bool s_prevValid = false;
                const bool changed =
                    !s_prevValid ||
                    std::fabs(s_prevVp.x - vp3d.x) > 0.5f ||
                    std::fabs(s_prevVp.y - vp3d.y) > 0.5f ||
                    std::fabs(s_prevVp.w - vp3d.w) > 0.5f ||
                    std::fabs(s_prevVp.h - vp3d.h) > 0.5f;
                // F4-Z2 (o spam do arrasto): durante o arrasto do
                // separador o rect muda de fato A CADA FRAME (o snap de
                // 8dp nunca para ≥0,5px seguidos) — o detetor «só na
                // mudança» disparava por frame. Durante st.divDragActive
                // o log CALA; ao largar, o rect final difere do prev e
                // UMA linha única sai com o resultado do arrasto.
                if (changed && !g_editor.divDragActive) {
                    elog::info(
                        "vp3d: viewport set to (%.0f, %.0f, %.0f x %.0f) — "
                        "aspect %.3f",
                        (double)vp3d.x, (double)vp3d.y, (double)vp3d.w,
                        (double)vp3d.h, (double)(vp3d.w / vp3d.h));
                    s_prevVp = vp3d;
                    s_prevValid = true;
                }
                // F4-Z2 (o contrato do vidro — Renderer.h:67): a ÓRBITA e
                // o RECT mudam o que está atrás dos painéis de vidro —
                // invalida. (a cena não tem contador de versão — a lacuna
                // fica documentada no relatório; o consumidor captureGlass
                // está dormente desde o D-2: o sinal não muda o render,
                // PROVADO pelo raster byte a byte)
                g_bbVpRect = vp3d;   // F4-Z2: o rect do snapshot
                g_bbVpValid = true;
                {
                    static Camera s_prevGlassCam;
                    static UiRect s_prevGlassRect{0.0f, 0.0f, 0.0f, 0.0f};
                    static bool s_prevGlassValid = false;
                    const bool camChanged =
                        !s_prevGlassValid ||
                        std::fabs(s_prevGlassCam.yaw - g_camera.yaw) > 1e-4f ||
                        std::fabs(s_prevGlassCam.pitch - g_camera.pitch) >
                            1e-4f ||
                        std::fabs(s_prevGlassCam.dist - g_camera.dist) >
                            1e-3f ||
                        std::fabs(s_prevGlassCam.target.x - g_camera.target.x) >
                            1e-3f ||
                        std::fabs(s_prevGlassCam.target.y - g_camera.target.y) >
                            1e-3f ||
                        std::fabs(s_prevGlassCam.target.z - g_camera.target.z) >
                            1e-3f;
                    const bool rectChanged =
                        !s_prevGlassValid ||
                        std::fabs(s_prevGlassRect.x - vp3d.x) > 0.5f ||
                        std::fabs(s_prevGlassRect.y - vp3d.y) > 0.5f ||
                        std::fabs(s_prevGlassRect.w - vp3d.w) > 0.5f ||
                        std::fabs(s_prevGlassRect.h - vp3d.h) > 0.5f;
                    if (camChanged || rectChanged) {
                        g_renderer.glassInvalidate();
                        s_prevGlassCam = g_camera;
                        s_prevGlassRect = vp3d;
                        s_prevGlassValid = true;
                    }
                }
            }
        }
    } else if (g_playWindow.valid &&
               g_playWindow.w > 1.0f && g_playWindow.h > 1.0f) {
        // 1.2.29 — O PLAY EM JANELA: o MESMO recorte do editor (glViewport
        // + scissor ao rect publicado pela UI Compose — o modelo do buraco
        // de sempre, agora no Play). Sem 2.º contexto EGL (a proibição do
        // briefing: o MESMO contexto, o MESMO frame — só o retângulo muda);
        // o beginUiPass repõe o viewport cheio para a UI por cima.
        renderX = static_cast<i32>(g_playWindow.x);
        renderY = static_cast<i32>(h - g_playWindow.y - g_playWindow.h);
        glViewport(renderX, renderY,
                   static_cast<GLsizei>(g_playWindow.w),
                   static_cast<GLsizei>(g_playWindow.h));
        glEnable(GL_SCISSOR_TEST);
        glScissor(renderX, renderY,
                  static_cast<GLsizei>(g_playWindow.w),
                  static_cast<GLsizei>(g_playWindow.h));
        scissor3d = true;
    }
    // 0.12-Y (3.Y-D): o relógio das NUVENS avança com o frame REAL (1× por
    // frame, nunca por passo fixo — o céu é render, não lógica).
    // 0.12-Z2 F3 (o ACHADO): o CONTRATO documentado («a pausa congela o céu
    // — RELATORIO-0.12-Y-E-SKY.md §Y-E») NÃO se cumpria: o `frozen` do loop
    // só parava os passos fixos e os RELÓGIOS do render avançavam em
    // Play+pausa (o clima/nuvens/dia continuavam — o dono vê o tempo
    // fugir). A cura: os relógios de RENDER honram o MESMO frozen dos
    // sistemas (o editor e o Play a correr avançam como sempre).
    const bool clockFrozen = g_editor.playMode && g_editor.paused;
    g_skyTime += clockFrozen ? 0.0f : g_frameDt;
    // 0.12-Y-F1: o relógio das PARTÍCULAS (o MESMO contrato do céu: o
    // frame real avança, a pausa congela — render, não lógica)
    g_fxTime += clockFrozen ? 0.0f : g_frameDt;
    // 0.12-Y-E: o AUTO CICLE — o relógio do DIA avança pelo dayCycleSpeed
    // (1.0 = 1 hora de jogo por segundo real; o 1.º Environment ATIVO manda,
    // o MESMO invariante do clear) — dá a volta em 24h (o clampFields
    // modula; o render de baixo consome o valor fresco do MESMO frame;
    // a pausa congela o dia — o MESMO frozen dos relógios de render)
    {
        auto& envsMut = g_scene.components().environments();
        for (u32 i = 0; i < envsMut.size(); ++i) {
            const Tic* t = g_scene.get(envsMut.owner(i));
            if (t && t->active && envsMut.at(i).active) {
                Environment* em = &envsMut.at(i);
                if (em->autoCycle && em->dayCycleSpeed > 0.0f &&
                    !clockFrozen) {
                    em->timeOfDay += em->dayCycleSpeed * g_frameDt;
                    em->clampFields();
                }
                break;
            }
        }
    }
    // 0.12-Z2 F3: o passo do ORÇAMENTO do clima (a EMA do frame real;
    // o dt congelado/pausado não mexe — o count mantém o último)
    g_weatherBudget.step(clockFrozen ? 0.0f : g_frameDt);
    // 0.12-Y-F2: a TROVOADA — o update do STORM (o pseudocódigo EXATO do
    // dono: o timer desce, o raio arma o flash 1.0 e re-agenda
    // random(3,8)s, o flash morre a 3.0/s — vive ~0.33s). O 1.º
    // AmbientEnvironment ATIVO manda (o MESMO invariante do clear/ciclo);
    // o random vem do hash INTEIRO da casa sobre o relógio fx
    // (determinístico — o CI e o device vêem a MESMA sequência, zero
    // rand()); a pausa congela o raio (o MESMO frozen — o dt 0 não mexe
    // no timer nem no flash).
    {
        auto& aesMut = g_scene.components().ambients();
        for (u32 i = 0; i < aesMut.size(); ++i) {
            const Tic* t = g_scene.get(aesMut.owner(i));
            if (t && t->active && aesMut.at(i).active) {
                const u32 h = fx::hashFx(
                    static_cast<u32>(g_fxTime * 1000.0f));
                aesMut.at(i).updateStorm(
                    clockFrozen ? 0.0f : g_frameDt,
                    static_cast<f32>(h & 0xFFFFu) / 65535.0f);
                break;
            }
        }
    }
    // 0.12-Z2 F3: O PISO EM PÍXEIS das partículas — o tamanho-mundo de
    // fx::kMinParticlePx (3 px) à profundidade 1, pela câmara do frame e
    // pela ALTURA EM PÍXEIS do viewport GL REAL (o rect no editor — o
    // scissor é que corta; o ecrã inteiro no Play). A orto (o w do clip
    // fica 1) usa minWorldOrtho com a meia-altura do CameraComp.
    f32 partMinW = 0.0f;
    {
        const f32 viewHPx = renderSample.offscreen ? f32(renderSample.rendered.height)
                           : (viewRect.h > 1.0f) ? viewRect.h : f32(h);
        f32 tanHalf = 0.0f;
        if (gameCamTr && gameCamComp) {
            if (gameCamComp->projection == CameraComp::Projection::Orthographic) {
                partMinW = fx::minWorldOrtho(fx::kMinParticlePx,
                                             gameCamComp->orthoSize, viewHPx);
            } else {
                tanHalf = fx::tanHalfFovDeg(gameCamComp->fovY);
            }
        } else {
            tanHalf = std::tan(g_camera.fovY * 0.5f);
        }
        if (tanHalf > 0.0f) {
            partMinW = fx::minWorldPerDepth(fx::kMinParticlePx, tanHalf,
                                            viewHPx);
        }
    }
    DrawStats stGrid{};   // 0.12-W-1: a grelha desenha DENTRO do pass3D (o
                          // drawTics devolve as métricas por AQUI — a soma
                          // da statusLine/bench fica a de sempre)
    const DrawStats st3d = [&] {
        const auto preview = bridge::animationPreviewDraw();
        return drawTics(vp, camEye, view, proj, partMinW, camFocus, &stGrid);
    }();
    if (renderSample.offscreen) {
        g_viewportFbo.present(renderX, renderY, renderSample.viewport);
    }
    g_st3dLast = st3d;   // ILLUSION 1.0.0: o frame atual às mãos da bridge
    // 0.10-M (PASSO 4) — o LOG das métricas reais (AQUI: editor E play — o
    // statusLine de baixo só vive em play; throttled 1×/s e só quando o nº
    // de desenhados MUDA — o orbit do dono produz a linha quando o culling
    // muda, sem afogar a rotação de 1 MB)
    if (g_blockFrame.any) {
        static double s_lastLog = -10.0;
        static double s_clock = 0.0;
        s_clock += g_frameDt;
        if (g_blockFrame.drawn != g_blockFramePrev.drawn &&
            s_clock - s_lastLog >=
                static_cast<double>(g_blockLogIntervalSecs)) {
            s_lastLog = s_clock;
            elog::info(
                "blocos: total=%u visiveis=%u desenhados=%u instanciados=%u "
                "dc=%u verts=%u carregados-agora=%u a transmitir=%u "
                "ram=%.1fMB vram=%.1fMB "
                "(residente, orçamento %llu+%llu MB)",
                g_blockFrame.total, g_blockFrame.visible,
                g_blockFrame.drawn, g_blockFrame.instancesMerged,
                g_blockFrame.drawCalls,
                g_blockFrame.drawnVerts, g_blockFrame.loaded,
                g_blockFrame.pending,
                static_cast<double>(g_blockFrame.ramBytes) / (1024.0 * 1024.0),
                static_cast<double>(g_blockFrame.vramBytes) / (1024.0 * 1024.0),
                static_cast<unsigned long long>(kBlockCacheRamBudgetBytes /
                                                (1024 * 1024)),
                static_cast<unsigned long long>(kBlockCacheVramBudgetBytes /
                                                (1024 * 1024)));
        }
        g_blockFramePrev = g_blockFrame;
    }
    // 0.11-T (FASE 3.5a) — o LOG do skinned cull (o MESMO padrão do log
    // dos blocos: throttled 1×/s e SÓ quando o número MUDA — o corredor
    // do pin produz a linha quando o culling muda, sem afogar o log)
    if (g_skinFrame.any) {
        static u32 s_lastCulled = 0xFFFFFFFFu;
        static double s_lastLog = -10.0;
        static double s_clock = 0.0;
        s_clock += g_frameDt;
        if (g_skinFrame.culled != s_lastCulled &&
            s_clock - s_lastLog >=
                static_cast<double>(g_blockLogIntervalSecs)) {
            s_lastLog = s_clock;
            s_lastCulled = g_skinFrame.culled;
            elog::info("skinned: culled=%u de %u skinados (fora do frustum "
                       "— nem animam nem desenham; AABB +%.0f%)",
                       g_skinFrame.culled, g_skinFrame.skinados,
                       static_cast<double>(BlockMesh::kSkinCullAabbSwell *
                                           100.0f));
        }
    }
    // 0.11-W (3.75b) — o LOG do impostor (o MESMO padrão throttled: 1×/s
    // e SÓ quando o número MUDA — o HUD diz «imp N» na mesma linha)
    if (g_impFrame.any) {
        static u32 s_lastImp = 0xFFFFFFFFu;
        static double s_lastLog = -10.0;
        static double s_clock = 0.0;
        s_clock += g_frameDt;
        if (g_impFrame.drawn != s_lastImp &&
            s_clock - s_lastLog >=
                static_cast<double>(g_blockLogIntervalSecs)) {
            s_lastLog = s_clock;
            s_lastImp = g_impFrame.drawn;
            elog::info("impostores: %u (além da distância — o PNG alfa "
                       "desenha, os blocos descansam)",
                       g_impFrame.drawn);
        }
    }
    // (a grelha desenhou DENTRO do drawTics — 0.12-W-1: depois do céu,
    // antes da geometria, com a janela GL do dono; ver o bloco no pass3D)
    if (scissor3d) {
        glDisable(GL_SCISSOR_TEST);   // a UI nunca é recortada (beginUiPass
                                      // também repõe — defesa em camadas)
    }
    // 0.9.6 (G6 · R-017): o bench amostra AQUI — a MESMA soma da statusLine
    // (st3d + grid + UI do frame anterior): os verts/draw calls do relatório
    // são os da barra de estado DO MESMO frame (fonte única, R-017)
    benchTick(g_frameDt, st3d + stGrid + g_lastUiStats);

#ifdef GONI_BENCH_RAM
    // 0.12-A (A-4) — INSTRUMENTAÇÃO RAM vs GPU (removível: compila SÓ com
    // -DGONI_BENCH_RAM; zero custo fora dela). 1 linha/segundo no engine.log
    // com a TABELA do dono: tri, fps, frame_ms, rss_MB, pico_MB, mem livre,
    // dc, bl. A análise vive em docs/RELATORIO-0.12-A-INVEST-RAM.md; o
    // logcat (lowmemorykiller/reclaim) é do dono — o relatório diz o grepar.
    static double s_benchRamClock = 0.0;
    s_benchRamClock += g_frameDt;
    if (s_benchRamClock >= 1.0) {
        s_benchRamClock = 0.0;
        double rssMb = -1.0, hwmMb = -1.0, livreMb = -1.0;
        if (FILE* f = fopen("/proc/self/status", "r")) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                if (strncmp(line, "VmRSS:", 6) == 0) {
                    double kb = 0.0;
                    if (sscanf(line + 6, "%lf", &kb) == 1) {
                        rssMb = kb / 1024.0;
                    }
                } else if (strncmp(line, "VmHWM:", 6) == 0) {
                    double kb = 0.0;
                    if (sscanf(line + 6, "%lf", &kb) == 1) {
                        hwmMb = kb / 1024.0;
                    }
                }
            }
            fclose(f);
        }
        if (FILE* f = fopen("/proc/meminfo", "r")) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                if (strncmp(line, "MemAvailable:", 13) == 0) {
                    double kb = 0.0;
                    if (sscanf(line + 13, "%lf", &kb) == 1) {
                        livreMb = kb / 1024.0;
                    }
                    break;
                }
            }
            fclose(f);
        }
        const DrawStats tot = st3d + stGrid + g_lastUiStats;
        const f32 frameMs = g_frameDt * 1000.0f;
        elog::info("bench_ram: tri=%u fps=%.1f frame_ms=%.1f rss=%.1f "
                   "pico=%.1f livre=%.1f dc=%u bl=%u blocos=%u "
                   "carregados=%u a_transmitir=%u",
                   tot.vertices / 3,
                   frameMs > 0.001f ? 1000.0f / frameMs : 0.0f,
                   static_cast<double>(frameMs), rssMb, hwmMb, livreMb,
                   tot.drawCalls, g_blockFrame.drawn, g_blockFrame.total,
                   g_blockFrame.loaded, g_blockFrame.pending);
    }
#endif

    // 0.7.8 — FRONTEIRA EXPLÍCITA 3D→UI: repor o estado GL que o pass 3D
    // deixou (LitMaterial liga depth/cull com a proj da câmara de jogo; o
    // grid alterna blend/depthmask) ANTES de qualquer widget: viewport
    // CHEIO com o tamanho ATUAL, scissor off, depth off p/ a UI. O pass de
    // UI NUNCA herda o estado do pass 3D — a UI de jogo volta ao tamanho/
    // posição do resolver (coords de ecrã + safe-area), por cima da cena.
    g_renderer.beginUiPass(static_cast<i32>(w), static_cast<i32>(h));

    // ---- pass UI: immediate-mode da F1 por cima (sem depth — nunca ocluída)
    g_ui.beginFrame(&g_renderer, &g_input, w, h);

    // 0.12-E (E-1 · EMERGÊNCIA): A CAPTURA DO VIDRO REAL (D-2) MORREU — o
    // glReadPixels + o blur Kawase alimentavam o ramo de textura do shader
    // SDF abortado pelo dono (as «caixas pretas flutuantes» no device). O
    // bloco inteiro sai: NENHUM menu consome textura de vidro; os painéis
    // voltaram ao desenho simples 2D (panelRounded + glassTopLine).

    // 0.9.6.5 (GRUPO B): pedido de export/auditoria pendente? O registo liga
    // AGORA (antes do 1.º widget deste frame) — as entradas saem do draw
    // real; o ponto de swap escreve os ficheiros (layoutDumpIfPending)
    if (g_layoutExportPending || g_layoutAuditPending) {
        g_ui.auditBegin(currentScreenName(), w, h, g_ui.safeTop(),
                        g_ui.safeBottom(), g_ui.safeLeft(), g_ui.safeRight(),
                        theme::g_density);
        g_layoutFrameAudited = true;
    }

    // 0.8.10 — IMPORT EM CURSO: overlay MODAL (o resto da UI não desenha —
    // o job é a única coisa que acontece; cancelar é a única ação).
    // 0.10-M HOTFIX P0: o MESMO overlay tem a FASE DO EXPAND (o job dos
    // lotes): «A EXPANDIR… d/t peças» + a barra + o MESMO cancelar (o
    // expandJobTick do ponto seguro deste frame já correu — o progresso
    // aqui é o do lote DESTE frame)
    if (g_importJob.active.load() || g_expandJob.active) {
        const bool expandPhase = !g_importJob.active.load() && g_expandJob.active;
        const f32 ox = g_ui.safeLeft();
        const f32 oy = g_ui.safeTop();
        const f32 aw = w - ox - g_ui.safeRight();
        const f32 ah = h - oy - g_ui.safeBottom();
        const f32 pw = 420.0f;
        const f32 ph = 172.0f;
        const f32 x = ox + (aw - pw) * 0.5f;
        const f32 y = oy + (ah - ph) * 0.5f;
        g_ui.panel(x, y, pw, ph, theme::PANEL);
        g_ui.frame(x, y, pw, ph, 2.0f, theme::ACCENT);
        const f32 th = g_ui.fontHeight();
        g_ui.label(x + 14.0f, y + 40.0f + th * 0.3f,
                   expandPhase ? "A EXPANDIR..." : "IMPORT...", theme::TEXT);
        char fname[72];
        if (expandPhase) {
            // 0.10-M HOTFIX P0 — O PROGRESSO VISÍVEL (o pin do dono): o
            // done/total do lote (peças configuradas / peças no total)
            std::snprintf(fname, sizeof(fname), "materializando sub-TICs: "
                          "%u / %u",
                          g_expandJob.batch.done(), g_expandJob.batch.total());
        } else {
            std::snprintf(fname, sizeof(fname), "%s",
                          g_importJob.fileName.c_str());
        }
        g_ui.labelFitted(x + 14.0f, y + 64.0f + th * 0.3f, fname, theme::LINE,
                         pw - 28.0f);
        const u64 doneB = g_importJob.bytesDone.load();
        const u64 totalB = g_importJob.bytesTotal.load();
        // 0.10.6 (SAF-SEAM) — NUNCA «0 / 0»: length=0 → «copiando… N B»
        // (os bytes que já correram; «a copiar…» antes do 1.º chunk);
        // total sub-MB → B inteiros (a divisão de MB mentia «0 / 0 MB» no
        // cut de 72k unidades do city — MINUTOS de 0/0 num import de 29 MB)
        // 0.10-M HOTFIX P0: na fase do expand os BYTES estão velhos — a
        // terceira linha diz a fração do lote (o d/t já está na linha de
        // cima; aqui a BARRA é que segue o lote)
        if (!expandPhase) {
            g_ui.label(x + 14.0f, y + 88.0f + th * 0.3f,
                       importOverlayBytesText(doneB, totalB).c_str(),
                       theme::TEXT);
        }
        // barra de progresso (trilho + preenchimento ACCENT). Sem total
        // conhecido o trilho fica VAZIO (o «copiando…» ao lado diz a
        // verdade — uma barra a 0 com número nenhum era o 0/0 disfarçado)
        const f32 bx = x + 14.0f;
        const f32 bw = pw - 28.0f;
        g_ui.panel(bx, y + 112.0f, bw, 12.0f, theme::LINE);
        const f32 frac =
            expandPhase
                ? (g_expandJob.batch.total() > 0
                       ? static_cast<f32>(g_expandJob.batch.done()) /
                             static_cast<f32>(g_expandJob.batch.total())
                       : 0.0f)
                : (totalB > 0
                       ? static_cast<f32>(doneB) / static_cast<f32>(totalB)
                       : 0.0f);
        if (frac > 0.0f) {
            g_ui.panel(bx, y + 112.0f, bw * (frac > 1.0f ? 1.0f : frac),
                       12.0f, theme::ACCENT);
        }
        // 0.9.6.6 (GRUPO C): o CANCELAR é alvo 48dp REAL com dp (era px cru)
        // 0.10-M HOTFIX P0: o MESMO botão cancela a FASE DO EXPAND (o tick
        // do frame seguinte vê o átomo e limpa — os TICs já nascidos saem;
        // o cancelamento limpo é o pin do dono)
        if (g_ui.button(0x81010, x + theme::dp(14.0f),
                        y + ph - theme::dp(52.0f), pw - theme::dp(28.0f),
                        theme::dp(48.0f), "cancelar")) {
            g_importJob.cancel.store(true);
            elog::info("import: cancelamento pedido (o job para no próximo "
                       "chunk; na fase do expand o lote seguinte limpa)");
        }
        drawToast();
        if (g_ui.auditing()) g_ui.auditEnd();
        g_ui.endFrame();
        g_lastUiStats = g_renderer.endFrame();
        layoutDumpIfPending(w, h);   // GRUPO B: o modal também é ecrã
        blackboxCaptureIfPending(w, h);   // F4-Z2: idem — frame inteiro
        swapAndWatch();   // 0.12-Z2 F1: o swap TRATADO
        g_input.clearEdges();
        frameEndBookkeeping();   // 1.2.26: o tick do loop conta ESTE frame
        return;   // MODAL: nada mais desenha/processa este frame
    }

    if (g_editor.playMode) {
        // ---- 0.6.8: PLAY — janela própria ----------------------------------
        // Viewport fullscreen (painéis/toolbar escondidos) + UI CRIÁVEL por
        // cima da cena (0.7.0 — canvases dos TICs ativos/visíveis) +
        // TouchControls (ancorados na safe-area) + barra superior mínima.
        // ORBIT DESATIVADO (o guard playMode do editor::updateCameraOrbit já
        // correu acima — 1 dedo = controlos/botões da UI).
        //
        // 1.2.29 — O PLAY EM JANELA SOBREPOSTA: com a janela publicada
        // (g_playWindow, lida LÁ EM CIMA antes dos feeds) TODA a UI de
        // jogo corre DENTRO do rect dela — o ScopedScreen desloca a
        // origem, zera os insets (a janela é toda útil) e recorta ao
        // espaço LOCAL; os (sw,sh) dos chamadores passam a ser a JANELA
        // (o playUiW/playUiH do TOPO do frame — o MESMO espaço dos
        // feeds: o hit-test e o draw nunca divergem). O CHROME
        // (Stop/Pausa/fps) é da UI Compose quando o overlay está ativo
        // (a play bar C++ só no Play clássico — o MESMO contrato dos
        // painéis do editor, que o overlay também esconde); a statusLine
        // idem. Sem janela: o caminho de sempre BYTE A BYTE (o harness
        // pinou-o).
        bool pauseToggled = false;   // FASE UI B: o Pause vive na play bar
        if (!bridge::composeOverlayActive()) {
            // a play bar C++ (o Play clássico: sem overlay Compose, o
            // harness c33_virtual AFERRA este caminho)
            const bool stop = editor::drawPlayBar(g_ui, g_input, w, h,
                                                  static_cast<int>(g_fps + 0.5f),
                                                  g_editor.paused, pauseToggled);
            if (pauseToggled) {
                // Pausar/Retomar: o mundo CONGELA (os sistemas não correm —
                // o main loop salta os passos fixos) e o render continua
                g_editor.paused = !g_editor.paused;
                showToast(g_editor.paused ? "em pausa" : "a correr");
            }
            if (stop) {
                // Stop → EDITOR: pose restaurada (PlaySnapshot) + painéis
                // repostos EXATAMENTE (os scrolls/seleção nunca foram tocados)
                leavePlayMode();
                showToast("modo editor");
            }
        }
        // 1.2.29 — o ECRÃ do jogo: em JANELA toda a UI de jogo corre no
        // espaço LOCAL dela (o ScopedScreen desloca a origem, zera os
        // insets — a janela é toda útil — e recorta ao rect); no Play
        // CLÁSSICO o bloco corre SEM o ScopedScreen (os insets da
        // safe-area continuam a mandar — byte a byte com a 1.2.28)
        auto drawGameUi = [&](f32 sw, f32 sh) {
            // 0.7.0: UI criável POR CIMA da cena (antes dos controlos — os
            // botões da UI ficam por baixo do joystick/jump quando sobrepõem)
            drawCanvasPlay(sw, sh);
            // TouchControls por cima de tudo (só existem em play — o feed no
            // início do frame já devolveu 0 claimed e tcDrawn=false no editor)
            // 0.12-B: TODOS os TICs com TouchControls desenham (a árvore pode
            // ter N joysticks — um por TIC; com 1 fica byte a byte)
            if (tcDrawn) {
                auto& tcsAll = g_scene.components().touchControls();
                for (u32 i = 0; i < tcsAll.size(); ++i) {
                    Tic* tOwner = g_scene.get(tcsAll.owner(i));
                    if (!tOwner || !tOwner->active) {
                        continue;
                    }
                    editor::drawTouchControls(g_ui, tcsAll.at(i), sw, sh);
                }
            }
            // 1.3.4 (a linha TPS — §10): O HUD DE JOGO POR SCRIPT — a cruz
            // de mira (crosshair(true)) e o marcador de acerto (acertou()
            // — o flash de ~0,2 s decai aqui; 12 frames ~ 0,2 s) no
            // CENTRO da vista. Mono da casa: 4 tracinhos + o ponto; o
            // marcador são os 4 cantos que «fecham» sobre o centro.
            if (g_playCrosshair || g_playHitMarker > 0.0f) {
                const f32 cx = sw * 0.5f;
                const f32 cy = sh * 0.5f;
                const f32 t = 10.0f;   // o braço da cruz (px)
                const f32 g = 4.0f;    // o vão central
                const f32 cw = 1.5f;    // a espessura
                if (g_playCrosshair) {
                    const f32 cruz[4] = {0.9607843f, 0.9607843f,
                                         0.9607843f, 1.0f};
                    g_ui.panel(cx - cw * 0.5f, cy - t - g, cw, t, cruz);
                    g_ui.panel(cx - cw * 0.5f, cy + g, cw, t, cruz);
                    g_ui.panel(cx - t - g, cy - cw * 0.5f, t, cw, cruz);
                    g_ui.panel(cx + g, cy - cw * 0.5f, t, cw, cruz);
                    g_ui.panel(cx - cw * 0.5f, cy - cw * 0.5f, cw, cw, cruz);
                }
                if (g_playHitMarker > 0.0f) {
                    g_playHitMarker -= 1.0f / 60.0f;   // o flash decai
                    const f32 m = 7.0f;   // o braço do marcador
                    const f32 mg = 6.0f; // o vão (FORA da cruz)
                    const f32 marca[4] = {0.9607843f, 0.9607843f,
                                          0.9607843f, 1.0f};
                    // os 4 cantos diagonais que «fecham» sobre o centro
                    g_ui.panel(cx - mg - m, cy - mg - m, m, cw, marca);
                    g_ui.panel(cx - mg - m, cy - mg - m, cw, m, marca);
                    g_ui.panel(cx + mg, cy - mg - m, m, cw, marca);
                    g_ui.panel(cx + mg + m - cw, cy - mg - m, cw, m, marca);
                    g_ui.panel(cx - mg - m, cy + mg, m, cw, marca);
                    g_ui.panel(cx - mg - m, cy + mg + m - cw, cw, m, marca);
                    g_ui.panel(cx + mg, cy + mg, m, cw, marca);
                    g_ui.panel(cx + mg + m - cw, cy + mg, cw, m, marca);
                }
            }
            // 1.2.12 (ADR-008 · FASE 5): o PAINEL DE DIÁLOGO por cima dos
            // controlos (o vidro da casa ancorado ao fundo; os dedos dele já
            // foram reclamados no feed — o joystick por trás está MORTO)
            dlg::draw(g_ui, g_scene, g_dlg, sw, sh, g_ui.safeArea());
            // 1.2.7 (ADR-005 P1) — o InputText FOCADO: o anel + caret no campo
            // (por cima da UI de jogo) e o TECLADO IN-APP por cima de TUDO (o
            // MESMO drawTextInput do editor, purpose 19 — o jogo continua a
            // correr por trás; escrever não pausa o mundo). A escrita é AO VIVO:
            // o delta do buffer entra no Control PELO hook onInput a cada tecla
            // (o hook pode RECUSAR — o buffer volta ao aceite; a tecla salta)
            // 1.2.29: em JANELA o teclado desenha DENTRO dela (o espaço
            // local do jogo — as teclas dimensionam à largura da janela)
            if (g_playInputTic.valid() && g_editor.textInput &&
                g_editor.textPurpose == 19) {
                ui::drawInputFocus(g_ui, g_scene, g_playInputTic, sw, sh,
                                   g_ui.safeArea(), nowSeconds());
                const int ch = editor::drawTextInput(g_ui, g_input, sw, sh,
                                                     g_editor,
                                                     "ENTRADA DE TEXTO");
                g_playInputLast = ui::inputTextSync(
                    g_scene, g_playInputTic, g_editor.textBuf, g_playInputLast);
                if (std::strcmp(g_editor.textBuf, g_playInputLast.c_str()) != 0) {
                    // o hook editou/recusou — o buffer VOLTA ao aceite
                    std::snprintf(g_editor.textBuf, sizeof(g_editor.textBuf),
                                  "%.39s", g_playInputLast.c_str());
                    g_editor.textLen = static_cast<int>(
                        std::strlen(g_editor.textBuf));
                }
                if (ch != 0 || !g_editor.textInput) {
                    closePlayInputText();   // OK/X/toque fora
                }
            }
        };
        if (playWinOn) {
            UiContext::ScopedScreen playScreen(
                g_ui, g_playWindow.x, g_playWindow.y, playUiW, playUiH);
            drawGameUi(playUiW, playUiH);
        } else {
            drawGameUi(w, h);
        }
        // 1.2.30 (R-088) — O CONTORNO DE DIAGNÓSTICO da janela: depois do
        // ScopedScreen (coords da SUPERFÍCIE outra vez), um traço fino no
        // rect publicado — o par rect→draw que o print do dono lê (ver o
        // comentário do g_playWindowDiag lá em cima). SEM blur, SEM texto,
        // 4 quads no batch de solids da UI — o custo é o do gizmo.
        g_playWindowDiag.drawn = false;
        if (playWinOn) {
            g_playWindowDiag.drawn = true;
            g_playWindowDiag.x = g_playWindow.x;
            g_playWindowDiag.y = g_playWindow.y;
            g_playWindowDiag.w = g_playWindow.w;
            g_playWindowDiag.h = g_playWindow.h;
            g_ui.frame(g_playWindow.x, g_playWindow.y,
                       g_playWindow.w, g_playWindow.h, 2.0f,
                       theme::PLAY_DIAG);
        }
        drawToast();
        if (!bridge::composeOverlayActive()) {
            statusLine(st3d, stGrid);   // o chrome é da UI Compose com overlay
        }
        // 0.7.1: o overlay da transição por cima de TUDO (a troca ao escuro)
        ui::transitionDraw(g_ui, g_sceneTrans, w, h);
        g_ui.endFrame();                       // submete solids + glyphs
        g_lastUiStats = g_renderer.endFrame(); // UI por cima do 3D
        if (g_ui.auditing()) g_ui.auditEnd();
        layoutDumpIfPending(w, h);   // GRUPO B: o play também é ecrã
        blackboxCaptureIfPending(w, h);   // F4-Z2: idem — frame inteiro
        swapAndWatch();   // 0.12-Z2 F1: o swap TRATADO
        g_input.clearEdges();
        frameEndBookkeeping();   // 1.2.26: o tick do loop conta ESTE frame
        return;
    }

    // ---- ILLUSION 1.0.0 (STAGE 1) — OVERLAY COMPOSE ------------------------
    // A bridge ligou o overlay (setOverlay): a UI reconstruída em Compose
    // manda e o editor C++ desenha SÓ o 3D + gizmos/frustums + toast — os
    // painéis (Hierarchy/Inspector/Consola/Assets/Browser/Toolbar/Status)
    // vivem na janela Compose POR CIMA desta, e os toques da zona do
    // viewport entram pela bridge (o MESMO InputState — o orbit/pinch/gizmo
    // da engine seguem intocados). Desligar o overlay (o toggle na Compose)
    // devolve o editor C++ INTACTO no frame seguinte — coexistência de
    // transição, nenhuma funcionalidade removida (ROADMAP §5-3).
    if (composeOn) {
        const bool modalCs = editor::anyOverlayOpen(g_editor);
        if (modalCs) {
            editor::drawModalBackdrop(g_ui, w, h);
        }
        if (!modalCs && camgizmo::visible(false, g_editor.uiMode)) {
            camgizmo::drawAll(g_ui, g_scene, vp, w, h, g_editor.selected,
                              g_camera.eye(), viewRect.w, viewRect.h,
                              viewRect.x, viewRect.y);
        }
        if (!modalCs &&
            (!gldbg::g_masks.master || gldbg::g_masks.gizmos) &&
            !g_editor.uiMode) {
            lightgizmo::draw(g_ui, g_scene, g_editor.selected, vp, viewRect,
                             g_camera.eye(), g_editor.playMode, g_editor.uiMode);
        }
        // 1.2.31 — OS COLISORES VISÍVEIS (o wireframe de CADA Collider:
        // as 4 formas, offset/tamanho/rotação/pai respeitados; sólido
        // verde / trigger laranja / o selecionado destacado). A camada é
        // a session «colliders» (default ON no editor; o toggle grava a
        // pref na UI Compose); o draw é SÓ do editor 3D — nunca em Play
        // nem no modo UI (o contrato do lightgizmo); SEM blur, as linhas
        // entram NO BATCH de solids da UI (o custo do gizmo de sempre)
        if (!modalCs && g_showColliders && !g_editor.playMode &&
            !g_editor.uiMode) {
            collidergizmo::draw(g_ui, g_scene, g_editor.selected, vp,
                                viewRect);
        }
        // 1.3.0 (AUDITORIA-TPS §0/§1) — OS GLIFOS DE ÍCONES no ramo
        // compose (a perda-tipo da migração: o altifalante do Som só
        // corria no caminho clássico e o TIC movia-se ÀS CEGAS). A
        // camada «icons» (default ON; o toggle da barra persiste a pref
        // na UI Compose) cobre o drawAudioGlyph (altifalante + esfera do
        // raio posicional — o MESMO glifo de sempre) e o losango pequeno
        // dos TICs de campo (Vento/Diálogo/Clima; luz NÃO selecionada).
        // SÓ no editor 3D — o MESMO contrato do caminho clássico (nunca
        // em Play nem no modo UI).
        if (!modalCs && g_showIcons && !g_editor.playMode &&
            !g_editor.uiMode) {
            const Mat4 iconVp =
                Mat4::mul(g_camera.proj(viewRect.w / viewRect.h),
                          g_camera.view());
            g_scene.forEachActive([&](Tic& t) {
                drawAudioGlyph(g_ui, iconVp, w, h, t, viewRect.w,
                               viewRect.h, viewRect.x, viewRect.y);
                drawFieldIconGlyph(g_ui, iconVp, w, h, t, viewRect.w,
                                   viewRect.h, viewRect.x, viewRect.y,
                                   g_editor.selected);
            });
        }
        if (!modalCs &&
            (!gldbg::g_masks.master || gldbg::g_masks.gizmos) &&
            g_gizmoMode.mode != editor::toolbar::kGizmoModeSelect &&
            gizmo::visible(false, gizmoTr != nullptr)) {
            // 0.12-V — o MESMO par (mundo, comprimento) do feedGizmo
            f32 gizmoLenDraw = 0.0f;
            const Vec3 gizmoPosDraw =
                gizmoAnchor(*gizmoTr, std::tan(g_camera.fovY * 0.5f),
                            gizmoLenDraw);
            gizmo::drawGizmo(g_ui, vp, gizmoPosDraw, gizmoLenDraw, g_gizmo.mode,
                             g_gizmo.hovered, viewRect.w, viewRect.h,
                             viewRect.x, viewRect.y);
        }
        // fase/terreno T2 — O ANEL DO PINCEL (o retrovisor da ferramenta:
        // segue a superfície na última posição acertada — o pinch cresce-o)
        if (!modalCs && g_sculptFeed.hitValid && sculptActiveTic()) {
            if (TerrainComp* stc =
                    sculptActiveTic()->getComponent<TerrainComp>()) {
                Tic* st = sculptActiveTic();
                terrain::drawBrushRing(g_ui, vp, *stc,
                                       *st->getComponent<Transform3D>(),
                                       g_sculptFeed, g_sculptParams,
                                       viewRect.w, viewRect.h, viewRect.x,
                                       viewRect.y);
            }
        }
        drawToast();
        g_ui.endFrame();                       // submete solids + glyphs
        g_lastUiStats = g_renderer.endFrame(); // UI por cima do 3D
        if (g_ui.auditing()) g_ui.auditEnd();
        layoutDumpIfPending(w, h);   // o overlay também é ecrã exportável
        blackboxCaptureIfPending(w, h);
        swapAndWatch();   // 0.12-Z2 F1: o swap TRATADO
        g_input.clearEdges();
        frameEndBookkeeping();   // 1.2.26: o tick do loop conta ESTE frame
        return;   // OVERLAY COMPOSE: o chrome C++ não desenha este frame
    }

    // ---- 0.6.8: EDITOR — toolbar + painéis + menus (como sempre) ----------
    // 0.6.9: gizmo PRIMEIRO (as linhas ficam POR BAIXO dos painéis —
    // z-order correto de editor) e só com seleção em EDITOR
    // 0.7.0: gizmos só no modo 3D (o modo UI desenha o viewport 2D no
    // MESMO sítio — nunca os dois)
    // 0.7.5 — OVERLAYS MODAIS: com um modal aberto o CHROME DO EDITOR não
    // se desenha (nada de toolbar/painéis/canvas UI por trás/à mista com o
    // overlay — o C33 via o texto do canvas ATRAVÉS do MENU) e no seu lugar
    // desenha-se um BACKDROP OPACO que tapa o ecrã TODO. Os widgets são
    // immediate-mode: não desenhados = não interativos (os toques só
    // pertencem ao modal, que fecha com toque fora como sempre).
    const bool modalOpen = editor::anyOverlayOpen(g_editor);
    if (modalOpen) {
        editor::drawModalBackdrop(g_ui, w, h);
    }
    // 0.7.7 — FRUSTUMS das câmaras da cena (wireframe na cor de marca; a
    // selecionada ganha os handles do far). SÓ no editor 3D — nunca em
    // Play (como os gizmos)
    if (!modalOpen && camgizmo::visible(g_editor.playMode, g_editor.uiMode)) {
        // GRUPO D: o desenho dos frustus mapeia pelo RECT da viewport (o
        // aspect do frustum continua o do JOGO — dentro da drawAll).
        // 0.9.6.19b (D20): o OLHO da orbit entra (o preview é
        // clamp(12%·dist(olho→câmara), 48..120dp) constante em ecrã)
        camgizmo::drawAll(g_ui, g_scene, vp, w, h, g_editor.selected,
                          g_camera.eye(), viewRect.w, viewRect.h,
                          viewRect.x, viewRect.y);
    }
    // 1.2.31 — OS COLISORES VISÍVEIS no editor C++ clássico também (a
    // camada é da SESSÃO da engine — as duas UIs veem o MESMO toggle)
    if (!modalOpen && g_showColliders && !g_editor.playMode &&
        !g_editor.uiMode) {
        collidergizmo::draw(g_ui, g_scene, g_editor.selected, vp, viewRect);
    }
    if (!modalOpen &&
        (!gldbg::g_masks.master || gldbg::g_masks.gizmos)) {
        lightgizmo::draw(g_ui, g_scene, g_editor.selected, vp, viewRect,
                         g_camera.eye(), g_editor.playMode, g_editor.uiMode);
    }
    if (!modalOpen &&
        (!gldbg::g_masks.master || gldbg::g_masks.gizmos) &&
        g_gizmoMode.mode != editor::toolbar::kGizmoModeSelect &&
        gizmo::visible(g_editor.playMode || g_editor.uiMode,
                       gizmoTr != nullptr)) {
        // GRUPO D: o gizmo desenha RETO-LOCAL + origem (consistente com o
        // feedGizmo e o aspect do rect)
        // 0.12-V — O MESMO par (mundo, comprimento) do feedGizmo: a origem
        // é a TRANSLAÇÃO do world (o mesh é que lá está) e o comprimento é
        // o tamanho de ecrã constante pela fórmula do dono — o desenho e o
        // hit-test partilham a MESMA geometria (gizmoAnchor).
        f32 gizmoLenDraw = 0.0f;
        const Vec3 gizmoPosDraw =
            gizmoAnchor(*gizmoTr, std::tan(g_camera.fovY * 0.5f),
                        gizmoLenDraw);
        gizmo::drawGizmo(g_ui, vp, gizmoPosDraw, gizmoLenDraw, g_gizmo.mode,
                         g_gizmo.hovered, viewRect.w, viewRect.h, viewRect.x,
                         viewRect.y);
    }
    // fase/terreno T2 — O ANEL DO PINCEL (o MESMO retrovisor do ramo do
    // overlay Compose: o editor clássico também mostra a ferramenta)
    if (!modalOpen && g_sculptFeed.hitValid && sculptActiveTic()) {
        Tic* st = sculptActiveTic();
        terrain::drawBrushRing(g_ui, vp, *st->getComponent<TerrainComp>(),
                               *st->getComponent<Transform3D>(),
                               g_sculptFeed, g_sculptParams, viewRect.w,
                               viewRect.h, viewRect.x, viewRect.y);
    }
    // ---- 0.9.0 — CHROME DE CIMA (spec D) ---------------------------------
    // TOP BAR 56dp [Menu ≡][Cena ▾]·[pause][play][sliders]·[gear] + TAB BAR
    // 48dp [3D][UI|ÁUDIO] com underline accent. O G4 (transformação)
    // desceu para a TOOLBAR DO VIEWPORT (vpchrome — desenhada abaixo).
    if (!modalOpen) {
        // FASE UI B: o estado do undo/redo para a barra (o glifo a 0.35
        // quando não há histórico — o toque segue para o toast honesto)
        // fase/terreno T2: o canUndo/canRede conta os DOIS stacks (TICs e
        // pinceladas — o desfacher unificado decide quem sai primeiro)
        g_editor.canUndo = g_undo.canUndo() || g_sculptUndo.canUndo();
        g_editor.canRedo = g_undo.canRedo() || g_sculptUndo.canRedo();
        const editor::toolbar::Actions ta = editor::toolbar::draw(g_ui,
                                                                  g_editor);
        if (ta.menuDropdown) {
            // Menu → dropdown (Settings/Guardar/…/Sair) — a âncora VOLTA à
            // de sempre (a top bar; o ⋯ do viewport arma a dele — PASSO 3)
            g_editor.fileMenu = !g_editor.fileMenu;
            if (g_editor.fileMenu) {
                // 0.9.6.19 (D14): abre SEMPRE no topo — o slot do scroll
                // persiste entre aberturas e o reciclo do beginScroll
                // pode devolver o offset de OUTRA região (a 1.ª linha
                // nascia cortada)
                g_ui.scrollSetOffset(editor::kMenuScrollId, 0.0f);
            }
            g_editor.menuAx = -1.0f;
            g_editor.menuAy = -1.0f;
            g_editor.plusMenu = false;
            g_editor.settingsMenu = false;
            g_editor.hierMenu = false;
        }
        if (ta.cenaDropdown) {
            // Cena → dropdown de cenas do projeto (overlay CENAS)
            g_editor.scenesMenu = !g_editor.scenesMenu;
            g_editor.plusMenu = false;
            g_editor.settingsMenu = false;
            g_editor.fileMenu = false;
        }
        if (ta.gearPressed) {
            // 0.9.0 (spec I): o gear abre a PÁGINA de Settings
            g_editor.settingsMenu = true;
            elog::info("ui: pagina de settings aberta (gear)");
        }
        if (ta.camResetPressed) {
            // 0.12-Z2 F2: o ⌖ da barra — a câmara volta ao padrão
            cameraResetToDefault("o botão da barra");
        }

        // 0.12-Z F0 — O ISOLAMENTO DA UI: com o passe mascarado, SÓ a
        // toolbar do topo (a via de escape) + a página de Settings + o
        // toast desenham. Os painéis (hierarquia/inspector/bottom/vpchrome/
        // menus/sheets) NÃO desenham nem recebem toques (não desenhado =
        // não interativo — immediate-mode). A testemunha do dono: ligar um
        // passe de cada vez e ver QUANDO a sombra aparece.
        if (gldbg::g_masks.master && !gldbg::g_masks.ui &&
            !g_editor.settingsMenu) {
            drawToast();
            statusLine(st3d, stGrid);
            g_ui.endFrame();                       // submete solids + glyphs
            g_lastUiStats = g_renderer.endFrame(); // UI por cima do 3D
            swapAndWatch();   // 0.12-Z2 F1: o swap TRATADO
            g_input.clearEdges();
            frameEndBookkeeping();   // 1.2.26: o tick do loop
            return;
        }

        // ---- 0.9.0 — CHROME DO VIEWPORT (spec D): stack + toolbar inf. +
        // triad. SÓ em modo 3D (UI/ÁUDIO substituem o viewport).
        if (!g_editor.uiMode && !g_editor.audioMode) {
            editor::vpchrome::ChromeState cs;
            cs.snapValue = g_snapValue;   // FASE UI B: o canUndo/canRedo
            // subiu para o EditorState (a barra de topo consome-o)
            const editor::vpchrome::Actions va = editor::vpchrome::draw(
                g_ui, g_editor, g_gizmoMode, cs, g_camera, currentDrawerH(),
                g_frameDt, &g_input);   // 0.12-A (A-3): o ciclo do tooltip
            // FASE UI B: o undo/redo/save SUBIRAM para a barra de topo
            // (o despacho vive no bloco ta.* lá em cima, em TODOS os
            // modos); o ⋯ do viewport mantém o menu de ficheiro
            // PASSO 3 (0.9.6.17): os botões DUPLICAR/COLAR saíram da
            // viewport (a spec do dono: o topo é desfazer/refazer/guardar/⋯)
            // — as ações vivem no menu ⋯ (itens 10/11 — eram 9/10 antes do
            // D21; o MESMO código do bloco fileMenu lá em baixo; zero
            // caminho perdido)
            if (va.menuPressed) {
                // o ⋯ do viewport abre o menu de ficheiro ANCORADO a ele
                // (a âncora vai em st.menuAx/menuAy, armada no draw)
                g_editor.fileMenu = !g_editor.fileMenu;
                if (g_editor.fileMenu) {
                    // 0.9.6.19 (D14): abre SEMPRE no topo (o slot do scroll
                    // persiste/recicla — a 1.ª linha nascia cortada)
                    g_ui.scrollSetOffset(editor::kMenuScrollId, 0.0f);
                }
                g_editor.plusMenu = false;
                g_editor.settingsMenu = false;
                g_editor.hierMenu = false;
            }
            // 0.9.6.19b (D21): va.addTicPressed FOI REMOVIDO — o [+] do
            // viewport morreu (a ação vive no + da hierarquia e no menu ⋯
            // «Novo objeto», o MESMO plusMenu de sempre)
        }
        // FASE UI B — o UNDO/REDO/GUARDAR subiram do viewport PARA A BARRA
        // (a ordem do dono): o MESMO caminho do bloco vpchrome, agora em
        // TODOS os modos (3D/UI/Áudio — a barra é comum)
        if (ta.undoPressed) {
            const Handle uh = editorUndoAny();   // fase/terreno T2: o unificado
            if (uh.valid()) {
                editor::selectTic(g_editor, uh);
                showToast("desfeito");
            } else {
                showToast("nada a desfazer");
            }
        }
        if (ta.redoPressed) {
            const Handle rh = editorRedoAny();   // fase/terreno T2: idem
            if (rh.valid()) {
                editor::selectTic(g_editor, rh);
                showToast("refeito");
            } else {
                showToast("nada a refazer");
            }
        }
        if (ta.savePressed && g_projectReady) {
            // o MESMO caminho do "Guardar cena" do menu (assets+manifesto)
            const bool ok = g_project.saveActiveScene(*g_storage, g_scene) &&
                            g_project.saveManifest(*g_storage);
            armThumbCapture();   // 0.9.6.19 (D16): o ponto único
            showToast(ok ? "cena salva" : "falha ao salvar");
        }
        if (ta.playPressed && !g_editor.playMode) {
            // G2 play: a JANELA PLAY (sem painéis, orbit off); o Stop da
            // play bar (ou o pause) volta ao EDITOR com a pose restaurada.
            enterPlayMode();
            showToast("modo play");
        }
        if (ta.stopPressed) {
            // 0.9.6.10 (GRUPO UI · a imagem 1): o ■ EXPLÍCITO da top bar —
            // em play sai com a pose restaurada (o mesmo caminho do Stop
            // da play bar); em editor informa (não há nada a parar)
            if (g_editor.playMode) {
                leavePlayMode();
                showToast("modo editor");
            } else {
                showToast("já em modo editor");
            }
        }
        // viewport 2D no modo UI (antes dos painéis — z-order de editor)
        if (g_editor.uiMode) {
            editor::drawUiViewport(g_ui, g_scene, g_editor, g_input, w, h);
        }
        // 0.8.11 — WORKSPACE ÁUDIO no MESMO sítio do viewport 2D (o rect
        // do editor de UI: entre toolbar e timeline, sem o painel direito
        // quando visível — NUNCA a área toda; painéis/toolbar ficam nos
        // seus sítios e o frame segue o fluxo normal)
        if (g_editor.audioMode) {
            // 0.9.0: o workspace encolhe pelo DRAWER aberto (a timeline na
            // aba Animação já não rouba altura ao viewport)
            UiRect audioView = editor::centerRect(w, h, g_ui.safeArea(),
                                                  currentDrawerH(),
                                                  g_editor.showInspector,
                                                  g_editor.hierW,
                                                  g_editor.inspW);
            editor::AudioWorkspaceHost host = makeAudioWorkspaceHost();
            const int pickWs = editor::drawAudioWorkspace(
                g_ui, g_input, audioView, g_audioWs, g_audioCatalog, host);
            if (pickWs > 0) {
                g_audioWs.selected = static_cast<u32>(pickWs - 1);
                audioPreviewStop();   // trocar de clip mata o preview anterior
            }
        }
    }

    // F5.1-hotfix (1.4) + F5.2: overlay Settings — Exportar logs / Ver logs /
    // 0.9.0 (spec I) — PÁGINA DE SETTINGS (full-screen, secções
    // colapsáveis, back 56dp; a seleção do editor fica INTACTA)
    if (g_editor.settingsMenu) {
        const char* modeText = g_perm.mode() == storage::Mode::Unknown
                                   ? ""
                                   : storage::modeLabel(g_perm.mode());
        char verLine[48];
        std::snprintf(verLine, sizeof(verLine), "%s (vc %u)",
                      buildinfo::g_version, buildinfo::g_versionCode);
        editor::settings::Ctx sctx;
        sctx.version = verLine;
        sctx.git = buildinfo::g_git;   // PASSO 1: o commit no Sobre (era a status bar)
        sctx.soSha = buildinfo::g_soSha;
        sctx.storageMode = modeText;
        sctx.keepSource = g_keepSource;
        sctx.expandNodes = g_expandNodes;   // 0.10-M (EXT): o modo do import
        sctx.audioMaster = g_audioMaster;
        sctx.immersive = g_immersive;
        sctx.allFilesGranted = g_perm.mode() == storage::Mode::AllFiles;
        sctx.micGranted = g_micGranted;
        sctx.dumpCount = static_cast<u32>(g_logDumps.size());
        switch (editor::settings::draw(g_ui, g_input, g_editor, sctx)) {
            case editor::settings::kResetLayout: {
                // Repor layout (spec G): defaults + PERSISTE já
                g_bottom.bottomTab = 0;
                g_bottom.drawerH = safe::kDrawerDef;
                g_editor.showInspector = true;
                g_editor.inspPinned = false;   // P2-bis: o pin também repõe
                g_editor.inspCollapsed = 0;
                g_editor.settingsCollapsed = 0;
                saveLayoutNow("repor layout");
                showToast("layout reposto");
                break;
            }
            case editor::settings::kToggleImmersive: {
                g_immersive = !g_immersive;
                applyImmersiveMode();
                saveLayoutNow("imersivo");
                showToast(g_immersive ? "imersivo: sim" : "imersivo: não");
                elog::info("ui: modo imersivo = %s",
                           g_immersive ? "on" : "off");
                break;
            }
            case editor::settings::kToggleExpandNodes: {
                // 0.10-M (EXT) — o modo do IMPORT (persistido no projeto):
                // fundido (default — performance mobile) ↔ expandido (um
                // TIC por nó com mesh, peças editáveis). O PRÓXIMO import
                // usa a escolha (o job captura-a no lançamento); o
                // «reconverter assets» também a honra
                g_expandNodes = !g_expandNodes;
                saveProjectSettings();
                showToast(g_expandNodes
                              ? "import: expandir em sub-TICs (peças)"
                              : "import: fundido (default)");
                elog::info("import: modo expandir em sub-TICs = %s (o próximo "
                           "import e o reconverter usam ISTO — o fundido é "
                           "o default de performance mobile)",
                           g_expandNodes ? "on" : "off");
                break;
            }
            case editor::settings::kAllFilesPressed: {
                g_perm.dialogAccept();
                if (storage::jniOpenAllFilesSettings()) {
                    elog::info("storage: definicoes All Files lancadas");
                } else {
                    g_perm.dialogCancel();
                    showToast("ponte Java indisponivel (handshake)");
                }
                break;
            }
            case editor::settings::kMicPressed: {
                if (storage::jniEnsureMicPermission()) {
                    showToast("permissao de microfone pedida");
                } else {
                    showToast("ponte Java indisponivel (handshake)");
                }
                break;
            }
            case editor::settings::kViewLogs: {
                g_editor.logViewer = true;
                g_editor.logViewerJustOpened = true;
                g_logLines.clear();
                elog::readTail(g_logLines, 300);
                refreshLogDumps();
                break;
            }
            case editor::settings::kExportLogs: {
                int copied = 0;
                if (storage::jniExportLogsToDownloads(&copied) && copied >= 0) {
                    showToast("logs exportados");
                    elog::info("logs: exportados %d ficheiro(s)", copied);
                } else {
                    showToast("export falhou (sem ficheiros? API<29?)");
                }
                break;
            }
            case editor::settings::kProbeAudio: {
                runAudioProbe();
                break;
            }
            case editor::settings::kRunBench: {
                // 0.9.6 (G6 · R-017): a máquina de fases do bench arranca NO
                // frame seguinte (o Settings fecha — o bench é um modal de
                // facto: 20s+ de medições com toasts de progresso)
                g_editor.settingsMenu = false;
                benchStart();
                break;
            }
            case editor::settings::kCopyBench: {
                benchCopyReport();
                break;
            }
            case editor::settings::kBlackBox: {
                // F4-Z2: o botão ARMA — o snapshot é o frame CORRENTE (com
                // o Settings visível: o estado do momento é o que importa)
                blackbox::arm("botão Settings › Diagnóstico");
                elog::info("blackbox: armado pelo botão (o frame corrente "
                           "é o snapshot)");
                break;
            }
            case editor::settings::kExportLayout: {
                // 0.9.6.5 (GRUPO B): o Settings FECHA e o frame seguinte (o
                // ecrã que ficou por baixo — normalmente o editor) é o
                // exportado: PNG do backbuffer + JSON das regiões reais em
                // layout/ do projeto. Um ecrã de cada vez, sem o modal à
                // mista (o validador não pode ver camadas sobrepostas).
                g_editor.settingsMenu = false;
                g_layoutExportPending = true;
                elog::info("layout: export armado (o próximo frame é o "
                           "exportado)");
                break;
            }
            case editor::settings::kAuditScreen: {
                // 0.9.6.5 (GRUPO B): idem + o VALIDADOR corre no fim do
                // export — cada problema logado (o dono cola o engine.log),
                // o relatório inteiro em layout/auditoria-<ecrã>.txt
                g_editor.settingsMenu = false;
                g_layoutExportPending = true;
                g_layoutAuditPending = true;
                elog::info("layout: auditoria armada (o validador corre no "
                           "fim do próximo frame)");
                break;
            }
            // ---- 0.12-Z F0 — OS TOGGLES DO DEBUG DE PASSES (o mestre OFF =
            // render normal; a sessão nunca persiste nada disto) ------------
            case editor::settings::kDbgMaster: {
                gldbg::g_masks.master = !gldbg::g_masks.master;
                showToast(gldbg::g_masks.master ? "debug passes: ON"
                                                : "debug passes: OFF (normal)");
                elog::info("gldebug: mestre=%s", gldbg::g_masks.master
                                                     ? "on" : "off");
                break;
            }
            case editor::settings::kDbgSky:
                gldbg::g_masks.sky = !gldbg::g_masks.sky;
                showToast(gldbg::g_masks.sky ? "céu: ON" : "céu: OFF");
                break;
            case editor::settings::kDbgWorld:
                gldbg::g_masks.worldEnv = !gldbg::g_masks.worldEnv;
                showToast(gldbg::g_masks.worldEnv ? "WorldEnvironment: ON"
                                                  : "WorldEnvironment: OFF");
                break;
            case editor::settings::kDbgGeom:
                gldbg::g_masks.geometry = !gldbg::g_masks.geometry;
                showToast(gldbg::g_masks.geometry ? "geometria: ON"
                                                  : "geometria: OFF");
                break;
            case editor::settings::kDbgGrid:
                gldbg::g_masks.grid = !gldbg::g_masks.grid;
                showToast(gldbg::g_masks.grid ? "grelha: ON" : "grelha: OFF");
                break;
            case editor::settings::kDbgGizmo:
                gldbg::g_masks.gizmos = !gldbg::g_masks.gizmos;
                showToast(gldbg::g_masks.gizmos ? "gizmos: ON"
                                                : "gizmos: OFF");
                break;
            case editor::settings::kDbgPost:
                // no-op DOCUMENTADO: o motor não tem passe de pós (0 FBOs)
                showToast("pós: não existe no motor (0 FBOs)");
                break;
            case editor::settings::kDbgUi:
                gldbg::g_masks.ui = !gldbg::g_masks.ui;
                showToast(gldbg::g_masks.ui ? "UI: ON" : "UI: OFF (toolbar fica)");
                break;
            case editor::settings::kDbgGlass:
                gldbg::g_masks.uiGlass = !gldbg::g_masks.uiGlass;
                showToast(gldbg::g_masks.uiGlass ? "vidro: ON" : "vidro: OFF");
                break;
            case editor::settings::kDbgStateLog:
                gldbg::g_stateLog = !gldbg::g_stateLog;
                showToast(gldbg::g_stateLog ? "log estado: ON"
                                            : "log estado: OFF");
                elog::info("gldebug: log de estado=%s", gldbg::g_stateLog
                                                            ? "on" : "off");
                break;
            case editor::settings::kDbgErrLog:
                gldbg::g_errorLog = !gldbg::g_errorLog;
                showToast(gldbg::g_errorLog ? "log erros GL: ON"
                                            : "log erros GL: OFF");
                elog::info("gldebug: log de erros=%s", gldbg::g_errorLog
                                                           ? "on" : "off");
                break;
            case editor::settings::kRestartRenderer: {
                // 0.12-Z F3 — O BOTÃO DO DONO: a recriação TOTAL sem
                // fechar o app (o MESMO caminho da recuperação automática
                // da sonda por frame — UMA fonte, zero atalhos)
                contextRecover("botão Reiniciar renderer");
                if (g_glResources.lastFailed()[0] == '\0') {
                    char msg[64];
                    std::snprintf(msg, sizeof(msg),
                                  "renderer recriado (#%u)",
                                  g_contextRecreations);
                    showToast(msg);
                } else {
                    showToast("recuperação falhou — ver o engine.log");
                }
                break;
            }
            case editor::settings::kSimulateLoss: {
                // 0.12-Z F4 — O TESTE DA RECUPERAÇÃO SEM MATAR O EGL: o
                // flag arma 1 frame de sonda morta e a recuperação REAL
                // (contextRecover) corre no próximo frame — o app continua
                // (o dono: «invalida os handles para testar a recuperação»)
                g_simulateLossFrames = 1;
                g_glErrorStreak = 0;
                showToast("perda simulada — a recuperação vem no próximo "
                          "frame");
                elog::warn("gldebug: PERDA SIMULADA armada (o ciclo real "
                           "da recuperação corre no próximo frame)");
                break;
            }
            case editor::settings::kOpenTextWindow: {
                // 0.9.1 — o Settings fecha e a janela de texto fica COMO
                // modal único (sem duplo-dispatch do mesmo toque nos dois
                // botões back — o back da janela e o do settings são ambos
                // 56dp no canto superior esquerdo)
                g_editor.settingsMenu = false;
                openTextWindow();
                break;
            }
            case editor::settings::kOpenDocs: {
                // 0.9.2 §11 — Settings fecha; o ecrã de Docs fica como
                // modal único (o mesmo padrão do kOpenTextWindow)
                g_editor.settingsMenu = false;
                g_editor.docsScreen.open = true;
                g_editor.docsScreen.queryLen = 0;
                g_editor.docsScreen.query[0] = '\0';
                g_editor.docsScreen.expanded = -1;
                elog::info("voni: docs abertas");
                break;
            }
            case editor::settings::kReconvert: {
                reconvertAllAssets();
                break;
            }
            default:
                break;
        }
    }

    // F5.2: DIÁLOGO/IMPORT/LOGS desenhados DEPOIS dos painéis (ordem =
    // z-order) — ver o bloco imediatamente antes de drawToast()

    // F5-E: catálogo dos seletores — refresh quando um seletor ABRE
    // 0.8.11: idem o catálogo de ÁUDIO (o seletor de clips é o assetMenu 5)
    if (g_editor.assetMenu != 0 && g_editor.assetMenu != g_prevAssetMenu) {
        refreshCatalog();
        refreshAudioCatalog();
        // 0.9.6.3 (R-020 · spec PASSO 1): o CONTEÚDO da lista de
        // "Adicionar mesh" fica no log quando o seletor abre — o dono vê
        // exatamente o que o seletor oferecia no momento
        elog::info("catalog: seletor de mesh aberto com %zu item(ns)",
                   g_catalog.meshes.size());
        for (const std::string& m : g_catalog.meshes) {
            elog::info("catalog: mesh na lista: %s", m.c_str());
        }
    }
    g_prevAssetMenu = g_editor.assetMenu;

    // F3: painéis do editor (Hierarquia esquerda, Inspector direita).
    // 0.7.0: no modo UI com ELEMENTO selecionado o painel direito mostra o
    // INSPECTOR DE UI (pos/size/cor/texto/visivel/âncoras/ação); sem elemento
    // (ou em 3D) o Inspector de TICs de sempre.
    // 0.7.5: com um MODAL aberto os painéis NÃO se desenham (o backdrop
    // tapa o editor; nada de texto à mista — e sem desenho não há gesto)
    if (!modalOpen) {
        // GRUPO D (0.9.6.7): o INPUT dos divisores corre ANTES dos painéis —
        // a pega RECLAMA o gesto primeiro (o toque na pega nunca vira scroll)
        editor::dividerInput(g_ui, g_input, g_editor,
                             g_editor.showInspector && !g_editor.uiMode);
        if (editor::drawHierarchy(g_ui, g_scene, g_editor)) {
            g_editor.plusMenu = true;   // "+" no cabeçalho abre os presets
            g_editor.fileMenu = false;
        }
        // 0.11-H (FASE 1) — O CONSUMO do reparent do DRAG (o padrão dos
        // pedidos do estado): o draw ARMOU, aqui é o PONTO SEGURO —
        // revalidação com canReparentTo (a cena pode ter mudado no frame),
        // undo do snapshot (o reparent é UMA edição de UM TIC — o TicSnap
        // cobre), toast + log. O alvo invalid = drop no vazio = RAIZ.
        if (g_editor.hierReparentPending) {
            g_editor.hierReparentPending = false;
            const Handle src = g_editor.hierReparentSrc;
            const Handle dstP = g_editor.hierReparentDst;
            const Tic* moved = g_scene.get(src);
            if (moved && editor::canReparentTo(g_scene, src, dstP)) {
                const editor::TicSnap before = editor::snapTic(g_scene, src);
                if (editor::reparentTic(g_scene, src, dstP)) {
                    g_undo.push(before, editor::snapTic(g_scene, src), src);
                    char movedName[48];
                    std::snprintf(movedName, sizeof(movedName), "%.40s",
                                  moved->name.c_str());
                    if (dstP.valid()) {
                        const Tic* p = g_scene.get(dstP);
                        showToast("reparent concluído");
                        LOGI("hierarquia: '%s' reparentado para '%s'",
                             movedName, p ? p->name.c_str() : "?");
                    } else {
                        showToast("TIC movido para a raiz");
                        LOGI("hierarquia: '%s' reparentado para a RAIZ",
                             movedName);
                    }
                }
            } else if (moved) {
                // a revalidação recusou (alvo morreu / ciclo): honesto
                showToast("reparent recusado (alvo inválido ou ciclo)");
                LOGI("hierarquia: reparent RECUSADO (canReparentTo false — "
                     "alvo morto ou dentro da própria sub-árvore)");
            }
        }
        const bool uiInsp =
            g_editor.uiMode && (g_editor.selElement >= 0 || g_editor.selJoystick);
        if (uiInsp) {
            editor::drawUiInspector(g_ui, g_scene, g_editor, g_input);
        } else if (g_editor.showInspector) {
            // 0.7.6: o G5 da toolbar pode ter escondido o painel direito
            editor::drawInspector(g_ui, g_scene, g_editor, &g_catalog,
                                  &g_voni);   // 0.9.2: +vars @+ do script
        }
        // GRUPO D: os strips VISÍVEIS por cima da borda dos painéis (o input
        // já correu acima; o draw é a última camada do chrome dos painéis)
        editor::drawPanelDividers(g_ui, g_editor,
                                  g_editor.showInspector && !g_editor.uiMode);
        // 0.9.0 (spec E/K): a TIMELINE vive no DRAWER do painel de baixo
        // (aba Animação). PASSO 2 (0.9.6.15): o AUTO-ABRIR da 0.8.0 SAIU —
        // o drawer fica FECHADO por default (spec do dono: «o painel de
        // baixo abre por toque») — quem quer a timeline TOCA a tab
        // Animação; o main só desenha quando ela está aberta.
        // 0.9.6.18 (HOTFIX D9): sem seleção com AnimationPlayer o drawer
        // desenha o EMPTY-STATE centrado+clipado (antes ficava EM BRANCO)
        if (g_bottom.bottomTab == 4 && tlVisible) {
            // FASE UI F: o rect do conteúdo é a FONTE ÚNICA Layout::content
            // (pega 24dp + a fila de tabs 40dp já descontadas — o MESMO
            // rect que o draw das outras tabs consome)
            const UiRect content =
                editor::bottom::layout(w, h, g_ui.safeArea(), g_bottom)
                    .content;
            if (timeline::canDraw(g_scene, g_editor.selected)) {
                timeline::drawTimelineInRect(
                    g_ui, g_input, g_scene, g_editor, g_timeline, g_frameDt,
                    content);
            } else {
                editor::bottom::drawDrawerEmptyState(
                    g_ui, content,
                    "seleciona um TIC com Animação");
            }
        }
    }

    // overlay "+" → presets de TIC (3D) OU elementos de UI (modo UI, 0.7.0)
    if (g_editor.plusMenu) {
        const int choice = editor::drawPlusMenu(g_ui, g_input, w, h, g_editor);
        if (choice > 0) {
            if (g_editor.uiMode) {
                // 0.7.4 — o mapa escolha→Kind vive em uiPlusChoiceKind
                // (1..7 Panel..Article; 8 Joystick; 9/10 VBox/HBox)
                const int kind = editor::uiPlusChoiceKind(choice);
                const bool hadTic = g_scene.get(g_editor.selected) != nullptr;
                if (kind < 0) {
                    // 0.12-B (B-1) — JOYSTICK na ÁRVORE: o "+Joystick" cria
                    // um TIC FILHO do UIRoot (Control Kind::Joystick +
                    // TouchControls no MESMO TIC — o runtime de input não
                    // muda). Dois joysticks = DOIS TICs distintos (o pin
                    // ui_add_2_joysticks aferra).
                    if (editor::uiAddTreeJoystick(g_scene, g_editor)) {
                        showToast("joystick adicionado");
                        LOGI("editor: joystick (TIC da árvore de UI) criado");
                    } else {
                        showToast("não foi possível criar o joystick");
                    }
                } else if (editor::uiAddTreeElement(g_scene, g_editor,
                                                    static_cast<u32>(kind),
                                                    w, h)) {
                    // 0.12-B (B-1): cria o ELEMENTO-NA-ÁRVORE (TIC filho do
                    // UIRoot + Control; a raiz nasce à primeira — o TIC
                    // "UI"). O WYSIWYG mostra-o no frame seguinte (o
                    // espelho da árvore alimenta o MESMO desenho).
                    // 0.7.4: com container selecionado nasce FILHO dele
                    // (o reparent segue o seed da posição — B-2 afina).
                    if (!hadTic) {
                        showToast("TIC 'UI' criado + elemento");
                        LOGI("editor: raiz de UI criada (TIC 'UI' + UIRoot)");
                    } else {
                        showToast("elemento UI criado");
                    }
                    LOGI("editor: elemento UI criado na árvore (kind %d)",
                         kind);
                } else {
                    showToast("selecione um TIC na Hierarchy");
                }
            } else if (choice == 5) {
                // 0.7.7 — TIC de CÂMARA: Transform3D (pose) + CameraComp
                // (perspetiva). Nasce A ATIVA da cena (uma só — CameraUtil)
                const Handle hnew = g_scene.create("Camera");
                Tic* ct = g_scene.get(hnew);
                if (ct) {
                    ct->addComponent<Transform3D>();
                    if (ct->addComponent<CameraComp>()) {
                        setOnlyActiveCamera(g_scene, hnew);
                    }
                    editor::selectTic(g_editor, hnew);
                    showToast("Câmara criada (ativa)");
                    LOGI("editor: TIC de câmara criada (ativa)");
                }
            } else if (choice == 6) {
                // 0.8.0 (F7) — TIC "Mesh": Transform+MeshRenderer com a
                // PRIMITIVA esfera default (SEM física — prototipagem pura;
                // troca-se o tipo/params no Inspector, anima-se na timeline)
                // 0.8.10: esfera default PENDENTE — o preset arma primOn+
                // params + primPending; o mesh sobe no ponto seguro
                const Handle hnew = createTicUndoable(PresetKind::Mesh);
                if (hnew.valid()) {
                    if (MeshRenderer* mr =
                            g_scene.get(hnew)->getComponent<MeshRenderer>()) {
                        mr->primPending = true;
                    }
                }
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("Mesh criado (esfera)");
                    LOGI("editor: TIC Mesh criado (primitiva esfera default)");
                }
            } else if (choice == 7) {
                // 0.8.11 — TIC "Audio": Transform + AudioPlayer (ESTRUTURA
                // primeiro — o clip vem pelo Inspector/seletor de clips;
                // glifo de altifalante no editor, som no Play)
                const Handle hnew = createTicUndoable(PresetKind::Audio);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("Audio criado (atribua o clip no Inspector)");
                    LOGI("editor: TIC Audio criado (Transform+AudioPlayer)");
                }
            } else if (choice == 8) {
                // 0.12-Y (3.Y-C) — TIC "WorldEnvironment": Transform +
                // Environment (o céu/névoa/HDRI da cena; o 1.º ATIVO manda)
                const Handle hnew = createTicUndoable(PresetKind::WorldEnvironment);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("WorldEnvironment criado (céu/névoa/HDRI)");
                    LOGI("editor: TIC WorldEnvironment criado");
                }
            } else if (choice == 9) {
                // 0.12-Y-F1 — TIC "ParticleEmitter": Transform +
                // ParticleEmitter (as partículas GPU — a física vive NO
                // VERTEX SHADER; SEM mesh, SEM física de corpos)
                const Handle hnew = createTicUndoable(PresetKind::ParticleEmitter);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("ParticleEmitter criado (jorro de fábrica)");
                    LOGI("editor: TIC ParticleEmitter criado");
                }
            } else if (choice == 10) {
                // 0.12-Y-F2 — TIC "Wind": Transform + WindTIC (o vento
                // GLOBAL da cena; o ParticleRenderer consome-o ANTES do
                // draw call — sem emissor nenhum na cena, não faz nada)
                const Handle hnew = createTicUndoable(PresetKind::Wind);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("Wind criado (vento global)");
                    LOGI("editor: TIC Wind criado (Transform+WindTIC)");
                }
            } else if (choice == 11 || choice == 12 || choice == 13) {
                // 0.12-Y-F2 — TICs "Rain"/"Snow"/"Storm": Transform +
                // ParticleEmitter + AmbientEnvironment NO MESMO TIC (a
                // decisão de arquitetura: o clima CONFIGURA o emissor —
                // applyWeatherPreset corre NA CRIAÇÃO; a trovoada Flasha
                // o céu via uThunderFlash, sem geometria de raio)
                const PresetKind kind = choice == 11 ? PresetKind::Rain
                                      : choice == 12 ? PresetKind::Snow
                                                     : PresetKind::Storm;
                const Handle hnew = createTicUndoable(kind);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "%s criado",
                                  presetName(kind));
                    showToast(msg);
                    LOGI("editor: TIC %s criado (clima+emissor no MESMO "
                         "TIC)", presetName(kind));
                }
            } else if (choice == 14) {
                // 0.12-W-1 — TIC "WeatherController": Transform +
                // AmbientEnvironment SÓ (o CONTROLADOR do dono: o emissor é
                // UM TIC À PARTE — cria um ParticleEmitter e RENOMEIA-O
                // para "RainEmitter" (ou aponta o alvo no Inspector); a
                // criação LIGA os dois se o alvo já existir na cena)
                const Handle hnew =
                    createTicUndoable(PresetKind::WeatherController);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("WeatherController criado (alvo: RainEmitter)");
                    LOGI("editor: TIC WeatherController criado (o controlador "
                         "— o emissor é um TIC à parte, por nome)");
                }
            } else if (choice == 15) {
                // fase/terreno T1 — TIC "Terrain" (1.2.24: o nome EN; o
                // alias PT «Terreno» continua a criar): Transform +
                // TerrenoComp (o chão esculpível: heightmap em chunks com
                // LOD; o render gera a malha por chunk; a escultura chega
                // na T2, a colisão na T4 — por ora é o chão VISÍVEL e
                // salvável)
                const Handle hnew = createTicUndoable(PresetKind::Terreno);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("Terreno criado (2×2 chunks de 8 — edita no "
                              "Inspector)");
                    LOGI("editor: TIC Terrain criado (Transform+TerrenoComp)");
                }
            } else if (choice == 16) {
                // 1.2.12 (ADR-008 P3) — TIC "Dialog" (1.2.24: era
                // «Dialogo»; 1.2.28: a escolha 16 — era a 19 ANTES das
                // camadas Rope/Water/Vegetation SAÍREM da lista — R-086):
                // Transform + DialogComp com UMA fala de fábrica (as falas
                // e os ramos editam-se na aba Diálogos; o painel abre em
                // Play)
                const Handle hnew = createTicUndoable(PresetKind::Dialogo);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("Diálogo criado (edita as falas na aba Diálogos)");
                    LOGI("editor: TIC Dialog criado (Transform+DialogComp)");
                }
            } else if (choice == 17) {
                // 1.2.12 (ADR-008 P1) — TIC "Npc" (1.2.28: a escolha 17 —
                // era a 20 ANTES do estacionamento — R-086): Transform +
                // NpcComp + o Collider da área de deteção (esfera trigger
                // r=3; os waypoints e o diálogo ligam na aba Diálogos)
                const Handle hnew = createTicUndoable(PresetKind::Npc);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    showToast("NPC criado (área de deteção r=3; waypoints na aba "
                              "Diálogos)");
                    LOGI("editor: TIC Npc criado (Transform+NpcComp+Collider "
                         "trigger)");
                }
            } else {
                const PresetKind kind = static_cast<PresetKind>(choice - 1);
                const Handle hnew = createTicUndoable(kind);
                if (hnew.valid()) {
                    editor::selectTic(g_editor, hnew);
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "%s criado", presetName(kind));
                    showToast(msg);
                    LOGI("editor: %s criado", presetName(kind));
                }
            }
        }
    }

    // F5-E/F6: seletor de assets aberto → aplica no MeshRenderer selecionado.
    // F6 (fix do C33 0.6.9): o menuKind é capturado ANTES do drawAssetMenu —
    // o seletor FECHA a si próprio no clique (st.assetMenu = 0 dentro do
    // draw) e o dispatch antigo lia g_editor.assetMenu DEPOIS da chamada
    // (sempre 0 → bloco morto desde a F5-E: a escolha nunca chegava ao
    // componente; o C33 via "tex: none" eterno, cubo cinzento e NENHUMA
    // linha no engine.log). A lógica vive agora em editor::applyAssetPick
    // (pura, afervel no CI) e o resultado traz o toast + a linha de log.
    // 0.7.4: menuKind 3 = textura de ELEMENTO de UI (Inspector de UI, linha
    // tex:) → applyUiTexPick (escreve a ref; a render resolve por frame) +
    // "importar…" abre o NAVEGADOR 0.7.2 (o ficheiro cai em textures/).
    // 0.8.12 — HINT de pick bloqueado: o Inspector seta o flag quando o
    // toque em linha de picker não tinha alvo válido; o main converte-o em
    // toast + linha de log AQUI (o toast vive no main — o Inspector é puro)
    if (g_editor.pickBlockedHint) {
        g_editor.pickBlockedHint = false;
        showToast("seleciona um TIC com mesh");
        elog::info("ui: pick bloqueado (sem seleção)");
    }

    // 0.12-Y-fix — A INTENÇÃO HDRI: o botão "hdri:" do WorldEnvironment
    // pediu o NAVEGADOR; o main abre na raiz de sempre COM a intenção
    // armada (o pick do .png escreve o Environment — browserImportHdri)
    if (g_editor.hdriPick) {
        g_editor.hdriPick = false;
        const Tic* tsel = g_scene.get(g_editor.selected);
        if (tsel && tsel->getComponent<Environment>()) {
            browserOpen(fileapi::kBrowserRoots[0].path);
            g_hdriPickPending = true;   // DEPOIS do open (o open limpa)
            g_editor.fileBrowser = true;
            LOGI("environment: selecionar HDRI — navegador aberto "
                 "(.png equirect)");
        }
    }

    // 0.12-Y-F1 — A INTENÇÃO TEXTURA DA PARTÍCULA (o MESMO padrão do
    // hdri: o flag do Inspector abre o NAVEGADOR e o 1.º pick de .png
    // escreve o texturePath — o .goni transporta)
    if (g_editor.partTexPick) {
        g_editor.partTexPick = false;
        const Tic* tsel = g_scene.get(g_editor.selected);
        if (tsel && tsel->getComponent<ParticleEmitter>()) {
            browserOpen(fileapi::kBrowserRoots[0].path);
            g_partTexPickPending = true;   // DEPOIS do open (o open limpa)
            g_editor.fileBrowser = true;
            LOGI("particle: selecionar textura — navegador aberto (.png)");
        }
    }

    // FASE 9 (G2-7): o LONG-PRESS no nome truncado da hierarquia pediu o
    // nome completo — o main converte em toast (o Inspector é puro)
    if (g_editor.nameTip[0]) {
        showToast(g_editor.nameTip);
        g_editor.nameTip[0] = '\0';
    }

    if (g_editor.assetMenu != 0) {
        const int menuKind = g_editor.assetMenu;   // ANTES do draw (o pick fecha)
        const int pick = editor::drawAssetMenu(g_ui, g_input, w, h, g_editor,
                                               g_catalog, menuKind == 3);
        if (pick > 0) {
            if (menuKind == 3) {
                if (pick == editor::kAssetPickImport) {
                    // "importar…" → NAVEGADOR (0.7.2): o dono escolhe a
                    // textura de onde for; o ficheiro importa para textures/
                    // e fica no seletor (tex: de novo)
                    browserOpen(fileapi::kBrowserRoots[0].path);
                    g_editor.fileBrowser = true;
                    LOGI("editor: importar textura — navegador aberto");
                } else {
                    const editor::UiTexPickOutcome out = editor::applyUiTexPick(
                        g_scene, g_editor.selected, g_editor.selElement, pick,
                        g_catalog);
                    if (out.toast[0] != '\0') {
                        showToast(out.toast);
                    }
                    if (out.log[0] != '\0') {
                        LOGI("%s", out.log);
                    }
                }
            } else if (menuKind == 5) {
                // 0.8.11 — seletor de CLIPS: o "importar…" abre o navegador
                // na raiz Music (o import de áudio volta ao workspace); o
                // pick aplica clipPath ao AudioPlayer (dados puros)
                if (pick == editor::kAssetPickImport) {
                    browserOpen("/storage/emulated/0/Music");
                    g_editor.fileBrowser = true;
                    g_editor.audioMode = true;   // volta ao workspace
                    LOGI("editor: importar audio — navegador aberto (Music)");
                } else {
                    const editor::TicSnap uBefore =
                        editor::snapTic(g_scene, g_editor.selected);
                    const editor::AssetPickOutcome out =
                        editor::applyAssetPick(g_scene, g_editor.selected, 5,
                                               pick, g_catalog,
                                               makeAssetResolvers());
                    if (out.applied) {
                        pushUndo(uBefore, g_scene.get(g_editor.selected));
                        elog::info("%s", out.log);
                    } else {
                        elog::warn("audio: pick %d sem AudioPlayer no TIC "
                                   "selecionado",
                                   pick);
                    }
                    if (out.toast[0] != '\0') {
                        showToast(out.toast);
                    }
                }
            } else {
                // 0.8.12 — GUARDA DE UI no DISPATCH: os pickers de
                // mesh/prim/tex (menuKind 1/2/4) só aplicam com um TIC
                // VIVO selecionado que tenha MeshRenderer. Sem alvo (o
                // picker ficou aberto e a seleção morreu, ou o TIC é
                // câmara/áudio): HINT + log bloqueado — NUNCA o caminho
                // "ERRO(sem TIC com mesh selecionado)" que o C33 viu
                // (a linha de erro não diz ao dono o que fazer a seguir).
                if (editor::pickerGuardBlocked(g_scene, g_editor.selected)) {
                    showToast("seleciona um TIC com mesh");
                    elog::info("ui: pick bloqueado (sem seleção) — pick %d "
                               "no menu %d ignorado",
                               pick, menuKind);
                } else {
                // 0.8.7 — LOGGING EMBUTIDO da TROCA: "mesh: troca <de>→<para>
                // inicio" antes e "fim ok verts=N idx=M"/"ERRO(<razão>)"
                // depois — o log viewer do C33 mostra a linha exata se algo
                // falhar (a intermitência deixa de ser um mistério).
                const MeshRenderer* mrOld = nullptr;
                if (const Tic* tOld = g_scene.get(g_editor.selected)) {
                    mrOld = tOld->getComponent<MeshRenderer>();
                }
                char de[32] = "-";
                if (mrOld) {
                    if (mrOld->primOn) {
                        std::snprintf(de, sizeof(de), "prim %s",
                                      primName(mrOld->prim.kind));
                    } else if (mrOld->mesh == &g_cubeMesh) {
                        std::snprintf(de, sizeof(de), "cube");
                    } else if (!mrOld->meshPath.empty()) {
                        std::snprintf(de, sizeof(de), "%.24s",
                                      mrOld->meshPath.c_str());
                    } else if (mrOld->mesh) {
                        std::snprintf(de, sizeof(de), "mesh");
                    }
                }
                const char* para = "-";   // destino (menuKind 4 = PrimKind)
                char paraBuf[32];
                if (menuKind == 4) {
                    if (pick == 1) {
                        std::snprintf(paraBuf, sizeof(paraBuf), "none");
                    } else if (pick >= 2 && pick <= 9) {
                        std::snprintf(paraBuf, sizeof(paraBuf), "prim %s",
                                      primName(static_cast<PrimKind>(pick - 2)));
                    } else {
                        std::snprintf(paraBuf, sizeof(paraBuf), "pick %d", pick);
                    }
                    para = paraBuf;
                } else if (menuKind == 1) {
                    // 0.8.12: none=1, cube=2, ficheiros 3+ (labels legíveis
                    // no log — o "mesh pick N" fica p/ os ficheiros)
                    if (pick == 1) {
                        std::snprintf(paraBuf, sizeof(paraBuf), "none");
                    } else if (pick == 2) {
                        std::snprintf(paraBuf, sizeof(paraBuf), "cube");
                    } else {
                        std::snprintf(paraBuf, sizeof(paraBuf), "mesh pick %d",
                                      pick);
                    }
                    para = paraBuf;
                } else if (menuKind == 2) {
                    std::snprintf(paraBuf, sizeof(paraBuf), "tex pick %d",
                                  pick);
                    para = paraBuf;
                }
                elog::info("mesh: troca %s → %s inicio", de, para);
                const editor::TicSnap uBefore =
                    editor::snapTic(g_scene, g_editor.selected);
                const editor::AssetPickOutcome out =
                    editor::applyAssetPick(g_scene, g_editor.selected, menuKind,
                                           pick, g_catalog, makeAssetResolvers(),
                                           g_editor.inspTexSlot,
                                           g_editor.inspMatIdx);
                if (out.applied) {
                    pushUndo(uBefore, g_scene.get(g_editor.selected));
                }
                // 0.8.7 — as CONTAGENS vêm do mesh APLICADO (o resolver do
                // device devolve meshes REAIS; o applyAssetPick é puro e
                // nunca desreferencia o Mesh — o contrato dos testes)
                const MeshRenderer* mrNew = nullptr;
                if (const Tic* tNew = g_scene.get(g_editor.selected)) {
                    mrNew = tNew->getComponent<MeshRenderer>();
                }
                const Mesh* appliedMesh = mrNew ? mrNew->mesh : nullptr;
                if (out.applied && appliedMesh) {
                    elog::info("mesh: troca %s → %s fim ok verts=%u idx=%u",
                               de, para, appliedMesh->vertexCount(),
                               appliedMesh->indexCount());
                } else if (out.applied) {
                    elog::info("mesh: troca %s → %s fim ok (sem mesh — %s)",
                               de, para,
                               (menuKind == 4 && pick == 1) ? "prim desligado"
                               : (menuKind == 1 && pick == 1)
                                   ? "slot limpo (none)"
                                   : "sem resolver");
                } else {
                    // 0.8.9 — ERRO HONESTO: distinguir "sem alvo" (o TIC
                    // selecionado não tem MeshRenderer — ex.: seleção perdida
                    // pós-restart) de "gerador/upload falhou" (o resolver
                    // devolveu null — a causa exata está nas linhas
                    // "mesh: prim … ERRO(…)" ACIMA). O C33 0.8.7 lia
                    // "gerador/upload falhou" num caso que era SÓ seleção
                    // perdida — o gerador estava bem.
                    elog::error("mesh: troca %s → %s ERRO(%s)", de, para,
                                mrOld ? "gerador/upload falhou — causa acima"
                                      : "sem TIC com mesh selecionado");
                }
                if (out.toast[0] != '\0') {
                    showToast(out.toast);
                }
                if (out.log[0] != '\0') {
                    elog::info("%s", out.log);   // 0.8.9: vai ao engine.log (a prova no log viewer do C33)
                }
                // 0.10.6 (SAF-SEAM) — a CAUSA no toast quando o pick de MESH
                // falhou (o TIC MANTÉM o mesh/prim anterior — nunca a bola
                // silenciosa; o «asset corrompido, reimporta» + o catálogo
                // re-listado sem o .corrupt)
                if (!out.applied) {
                    reportMeshPickFailure(menuKind);
                }
                }   // 0.8.12: fim do else do GUARDA (pick aplicado com alvo válido)
            }
        }
    }

    // F4: controlos de toque por cima de tudo (só em modo Play)
    // 0.12-B: TODOS os TICs com TouchControls (a árvore pode ter N)
    if (tcDrawn) {
        auto& tcsAll = g_scene.components().touchControls();
        for (u32 i = 0; i < tcsAll.size(); ++i) {
            Tic* tOwner = g_scene.get(tcsAll.owner(i));
            if (!tOwner || !tOwner->active) {
                continue;
            }
            editor::drawTouchControls(g_ui, tcsAll.at(i), w, h);
        }
    }

    // overlay Menu → Save/Load cena do projeto (F5-A: caminhos relativos,
    // cena ativa guardada em scenes/<ativa>.goni + manifesto persistido)
    // F5.2: menu de ficheiro com 5 itens — Save/Load/Export OBJ/Importar…/
    // Export Downloads (o "Pasta (SAF)" foi REMOVIDO com o fluxo SAF)
    if (g_editor.fileMenu) {
        const editor::toolbar::TopBarLayout tbl = editor::toolbar::topbarLayout(
            w, h, g_ui.safeArea(), g_editor.uiMode, g_editor.audioMode);
        // PASSO 3: a âncora do ⋯ do viewport (quando armada) ou a da top bar
        const f32 menuAx = g_editor.menuAx >= 0.0f ? g_editor.menuAx
                                                   : tbl.menu.x;
        const f32 menuAy = g_editor.menuAy >= 0.0f
                               ? g_editor.menuAy
                               : tbl.menu.y + tbl.menu.h;
        const int choice = editor::drawFileMenu(g_ui, g_input, w, h, g_editor,
                                                menuAx, menuAy,
                                                g_snapValue > 0.0f);
        if (choice == 7) {
            // 0.9.6.19b (D21 · NOVO OBJETO NO MENU ⋯): o MESMO código do +
            // da hierarquia (o bloco drawHierarchy no main) — abre o
            // plusMenu de presets; NÃO é um caminho novo. O [+] do viewport
            // que morria repetia isto.
            g_editor.plusMenu = true;
            g_editor.fileMenu = false;
        } else if (choice == 8) {
            // 0.9.6.10 (GRUPO UI · secção EDITAR): DESFAZER — o MESMO
            // caminho do botão do viewport (o g_undo de sempre)
            // 0.9.6.19b (D21): era choice 7 (o «Novo objeto» desloca +1)
            const Handle uh = g_undo.undo(g_scene);
            if (uh.valid()) {
                editor::selectTic(g_editor, uh);
                showToast("desfeito");
            } else {
                showToast("nada a desfazer");
            }
        } else if (choice == 9) {
            // 0.9.6.10 (GRUPO UI · secção EDITAR): REFAZER
            // 0.9.6.19b (D21): era choice 8 (o «Novo objeto» desloca +1)
            const Handle rh = g_undo.redo(g_scene);
            if (rh.valid()) {
                editor::selectTic(g_editor, rh);
                showToast("refeito");
            } else {
                showToast("nada a refazer");
            }
        } else if (choice == 10) {
            // 0.9.6.10 (GRUPO UI · secção EDITAR): DUPLICAR — o MESMO
            // caminho do botão do viewport (duplica E arma o clipboard)
            // 0.9.6.19b (D21): era choice 9 (o «Novo objeto» desloca +1)
            // 0.11-H (FASE 1): DEEP CLONE (a sub-árvore segue; com UM TIC é
            // o duplicar de sempre)
            if (const Tic* sel = g_scene.get(g_editor.selected)) {
                g_clipSnap = editor::snapTic(g_scene, sel->handle);
                g_clipValid = true;
                const Handle dup = editor::duplicateWithChildren(
                    g_scene, g_editor.selected);
                if (dup.valid()) {
                    editor::selectTic(g_editor, dup);
                    showToast("TIC duplicado");
                }
            } else {
                showToast("seleciona um TIC para duplicar");
            }
        } else if (choice == 11) {
            // 0.9.6.10 (GRUPO UI · secção EDITAR): COLAR — o MESMO caminho
            // do botão do viewport (o clipboard armado pelo duplicar/copiar)
            // 0.9.6.19b (D21): era choice 10 (o «Novo objeto» desloca +1)
            if (g_clipValid) {
                const editor::TicSnap before;   // vazio = criação
                const Handle h = editor::pasteAsNew(g_scene, g_clipSnap);
                if (h.valid()) {
                    g_undo.push(before, editor::snapTic(g_scene, h), h);
                    editor::selectTic(g_editor, h);
                    showToast("TIC colado");
                }
            } else {
                showToast("nada para colar");
            }
        } else if (choice == 12) {
            // 0.9.6.10 (GRUPO UI · secção VISUALIZAR): o TOGGLE REAL do
            // íman (o mesmo estado do chip do viewport: 0 = desligado)
            // 0.9.6.19b (D21): era choice 11 (o «Novo objeto» desloca +1)
            g_snapValue = g_snapValue > 0.0f ? 0.0f : 0.5f;
            showToast(g_snapValue > 0.0f ? "snapping ligado" : "snapping desligado");
            elog::info("ui: snapping %s (menu Visualizar)",
                       g_snapValue > 0.0f ? "ligado" : "desligado");
        } else if (choice == 13) {
            // 0.7.6: Settings (o item do dropdown do Menu — o botão próprio
            // deixou de existir na barra). 0.9.6.19b (D21): era choice 12
            g_editor.settingsMenu = true;
            elog::info("ui: menu Settings aberto (dropdown do Menu)");
        } else if (choice == 14) {
            // 0.9.6.10 (GRUPO UI · secção FERRAMENTAS): VER LOGS — o MESMO
            // viewer de sempre (tail 300 + dumps com badge ANTIGO)
            // 0.9.6.19b (D21): era choice 13 (o «Novo objeto» desloca +1)
            g_editor.logViewer = true;
            g_editor.logViewerJustOpened = true;
            g_logLines.clear();
            elog::readTail(g_logLines, 300);
            refreshLogDumps();
        } else if (choice == 15) {
            // 0.9.6.10 (GRUPO UI · secção AJUDA): a DOCUMENTAÇÃO V.ONI —
            // o MESMO ecrã das Docs (a pesquisa estruturada do registo).
            // 0.9.6.19b (D21): era choice 14 — o «Novo objeto» entrou na
            // secção CENA e as escolhas seguintes deslocaram-se +1.
            g_editor.docsScreen.open = true;
            g_editor.docsScreen.queryLen = 0;
            g_editor.docsScreen.query[0] = '\0';
            g_editor.docsScreen.expanded = -1;
            elog::info("ui: docs abertas (menu Ajuda)");
        } else if (choice == 4 && g_projectReady) {
            const bool ok = g_project.saveActiveScene(*g_storage, g_scene) &&
                            g_project.saveManifest(*g_storage);
            armThumbCapture();   // 0.9.0/0.9.6.19 (D16): o ponto único
            // F5.4-hotfix: Salvar materializa os assets que só existem em
            // runtime (cubo procedural → meshes/cube.obj, formato OBJ já
            // definido). Cada tipo de asset fica na SUBPASTA certa — a
            // escrita em si loga "saf: write meshes/cube.obj — N bytes"
            // (visível no "Ver logs"). Falha do asset NÃO desfaz a cena
            // salva — o erro fica logado com a causa real.
            std::vector<std::string> matWritten;
            std::string matErr;
            if (!persistSceneAssets(*g_storage, g_scene, matWritten, matErr)) {
                elog::error("editor: salvar assets — %s", matErr.c_str());
            }
            for (const std::string& rel : matWritten) {
                LOGI("editor: asset materializado no Salvar → %s", rel.c_str());
            }
            char msg[64];
            std::snprintf(msg, sizeof(msg), ok ? "cena salva (%u tics)" : "falha ao salvar",
                          g_scene.count());
            showToast(msg);
            LOGI("editor: %s → %s", msg, g_project.activeScenePath()->c_str());
        } else if (choice == 5 && g_projectReady) {
            primMeshesToGrave();   // 0.8.10: posse antiga p/ cova
            const SceneSerializer::LoadCtx ctx = makeLoadCtx();
            const bool ok = g_project.loadActiveScene(*g_storage, g_scene, ctx);
            if (ok) {
                postLoadMigrateAndFixup();   // 0.8.10: migração silenciosa
            }
            char msg[64];
            std::snprintf(msg, sizeof(msg), ok ? "cena carregada (%u tics)" : "falha ao carregar",
                          g_scene.count());
            showToast(msg);
            editor::clearSelection(g_editor);   // seleção antiga não sobrevive ao load
            LOGI("editor: %s ← %s", msg, g_project.activeScenePath()->c_str());
        } else if (choice == 6 && g_projectReady) {
            // F5-E: Export OBJ — mesh do TIC selecionado → meshes/export_<nome>.obj
            Tic* tsel = g_scene.get(g_editor.selected);
            MeshRenderer* mrs = tsel ? tsel->getComponent<MeshRenderer>() : nullptr;
            if (!mrs) {
                showToast("selecione um TIC com mesh");
            } else {
                std::string err;
                const MeshData* src = nullptr;
                MeshData cubeCopy;
                if (!mrs->meshPath.empty()) {
                    src = g_resources.mesh(mrs->meshPath, err);
                } else if (mrs->mesh == &g_cubeMesh) {
                    cubeCopy = cubeToMeshData();
                    src = &cubeCopy;
                }
                if (!src || !src->ok()) {
                    showToast("mesh não disponível p/ export");
                } else {
                    std::snprintf(g_selectedName, sizeof(g_selectedName), "%.30s",
                                  tsel->name.c_str());
                    std::string outName = "export_" + std::string(g_selectedName) + ".obj";
                    for (char& c : outName) {
                        if (c == '/' || c == '\\' || c == ':' || c == '#') c = '_';
                    }
                    const std::string rel =
                        std::string(Project::kDirMeshes) + "/" + outName;
                    if (g_storage->writeText(rel, exportObj(*src))) {
                        char msg[96];
                        std::snprintf(msg, sizeof(msg), "export: %s", rel.c_str());
                        showToast(msg);
                        LOGI("editor: export OBJ → %s", rel.c_str());
                    } else {
                        showToast("falha ao exportar OBJ");
                    }
                }
            }
        } else if (choice == 2) {
            // F5.2: IMPORTAR — All Files Access → varre Download/Documents →
            // overlay de escolha → cópia para meshes/ ou textures/
            attemptImport();
        } else if (choice == 3) {
            // F5.2: EXPORT DOWNLOADS — All Files Access → Download/GOneVV/export
            attemptExport();
        } else if (choice == 1) {
            // 0.6.7: SAIR PARA PROJETOS — auto-save da cena + volta ao
            // gestor SEM matar a app. A activity termina-se (finish() pela
            // ponte Java — o gestor está na back stack); o APP_CMD_TERM_WINDOW
            // que se segue liberta TODOS os recursos GL (lifecycle 0.6.7-a);
            // reentrar arranca um novo android_main com contexto novo.
            if (g_projectReady && g_storage) {
                const bool ok = g_project.saveActiveScene(*g_storage, g_scene) &&
                                g_project.saveManifest(*g_storage);
                armThumbCapture();   // 0.9.0/0.9.6.19 (D16): o ponto único
                std::vector<std::string> matWritten;
                std::string matErr;
                persistSceneAssets(*g_storage, g_scene, matWritten, matErr);
                for (const std::string& rel : matWritten) {
                    LOGI("editor: asset materializado ao sair → %s", rel.c_str());
                }
                showToast(ok ? "cena salva — a sair…" : "save falhou — a sair…");
                elog::info("editor: sair p/ projetos — auto-save %s (%u tics, "
                           "%u asset(s) materializado(s))",
                           ok ? "OK" : "FALHOU", g_scene.count(),
                           (unsigned)matWritten.size());
            } else {
                elog::warn("editor: sair p/ projetos SEM projeto — nada a "
                           "auto-salvar");
            }
            if (storage::jniFinishToLauncher()) {
                elog::info("editor: finish() pedido à activity — o gestor "
                           "retoma (app viva)");
            } else {
                showToast("não consegui sair (ponte Java — ver logs)");
                elog::error("editor: jniFinishToLauncher FALHOU — fica no editor");
            }
        }
    }

    // 0.9.6.10 (GRUPO UI): o menu ⋮ da Hierarquia (as ações REAIS da
    // árvore — limpar a multi-seleção / o nome completo do selecionado)
    if (g_editor.hierMenu) {
        const UiRect hierPanel = safe::hierarchyPanelRect(
            w, h, g_ui.safeArea(), currentDrawerH(), g_editor.hierW,
            g_editor.inspW);
        const int hc = editor::drawHierMenu(
            g_ui, g_input, w, h, g_editor,
            hierPanel.x + hierPanel.w - theme::dp(16.0f) - theme::dp(48.0f),
            hierPanel.y + theme::dp(48.0f));
        if (hc == 1) {
            g_editor.multiSelectCount = 0;
            showToast("seleção limpa");
        } else if (hc == 2) {
            const Tic* sel = g_scene.get(g_editor.selected);
            if (sel) {
                showToast(sel->name.c_str());
            } else {
                showToast("nenhum TIC selecionado");
            }
        }
    }

    // F5.2: overlays de armazenamento — DEPOIS dos painéis (ordem = z-order):
    // diálogo de permissão → import → viewer de logs (por cima de tudo)
    if (g_editor.storageDialog) {
        const int ch = editor::drawStorageDialog(g_ui, g_input, w, h, g_editor);
        if (ch != 0) {
            onStorageDialogChoice(ch);
        }
    }
    if (g_editor.importMenu) {
        const int pick = editor::drawImportMenu(g_ui, g_input, w, h, g_editor,
                                                g_importCands);
        if (pick > 0) {
            importCandidate(static_cast<size_t>(pick - 1));
        }
    }
    if (g_editor.logViewer) {
        editor::drawLogViewer(g_ui, g_input, w, h, g_editor,
                              g_logLines, g_logDumps);
    }

    // 0.9.1 — JANELA DE TEXTO (topmost): consome a fila do IME ANTES do
    // desenho (o texto do frame entra no buffer deste frame) e fecha com
    // o par landscape+imeHide quando o back é tocado. Modal: qualquer
    // coisa do editor por baixo está gating pelo anyOverlayOpen.
    // 0.9.2 — PEDIDO DO EDITOR DE SCRIPT (Inspector → "Editar script"):
    // abre com o par inseparável portrait+IME (o mesmo do textWin)
    if (g_editor.requestScriptEditor) {
        g_editor.requestScriptEditor = false;
        openScriptEditor(g_editor.scriptEditorTarget);
    }

    // 0.9.2 — ERROS DA V.ONI (a central drena 1×/frame): engine.log +
    // toast + barra de erro do editor (se o script em edição é o dono)
    {
        Handle errTic{};
        voni::Error verr;
        if (g_voni.popError(errTic, verr)) {
            elog::error("voni: script erro linha %u: %s", verr.line,
                        verr.message.c_str());
            std::snprintf(g_toast, sizeof(g_toast), "script: linha %u",
                          verr.line);
            g_toastT = 1.8f;
            if (g_editor.scriptWin.open && g_editor.scriptWin.tic == errTic) {
                g_editor.scriptWin.errLine = verr.line;
                g_editor.scriptWin.errMsg = verr.message;
                g_editor.scriptWin.running = false;
                // 0.9.6 (G2-7e): o PAR do botão Substituir viaja com o
                // erro (if→exist…; o 'break' traz o do contexto da run)
                g_editor.scriptWin.fixFrom = verr.fixFrom;
                g_editor.scriptWin.fixTo = verr.fixTo;
            }
        }
    }

    if (g_editor.textWin.open) {
        ime::Event ev;
        while (ime::poll(ev)) {
            editor::textwin::applyEvent(g_editor.textWin, ev);
        }
        if (editor::textwin::draw(g_ui, g_input, g_editor.textWin,
                                  w, h, g_frameDt) == 1) {
            closeTextWindow();
        }
    }

    // 0.9.2 — DOCS (Settings → Docs; landscape, com pesquisa in-app):
    // back fecha; o campo de pesquisa abre o teclado (propósito 9).
    // FASE 9 (G0-3): também abre PELA LUPA do editor de script (result 4) —
    // as Docs desenham POR CIMA (o bloco do scriptWin abaixo fica gated).
    if (g_editor.docsScreen.open) {
        const int dr = editor::docswin::draw(g_ui, g_input,
                                             g_editor.docsScreen, w, h);
        if (dr == 1) {
            g_editor.docsScreen.open = false;
            elog::info("voni: docs fechadas");
        } else if (dr == 4) {
            editor::openTextInput(g_editor, 9, Handle{}, -1,
                                  g_editor.docsScreen.query);
        }
    }

    // 0.9.2 — EDITOR DE SCRIPT (portrait + IME — o par do textWin): a fila
    // do IME alimenta o fonte; Run/Stop pelo VoniSystem; back SALVA no
    // componente e fecha com landscape+imeHide.
    // FASE 9 (G0-1): resultados 4 (lupa → Docs POR CIMA) e 5 (toque no
    // corpo → RE-PETE o IME — sem perder foco); teclado in-app desenhado
    // pelo próprio editor (o MESMO applyEvent do IME). Com as Docs abertas
    // por cima o editor NÃO desenha (Docs é o modal corrente).
    if (g_editor.scriptWin.open && !g_editor.docsScreen.open) {
        ime::Event ev;
        while (ime::poll(ev)) {
            editor::scriptwin::applyEvent(g_editor.scriptWin, ev);
        }
        const int sr = editor::scriptwin::draw(
            g_ui, g_input, g_editor.scriptWin, w, h, g_frameDt);
        if (sr == 1) {
            closeScriptEditor();   // salva o fonte + par landscape/IME
        } else if (sr == 2) {
            scriptEditorRun();
        } else if (sr == 3) {
            scriptEditorStop();
        } else if (sr == 4) {
            // lupa: Docs por cima (pesquisa filtra + exemplo)
            g_editor.docsScreen.open = true;
            g_editor.docsScreen.queryLen = 0;
            g_editor.docsScreen.query[0] = '\0';
            g_editor.docsScreen.expanded = -1;
            elog::info("voni: docs abertas (lupa do editor de script)");
        } else if (sr == 5) {
            // toque no corpo: o IME do sistema é re-pedido (foco) — o
            // teclado próprio já CEDOU lá dentro (a política G3: os dois
            // são ALTERNATIVAS, nunca um por cima do outro)
            storage::jniImeShow();
            elog::info("voni: IME re-pedido (toque no corpo do editor)");
        } else if (sr == 7) {
            // 0.9.6.8 (GRUPO E): o resultado 7 MORREU com o teclado da
            // engine (o rastreador E manda SUBSTITUÍ-lo pela barra de
            // símbolos sobre o IME). O ramo fica DOCUMENTADO (o contrato
            // de resultados do scriptwin é afervável na suíte) e NUNCA
            // mais é emitido — o draw não o devolve.
            elog::info("voni: resultado 7 obsoleto (o teclado da engine "
                       "saiu na 0.9.6.8)");
        } else if (sr == 6) {
            // 0.9.5 · COPIAR REFERÊNCIA PARA IA: a referência V.ONI
            // COMPLETA (gerada do REGISTO — a mesma fonte das Docs) vai
            // para o clipboard como texto colável
            const std::string ref = voni::reg::fullReferenceMarkdown();
            if (storage::jniClipboardCopy(ref.c_str())) {
                std::snprintf(g_toast, sizeof(g_toast),
                              "Referência V.ONI copiada (%zu entradas)",
                              voni::reg::all().size());
                g_toastT = 1.8f;
                elog::info("voni: referência V.ONI copiada p/ o clipboard "
                           "(%zu entradas, %zu chars)",
                           voni::reg::all().size(), ref.size());
            } else {
                std::snprintf(g_toast, sizeof(g_toast),
                              "clipboard indisponível");
                g_toastT = 1.8f;
            }
        } else if (sr == 8) {
            // FASE UI H · COPIAR O CÓDIGO: o buffer INTEIRO vai para o
            // clipboard (o botão da família Copy — o mesmo JNI da
            // referência, outro texto)
            if (storage::jniClipboardCopy(
                    g_editor.scriptWin.buf.c_str())) {
                std::snprintf(g_toast, sizeof(g_toast),
                              "código copiado (%zu chars)",
                              g_editor.scriptWin.buf.size());
                g_toastT = 1.6f;
                elog::info("voni: código copiado p/ o clipboard (%zu chars)",
                           g_editor.scriptWin.buf.size());
            } else {
                std::snprintf(g_toast, sizeof(g_toast),
                              "clipboard indisponível");
                g_toastT = 1.8f;
            }
        } else if (sr == 9) {
            // FASE UI H · COLAR: o clipboard entra PELO applyEvent (o
            // MESMO caminho do IME — o undo empilha, o índice rebuilda,
            // o caret segue); vazio = toast honesto, nunca silêncio
            const std::string clip = storage::jniClipboardPaste();
            if (!clip.empty()) {
                editor::scriptwin::State& sw = g_editor.scriptWin;
                ime::Event ev;
                ev.isText = true;
                ev.text = clip;
                editor::scriptwin::applyEvent(sw, ev);
                std::snprintf(g_toast, sizeof(g_toast), "colado (%zu chars)",
                              clip.size());
                g_toastT = 1.6f;
                elog::info("voni: colado do clipboard (%zu chars) — caret %u",
                           clip.size(), sw.caret);
            } else {
                std::snprintf(g_toast, sizeof(g_toast),
                              "clipboard vazio/indisponível");
                g_toastT = 1.8f;
            }
        }
    }

    // 0.7.0 — GESTÃO DE TICs: menu contextual (⋮) → Renomear/Remover/
    // Duplicar/Visibilidade; diálogo de remoção COM CONFIRMAÇÃO; teclado
    // in-app (renomear/texto de elemento/alvo de ação). Por cima de tudo —
    // a ordem de desenho é o z-order.
    if (g_editor.contextMenu) {
        Tic* ct = g_scene.get(g_editor.contextTic);
        if (!ct) {
            g_editor.contextMenu = false;   // o TIC morreu entretanto
        } else {
            const int ch = editor::drawContextMenu(
                g_ui, g_input, w, h, g_editor, ct->name.c_str(), ct->visible,
                ct->getComponent<CameraComp>() != nullptr);   // 0.7.7
            if (ch == 1) {
                // RENOMEAR: teclado in-app (zero IME de sistema)
                editor::openTextInput(g_editor, 0, g_editor.contextTic, -1,
                                      ct->name.c_str());
            } else if (ch == 2) {
                // REMOVER: com confirmação (substitui o apagar sem aviso)
                g_editor.removeDialog = true;
            } else if (ch == 3) {
                // DUPLICAR — 0.11-H (FASE 1): DEEP CLONE (a sub-árvore
                // inteira, novos handles, nomes únicos); com UM TIC o
                // comportamento é o de sempre, byte a byte
                const u32 subN = editor::countSubtree(g_scene, g_editor.contextTic);
                const Handle dup =
                    editor::duplicateWithChildren(g_scene, g_editor.contextTic);
                if (dup.valid()) {
                    editor::selectTic(g_editor, dup);
                    showToast(subN > 1 ? "sub-árvore duplicada"
                                       : "TIC duplicado");
                    if (const Tic* nd = g_scene.get(dup)) {
                        LOGI("editor: TIC '%s' duplicado (sub-árvore %u TICs)",
                             nd->name.c_str(), subN);
                    }
                }
            } else if (ch == 4) {
                // VISIBILIDADE: toggle (o olho da Hierarchy atalha o mesmo)
                ct->visible = !ct->visible;
            } else if (ch == 5) {
                // 0.7.7 — ALINHAR À VISTA: copia a pose da orbit de edição
                // para o transform da câmara (posição + orientação)
                if (Transform3D* tr = ct->getComponent<Transform3D>()) {
                    camgizmo::alignToView(*tr, g_camera);
                    showToast("câmara alinhada à vista");
                    LOGI("editor: câmara '%s' alinhada à vista de edição",
                         ct->name.c_str());
                }
            }
        }
    }
    if (g_editor.removeDialog) {
        Tic* ct = g_scene.get(g_editor.contextTic);
        if (!ct) {
            g_editor.removeDialog = false;
        } else {
            // 0.11-H (FASE 1): o diálogo SABE o alcance (a sub-árvore inteira
            // morre — o texto mostra o N; o dono nunca apaga às cegas)
            const u32 subN = editor::countSubtree(g_scene, ct->handle);
            const int ch =
                editor::drawRemoveDialog(g_ui, g_input, w, h, g_editor,
                                         ct->name.c_str(), subN);
            if (ch == 1) {
                char goneName[48];
                std::snprintf(goneName, sizeof(goneName), "%.40s", ct->name.c_str());
                if (subN <= 1) {
                    // 0.9.0 — UNDO do delete de UM TIC (before = o TIC,
                    // after = vazio; o undo re-cria pelo snapshot)
                    const editor::TicSnap gone =
                        editor::snapTic(g_scene, ct->handle);
                    editor::TicSnap empty;
                    g_undo.push(gone, empty, ct->handle);
                    g_scene.destroy(g_editor.contextTic);
                    showToast("TIC removido");
                } else {
                    // 0.11-H — APAGAR COM FILHOS: a sub-árvore INTEIRA (a
                    // corrupção latente do delete simples — filhos com
                    // parent para slot reutilizável — morre aqui). SEM undo
                    // (o op do UndoStack cobre UM TIC; o diálogo diz
                    // «não há desfazer» — a decisão documentada da FASE 1)
                    const u32 n = editor::destroyWithChildren(
                        g_scene, g_editor.contextTic);
                    showToast("TICs removidos");
                    LOGI("editor: sub-árvore de '%s' removida (%u TICs)",
                         goneName, n);
                }
                if (g_editor.selected == g_editor.contextTic) {
                    editor::clearSelection(g_editor);
                }
                if (subN <= 1) {
                    LOGI("editor: TIC '%s' removido", goneName);
                }
            }
        }
    }
    if (g_editor.textInput) {
        const char* title = g_editor.textPurpose == 0 ? "RENOMEAR TIC"
                            : g_editor.textPurpose == 1 ? "NOME DA NOVA CENA"
                            : g_editor.textPurpose == 2 ? "TEXTO DO ELEMENTO"
                            : g_editor.textPurpose == 4 ? "COR DO ELEMENTO"
                            : g_editor.textPurpose == 5 ? "COR DO TIC"
                            : g_editor.textPurpose == 7 ? "RENOMEAR CLIP"
                            : g_editor.textPurpose == 8 ? "RENOMEAR CENA"
                            : g_editor.textPurpose == 9 ? "COMANDO DA CONSOLA"
                            : g_editor.textPurpose == 10 ? "PESQUISAR FICHEIROS"
                            : g_editor.textPurpose == 11 ? "COR DO CÉU"
                            : g_editor.textPurpose == 12 ? "COR DA NÉVOA"
                            : g_editor.textPurpose == 13 ? "COR DO HORIZONTE"
                            : g_editor.textPurpose == 14 ? "COR DO ZÉNITE"
                            : g_editor.textPurpose == 15 ? "COR DO SOL"
                            : g_editor.textPurpose == 18 ? "ALVO DO CLIMA"
                                                        : "ALVO DA AÇÃO";
        const int ch =
            editor::drawTextInput(g_ui, g_input, w, h, g_editor, title);
        if (ch == 1) {
            if (g_editor.textPurpose == 9) {
                // 0.9.6.10 (GRUPO UI · a imagem 1): O COMANDO DA CONSOLA —
                // um conjunto PEQUENO e REAL (cada um liga a um caminho
                // que JÁ existia; zero fingimento). O resultado LOGA (a
                // consola é o sítio de sempre)
                const std::string cmd(g_editor.textBuf);
                if (cmd == "limpar") {
                    g_logLines.clear();
                    elog::info("consola: limpa por comando");
                    showToast("consola limpa");
                } else if (cmd == "ajuda") {
                    elog::info("consola: comandos = limpar | ajuda | play | "
                               "stop | snap");
                } else if (cmd == "play") {
                    if (!g_editor.playMode) {
                        enterPlayMode();
                        showToast("modo play");
                    } else {
                        elog::warn("consola: já em play");
                    }
                } else if (cmd == "stop") {
                    if (g_editor.playMode) {
                        leavePlayMode();
                        showToast("modo editor");
                    } else {
                        elog::warn("consola: já em modo editor");
                    }
                } else if (cmd == "snap") {
                    g_snapValue = g_snapValue > 0.0f ? 0.0f : 0.5f;
                    elog::info("consola: snapping %s",
                               g_snapValue > 0.0f ? "ligado" : "desligado");
                } else if (!cmd.empty()) {
                    elog::warn("consola: comando desconhecido '%s' (ajuda "
                               "lista os comandos)", cmd.c_str());
                }
                g_logLines.clear();
                elog::readTail(g_logLines, 300);   // a consola segue o log
            } else if (g_editor.textPurpose == 1) {
                // 0.7.1: NOVA CENA (o nome vem do teclado in-app)
                createSceneNamed(g_editor.textBuf);
            } else if (g_editor.textPurpose == 8) {
                // 0.12-B (B-4) — RENOMEAR CENA: o alvo vive em textScene
                // (o commit precisa do STORAGE/projeto — o mesmo motivo do
                // propósito 1/7 ficar com o CHAMADOR)
                if (g_projectReady && g_storage &&
                    g_editor.textScene >= 0 && g_editor.textLen > 0) {
                    renameSceneInProject(
                        static_cast<u32>(g_editor.textScene),
                        std::string(g_editor.textBuf));
                }
                g_editor.textScene = -1;
            } else if (g_editor.textPurpose == 7) {
                // 0.8.11 — RENOMEAR CLIP: o commit precisa do STORAGE (o
                // commitTextInput é puro cena+editor); copia bytes → remove
                // o velho → catálogo (o TIC selecionado segue a NOVA ref se
                // a tinha)
                if (g_storage && g_editor.textLen > 0 &&
                    g_audioWs.selected < g_audioCatalog.size()) {
                    const std::string old =
                        g_audioCatalog[g_audioWs.selected];
                    const std::string dir =
                        old.substr(0, old.rfind('/') + 1);
                    const std::string nv = dir +
                        convert::sanitizeName(g_editor.textBuf) + ".gi";
                    if (nv != old && !g_storage->exists(nv)) {
                        std::vector<u8> b;
                        if (g_storage->readBytes(old, b) &&
                            g_storage->writeBytes(nv, b.data(), b.size()) &&
                            g_storage->remove(old)) {
                            g_audioClips.erase(old);
                            refreshAudioCatalog();
                            // TICs com a ref velha passam à nova (o clip é o
                            // MESMO — só o nome mudou)
                            g_scene.forEachActive([&](Tic& t) {
                                if (AudioPlayer* au =
                                        t.getComponent<AudioPlayer>()) {
                                    if (au->clipPath == old) {
                                        au->clipPath = nv;
                                    }
                                }
                            });
                            elog::info("audio: clip renomeado '%s' -> '%s'",
                                       old.c_str(), nv.c_str());
                            showToast("clip renomeado");
                        } else {
                            showToast("renomear falhou (engine.log)");
                            elog::error("audio: renomear %s FALHOU",
                                        old.c_str());
                        }
                    } else {
                        showToast("nome invalido/ocupado");
                    }
                }
            } else if (g_editor.textPurpose == 0) {
                // 0.9.0 — RENAME com undo (before do TIC alvo; after = pós-commit)
                const editor::TicSnap uBefore =
                    editor::snapTic(g_scene, g_editor.textTic);
                if (editor::commitTextInput(g_scene, g_editor)) {
                    pushUndo(uBefore, g_scene.get(g_editor.textTic));
                    showToast("aplicado");
                }
            } else if (g_editor.textPurpose == 10) {
                // 0.12-C (C-4) — A PESQUISA do navegador: o commit é puro
                // (browserSearch) e o FILTRO aplica-se no frame seguinte —
                // sem toast (o resultado visível É o feedback)
                editor::commitTextInput(g_scene, g_editor);
            } else if (editor::commitTextInput(g_scene, g_editor)) {
                showToast("aplicado");
            }
        }
    }

    // 0.7.1 — OVERLAY CENAS: lista do projeto (a ativa marcada) + nova/trocar
    // (menu de EDITOR — em Play a troca vem pela ação declarativa com
    // transição; aqui a troca é direta)
    if (g_editor.scenesMenu && g_projectReady) {
        const editor::toolbar::TopBarLayout tbl2 = editor::toolbar::topbarLayout(
            w, h, g_ui.safeArea(), g_editor.uiMode, g_editor.audioMode);
        const int pick = editor::drawScenesMenu(
            g_ui, g_input, w, h, g_editor, g_project.scenes,
            g_project.activeScene, tbl2.cena.x, tbl2.cena.y + tbl2.cena.h);
        if (pick == 1) {
            // nova cena: o TECLADO in-app pede o nome (propósito 1)
            editor::openTextInput(g_editor, 1, Handle{}, -1, "");
        } else if (pick >= editor::kScenesActBase) {
            // 0.12-B (B-4): as AÇÕES por linha (renomear/duplicar/apagar —
            // o apagar só sai CONFIRMADO pelo 2.º toque; o 1.º fica no
            // menu com a linha armada e nada chega ao main)
            const int code = pick - editor::kScenesActBase;
            const u32 idx = static_cast<u32>(code / 4);
            const int act = code % 4;
            if (idx < g_project.scenes.size()) {
                if (act == editor::kSceneActRename) {
                    char cur[48];
                    editor::sceneDisplayName(g_project.scenes[idx], cur,
                                             sizeof(cur));
                    editor::openTextInput(g_editor, 8, Handle{}, -1, cur);
                    g_editor.textScene = static_cast<i32>(idx);
                } else if (act == editor::kSceneActDuplicate) {
                    duplicateSceneInProject(idx);
                } else if (act == editor::kSceneActDelete) {
                    deleteSceneInProject(idx);
                }
            }
        } else if (pick >= 2) {
            const u32 idx = static_cast<u32>(pick - 2);
            if (idx != g_project.activeScene) {
                doSwitchScene(idx);
            }
        }
    }

    // 0.7.2 — NAVEGADOR de ficheiros: breadcrumb/raízes/subir/lista (o
    // caminho vive no breadcrumb da C-4); diretorias navegam, ficheiros
    // IMPORTAM. 0.12-C (C-4): o pick da lista vem com o ÍNDICE ORIGINAL
    // (a pesquisa filtra a VISTA — o main despacha sobre o vetor cru);
    // o breadcrumb salta pelo crumbPick (o segmento tocado)
    if (g_editor.fileBrowser && g_browser.open) {
        int crumbPick = 0;
        u32 rowIdx = 0;
        const int pick = editor::drawFileBrowser(
            g_ui, g_input, w, h, g_editor, g_browser.cwd, g_browser.entries,
            g_browser.failed, &crumbPick, &rowIdx);
        if (crumbPick > 0) {
            // o BREADCRUMB (C-4): o segmento i → a pasta dele (o mesmo
            // browserCrumbs que o draw desenhou — nunca dois mundos)
            const std::vector<editor::BrowserCrumb> crumbs =
                editor::browserCrumbs(g_browser.cwd);
            if (crumbPick <= static_cast<int>(crumbs.size())) {
                browserOpen(crumbs[static_cast<size_t>(crumbPick - 1)].path);
            }
        } else if (pick >= 1 && pick <= fileapi::kBrowserRootCount) {
            browserOpen(fileapi::kBrowserRoots[pick - 1].path);
        } else if (pick == fileapi::kBrowserRootCount + 1) {
            browserOpen(fileapi::parentPath(g_browser.cwd));
        } else if (pick >= fileapi::kBrowserRootCount + 2) {
            if (rowIdx < g_browser.entries.size()) {
                if (g_browser.entries[rowIdx].isDir) {
                    browserOpen(g_browser.entries[rowIdx].path);
                } else if (g_partTexPickPending &&
                           browserImportParticleTex(
                               g_browser.entries[rowIdx])) {
                    // 0.12-Y-F1 — A INTENÇÃO ANTES do import de sempre: o
                    // .png escolhido escreve o texturePath e o browser
                    // FECHA (o mesmo A4: o consumido fecha)
                    g_partTexPickPending = false;
                    g_browser.open = false;
                    g_editor.fileBrowser = false;
                } else if (g_hdriPickPending &&
                           browserImportHdri(g_browser.entries[rowIdx])) {
                    // 0.12-Y-fix — A INTENÇÃO HDRI ANTES do import de
                    // sempre: o .png escolhido escreve o Environment e o
                    // browser FECHA (o mesmo A4: o consumido fecha)
                    g_hdriPickPending = false;
                    g_browser.open = false;
                    g_editor.fileBrowser = false;
                } else if (browserImportFile(g_browser.entries[rowIdx])) {
                    // 0.9.6.4 (A4): o browser só fecha quando o toque foi
                    // ENCAMINHADO (job/extract/audio/erro de formato); o
                    // ficheiro que DESAPARECEU deixa o browser ABERTO com a
                    // lista re-feita (o utilizador vê a pasta como está)
                    g_browser.open = false;   // fecha ao importar
                    g_editor.fileBrowser = false;
                }
            }
        }
    }

    // 0.7.2 — APLICAR-APÓS-IMPORT: textura/mesh importada + TIC com
    // MeshRenderer selecionado → "aplicar ao TIC?" (Sim aplica já)
    if (g_editor.applyAsk && g_applyAsk.open) {
        Tic* tsel = g_scene.get(g_editor.selected);
        const char* ticName = tsel ? tsel->name.c_str() : "?";
        const int ch = editor::drawApplyDialog(g_ui, g_input, w, h, g_editor,
                                               g_applyAsk.fileName.c_str(),
                                               ticName);
        if (ch == 1) {
            // 0.8.7: o corpo do "Sim" vive em applyImportedAssetToSelectedTic
            // (extraído — o MESMO código é afervel no hospedeiro)
            applyImportedAssetToSelectedTic();
        }
    }

    // 0.12-QoL D — A RECUPERAÇÃO do auto-save: [Recuperar] carrega o
    // autosave.goni por cima da cena (o MESMO loadText do .goni principal
    // + o pós-load da casa); [Descartar] apaga o ficheiro. O toque fora
    // devolve 2 SEM destruir (o autosave fica para a próxima).
    // 1.3.0: o CORPO das escolhas vive em autosavePerformRecovery/Discard
    // (partilhado com a bridge Compose — o MESMO código nos dois caminhos).
    if (g_editor.autoAsk) {
        const int ch = editor::drawAutosaveDialog(g_ui, g_input, w, h,
                                                  g_editor);
        if (ch == 1) {
            autosavePerformRecovery();
        } else if (ch == 2) {
            autosavePerformDiscard();
        }
    }

    // 0.8.11: glifos de ALTIFALANTE (+ esfera posicional) dos AudioPlayers
    // — SÓ no editor (em Play nada desenha: só soa)
    // 0.9.6 (G1-3): e NUNCA com overlay aberto — o ícone amarelo do áudio
    // desenhava POR CIMA do Settings (o glifo corre no pass UI, DEPOIS do
    // backdrop modal); com um ecrã cheio aberto, TUDO o que desenha sobre
    // a cena sai do ecrã (a regra das camadas: cena < painéis < modais)
    if (!g_editor.playMode && !g_editor.uiMode && !g_editor.audioMode &&
        !modalOpen) {
        const Mat4 glyphVp =
            Mat4::mul(g_camera.proj(viewRect.w / viewRect.h), g_camera.view());
        g_scene.forEachActive([&](Tic& t) {
            drawAudioGlyph(g_ui, glyphVp, w, h, t, viewRect.w, viewRect.h,
                           viewRect.x, viewRect.y);
        });
    }

    drawToast();

    // 0.9.0 (spec E/K) — PAINEL DE BAIXO: tabs + drawer (Ficheiros/Consola/
    // Animação) + STATUS BAR 24dp ("FPS N · TICs N" — as abreviaturas
    // morreram). Desenhado DEPOIS do viewport/painéis (o drawer cobre o
    // fundo) e ANTES dos overlays (modais por cima de tudo).
    // 0.9.6 (G1-4): ESCONDIDO em ecrãs cheios e com teclado aberto —
    // este bloco corria DEPOIS dos overlays e a barra (drawer + status)
    // desenhava POR CIMA do Settings/Docs/editor e do teclado do renomear
    // (o bug "a barra de baixo aparece com o teclado aberto"). A camada
    // fica: cena < painéis < modais < teclado — a barra pertence aos
    // painéis; com um ecrã cheio ou teclado, ela sai do ecrã.
    if (!editor::fullscreenOverlayOpen(g_editor) && !g_editor.textInput) {
        // 0.9.6.1 (G1-3): FUNDO OPACO na faixa do INSET DE BAIXO (a barra
        // de navegação do sistema) — com o scissor a conter o 3D, esta
        // faixa fica com a cor de fundo da casa (o dono via o grid lá)
        if (g_ui.safeBottom() > 0.0f) {
            g_ui.panel(0.0f, h - g_ui.safeBottom(), w, g_ui.safeBottom(),
                       theme::kTheme.bg);
        }
        // o log da consola = o MESMO tail do engine.log do viewer (120
        // linhas chegam — a consola filra por chips)
        std::vector<std::string> logTail;
        elog::readTail(logTail, 120);
        // PASSO 1 (0.9.6.14): StatusBarData REMOVIDA com a status bar —
        // o «FPS · TICs» vive no canto direito da tab bar; a versão/commit
        // em Settings › Sobre (sctx.git abaixo)
        // 0.10-M (PASSO 4) — o HUD dos blocos no chip «FPS · TICs · bl n/m»
        // (a métrica DO frame que acabou de desenhar — o mesmo g_blockFrame
        // que o log throttled espelha; sem blocos o chip é o de sempre)
        g_bottom.blDrawn = g_blockFrame.drawn;
        g_bottom.blTotal = g_blockFrame.total;
        const editor::bottom::Actions ba = editor::bottom::draw(
            g_ui, g_input, g_editor, g_bottom, g_catalog, logTail,
            static_cast<int>(g_fps + 0.5f), g_scene.count(), g_filesTree);
        if (ba.commandPressed) {
            // 0.9.6.10 (GRUPO UI): o campo de comando da consola abre o
            // teclado da casa (o propósito 9 — o commit corre o comando)
            editor::openTextInput(g_editor, 9, Handle::invalid(), -1, "");
        }
        if (ba.importPressed) {
            // 0.12-C (C-4): o IMPORTAR do estado vazio dos Assets — o MESMO
            // navegador do seletor (a fonte do projeto), aberto na pasta
            // Download (a kImportDirs[0], onde o dono importa de)
            browserOpen(fileapi::kBrowserRoots[1].path);
            g_editor.fileBrowser = true;
            LOGI("editor: importar (Assets vazio) — navegador aberto");
        }
        if (ba.filePick > 0) {
            // card de Ficheiros → aplica ao TIC selecionado (o MESMO
            // dispatch do seletor: menuKind por tipo, pick = i+1 doss files)
            const int pick = ba.filePick;
            if (editor::pickerGuardBlocked(g_scene, g_editor.selected)) {
                g_editor.pickBlockedHint = true;
            } else {
                const editor::TicSnap uBefore =
                    editor::snapTic(g_scene, g_editor.selected);
                const editor::AssetPickOutcome out = editor::applyAssetPick(
                    g_scene, g_editor.selected, ba.filePickKind, pick,
                    g_catalog, makeAssetResolvers(), g_editor.inspTexSlot,
                    g_editor.inspMatIdx);
                if (out.applied) {
                    pushUndo(uBefore, g_scene.get(g_editor.selected));
                }
                if (out.toast[0] != '\0') {
                    showToast(out.toast);
                }
                if (out.log[0] != '\0') {
                    elog::info("%s", out.log);
                }
            }
        }
        if (ba.viewLogPressed) {
            // F4-Z2 (o «Ver log» que exportava): o chip da Consola ABRE o
            // MESMO viewer do menu ⋯ (choice 14) — tail 300 + dumps
            g_editor.logViewer = true;
            g_editor.logViewerJustOpened = true;
            g_logLines.clear();
            elog::readTail(g_logLines, 300);
            refreshLogDumps();
        }
        if (ba.exportPressed) {
            // o MESMO Export do Settings: Downloads/GOneVV/logs (MediaStore)
            // (legado — o chip passou a viewLogPressed; o export do dia a
            // dia vive no viewer com a verificação de baixo)
            int copied = 0;
            if (storage::jniExportLogsToDownloads(&copied) && copied >= 0) {
                showToast("logs exportados");
                elog::info("logs: exportados %d ficheiro(s) para %s", copied,
                           elog::kDownloadsRelPath);
            } else {
                showToast("export falhou (sem ficheiros? API<29?)");
            }
        }
        if (g_editor.logExportPressed) {
            g_editor.logExportPressed = false;
            // F4-Z2: «Exportar log» COM a verificação da existência do
            // ficheiro — sem engine.log no disco o export morre ANTES do
            // MediaStore com o motivo honesto (o toast antigo escondia a
            // causa: «sem ficheiros? API<29?» não dizia QUAL)
            const std::string logFile =
                std::string(elog::dir()) + "/engine.log";
            FILE* lf = ::fopen(logFile.c_str(), "rb");
            if (lf == nullptr) {
                showToast("export falhou — engine.log não existe");
                elog::warn("logs: export cancelado — %s não existe",
                           logFile.c_str());
            } else {
                ::fclose(lf);
                int copied = 0;
                if (storage::jniExportLogsToDownloads(&copied) &&
                    copied >= 0) {
                    showToast("logs exportados");
                    elog::info("logs: exportados %d ficheiro(s) para %s",
                               copied, elog::kDownloadsRelPath);
                } else {
                    showToast("export falhou (API<29? sem ficheiros?)");
                }
            }
        }
    }

    // 0.9.0 (spec G) + FASE 9 (G1-5): o layout PERSISTE por diferença com
    // DEBOUNCE de 1,5 s — o tick deteta a mudança, agenda e grava UMA vez
    // 1,5 s após a ÚLTIMA alteração (o drag inteiro do drawer = 1 write;
    // o log antigo mostrava 4 writes em ~40 s)
    layoutSaveTick(g_frameDt);

    // 0.7.1: o overlay da transição por cima de TUDO no editor também
    ui::transitionDraw(g_ui, g_sceneTrans, w, h);

    g_ui.endFrame();                       // submete solids + glyphs
    g_lastUiStats = g_renderer.endFrame(); // desenha a UI por cima do 3D
    if (g_ui.auditing()) g_ui.auditEnd();

    // 0.9.0 (spec F) — a captura vem AQUI: o frame JÁ está completo no
    // backbuffer (3D + UI + overlays) e AINDA não passou ao ecrã; lê a
    // VIEWPORT CENTRAL (sem o chrome dos painéis; em Play, o contentRect),
    // crop 16:9 + downsample ≤480 e escreve thumb.png na raiz do projeto.
    captureThumbIfPending(w, h);
    // 0.9.6.5 (GRUPO B): o layout exportado — MESMO ponto (frame completo,
    // antes do swap); lê o backbuffer INTEIRO + o registo do audit.
    layoutDumpIfPending(w, h);
    blackboxCaptureIfPending(w, h);   // F4-Z2: a caixa negra no MESMO ponto seguro

    swapAndWatch();   // 0.12-Z2 F1: o swap TRATADO
    g_input.clearEdges();   // edges já consumidas pela UI/câmara neste frame
    frameEndBookkeeping();   // 1.2.26: o tick do loop conta ESTE frame
}

} // namespace

// ---------------------------------------------------------------------------
// 1.2.4.4 — A INSTALAÇÃO DA PONTE EDITOR↔ENGINE (extraída do android_main):
// o c33_virtual do STRESS de 200 precisa da MESMA fiação SEM duplicar —
// android_main e o harness chamam ESTA função (a única fonte da Host).
// 1.2.28 (R-086): o hook engineLoopDiag da 1.2.26 SAIU (o anel
// EngineLoopDiag foi revertido com o resto do caminho crítico).
// ---------------------------------------------------------------------------

static void installEditorBridgeHost() {
// ILLUSION 1.0.0 (STAGE 1) — A INSTALAÇÃO DA PONTE EDITOR↔ENGINE: a UI
// Compose reconstruída fala com a engine SÓ por aqui (comandos
// assíncronos + snapshots — o contrato no editor-bridge/EditorBridge.h).
// Os ponteiros de AÇÃO apontam às MESMAS funções que os botões C++
// chamam (createTicUndoable/enterPlayMode/…); o storage vem por FUNÇÃO
// (o unique_ptr troca entre projetos — um ponteiro cru ficaria velho);
// os toques da zona do viewport da Compose injetam no MESMO InputState
// (os hooks inject* de teste — o mesmo caminho puro do AInputQueue).
    bridge::Host bh;
    bh.scene = &g_scene;
    bh.voni = &g_voni;
    bh.selected = &g_editor.selected;
    bh.playMode = &g_editor.playMode;
    bh.paused = &g_editor.paused;
    bh.fps = &g_fps;
    g_viewportRenderMode = 100; // the active app preferences are synced by the bridge
    bh.viewportRenderMode = &g_viewportRenderMode;
    bh.viewportRenderMeter = &g_viewportRenderMeter;
    bh.drawStats = &g_st3dLast;
    bh.authoredLightingEnabled = &g_authoredLightingEnabled;
    bh.authoredLightingCpuMs = &g_authoredLightingCpuMs;
    bh.authoredLightingSubmitted = &g_authoredLightingSubmitted;
    bh.projectName = [] { return g_project.name.c_str(); };
    bh.activeScene = [] {
        const std::string* p = g_project.activeScenePath();
        return p ? p->c_str() : "";
    };
    bh.storage = [] { return g_storage.get(); };
    bh.importActive = &g_importJob.active;
    bh.importBytesDone = &g_importJob.bytesDone;
    bh.importBytesTotal = &g_importJob.bytesTotal;
    bh.enterPlay = [] { enterPlayMode(); };
    bh.leavePlay = [] { leavePlayMode(); };
    bh.setPaused = [](bool p) { g_editor.paused = p; };
    // 1.2.29 — A JANELA DE PLAY: a proporção das Definições do Projecto.
    // O set valida pela tabela playwin (fora dela = RECUSA com false —
    // a bridge loga e o snapshot publica o valor REAL), aplica no
    // átomico e PERSISTE no settings.goni do projeto (o MESMO sítio do
    // keepSource/texPerfil; sem storage = aplica em memória e diz OK —
    // a sessão sem projeto não perde a escolha por um detalhe de I/O).
    bh.setPlayAspect = [](const char* label) -> bool {
        const i32 id = playwin::aspectId(label);
        if (std::strcmp(label, "auto") != 0 && id == 0) {
            return false;   // fora da tabela — a recusa honesta
        }
        g_playAspect.store(id, std::memory_order_relaxed);
        saveProjectSettings();
        elog::info("play: proporção da janela = %s (id %d)",
                   playwin::aspectLabel(id), static_cast<int>(id));
        return true;
    };
    bh.playAspectLabel = [] {
        return playwin::aspectLabel(
            g_playAspect.load(std::memory_order_relaxed));
    };
    // 1.3.5 — A CÂMARA DE JOGO existe? (o print do dono: «Sem câmara
    // activa: aviso claro»): o snapshot "play.camera" publica se a cena
    // TEM um TIC de câmara ATIVO — a janela de Play avisa quando não tem
    // (o jogo corre com a câmara do EDITOR por fallback, e o dono tem de
    // SABER disso, não adivinhá-lo pelo enquadramento estranho).
    bh.playHasCamera = [] {
        return g_editor.playMode
            ? findActiveCameraTic(g_scene) != nullptr
            : false;   // fora do Play o campo é false (não é da UI)
    };
    bh.createTicPreset = [](const char* preset) {
        // 1.1.0 — o especial «Camera» (o MESMO caminho do choice==5 do
        // plusMenu C++: TIC+Transform+CameraComp+setOnlyActiveCamera; a
        // 1.0.0 mandava «Camera» a um presetName inexistente e o comando
        // morria em silêncio — o bug da «Câmara» que não criava)
        if (std::strcmp(preset, "Camera") == 0) {
            const Handle hnew = g_scene.create("Camera");
            Tic* ct = g_scene.get(hnew);
            if (!ct) {
                return Handle::invalid();
            }
            ct->addComponent<Transform3D>();
            if (ct->addComponent<CameraComp>()) {
                setOnlyActiveCamera(g_scene, hnew);
            }
            editor::selectTic(g_editor, hnew);
            showToast("Câmara criada (ativa)");
            return hnew;
        }
        // 1.2.24 (Bloco E · o pedido do dono: «os TICs novos com nomes em
        // inglês»): os ALIASES HISTÓRICOS — os nomes PT de 1.2.8..1.2.12
        // continuam a CRIAR (os projectos/scripts/tests antigos não
        // partem); o TIC nasce com o nome NOVO inglês (a FONTE ÚNICA é o
        // presetName — o alias só resolve o KIND)
        static const struct { const char* alias; PresetKind kind; }
            kAliases[] = {
                {"Terreno", PresetKind::Terreno},
                {"Corda", PresetKind::Rope},
                {"Agua", PresetKind::Agua},
                {"Vegetacao", PresetKind::Vegetacao},
                {"Dialogo", PresetKind::Dialogo},
            };
        for (const auto& a : kAliases) {
            if (std::strcmp(preset, a.alias) == 0) {
                return createTicUndoable(a.kind);
            }
        }
        for (u32 k = 0; k < static_cast<u32>(PresetKind::Count); ++k) {
            if (std::strcmp(presetName(static_cast<PresetKind>(k)),
                            preset) == 0) {
                return createTicUndoable(static_cast<PresetKind>(k));
            }
        }
        elog::error("bridge: preset desconhecido '%s'", preset);
        return Handle::invalid();
    };
    bh.deleteTic = [](Handle h) {
        Tic* t = g_scene.get(h);
        if (!t) {
            return false;
        }
        // o MESMO undo do delete do menu C++ (before=TIC, after=vazio)
        const editor::TicSnap gone = editor::snapTic(g_scene, t->handle);
        editor::TicSnap empty;
        g_undo.push(gone, empty, t->handle);
        g_scene.destroy(h);
        if (g_editor.selected == h) {
            editor::clearSelection(g_editor);
        }
        return true;
    };
    bh.renameTic = [](Handle h, const char* name) {
        Tic* t = g_scene.get(h);
        if (!t || !name || !name[0]) {
            return false;
        }
        t->name = name;   // o mesmo campo que o teclado in-app escreve
        return true;
    };
    bh.startImport = [](const char* absPath, const char* safeName) {
        if (!g_storage || !absPath || !absPath[0] || !safeName) {
            return false;
        }
        // O browser clássico devolve "pode fechar", mesmo se não
        // importou. A bridge precisa do resultado do arranque real.
        fileapi::DirEntry e;
        e.name = safeName;
        e.path = absPath;
        e.isDir = false;
        e.kind = fileapi::kindOfExtension(absPath);
        if (!fileapi::isFile(e.path)) return false;
        if (e.kind == 'a') return browserExtractArchive(e);
        if (e.kind == 's') return browserImportAudio(e);
        return e.kind != 0 && importJobStart(e);
    };
    bh.refreshCatalog = [] { refreshCatalog(); };
    bh.touchDown = [](f32 x, f32 y, i32 pid) {
        handleTouch(TouchAction::Down, x, y, pid);
    };
    bh.touchMove = [](f32 x, f32 y, i32 pid) {
        handleTouch(TouchAction::Move, x, y, pid);
    };
    bh.touchUp = [](f32 x, f32 y, i32 pid) {
        handleTouch(TouchAction::Up, x, y, pid);
    };
    bh.touchCancel = [](f32 x, f32 y, i32 pid) {
        handleTouch(TouchAction::Cancel, x, y, pid);
    };
    bh.gizmoMode = [] { return g_gizmoMode.mode; };
    bh.setGizmoMode = [](int m) {
        // 1.2.10: aceita o SELECIONAR (3) — o gizmo desliga (o toque é só
        // pick); o clamp dos modos de DESENHO continua 0..2 no feed/draw
        if (m >= 0 && m <= editor::toolbar::kGizmoModeSelect) {
            g_gizmoMode.mode = m;
        }
    };
    bh.resetCamera = [] { cameraResetToDefault("bridge"); };
    // 1.2.10 (FASE 3.2) — AS CAMADAS DO VIEWPORT (os masks do gldbg; o
    // contrato é o MESMO dos toggles de debug: master ON + a camada em
    // causa — session-only, nunca serializado)
    bh.viewportLayer = [](const char* layer, bool* outOn) -> bool {
        if (std::strcmp(layer, "grid") == 0) {
            if (outOn) *outOn = !gldbg::g_masks.master || gldbg::g_masks.grid;
            return true;
        }
        if (std::strcmp(layer, "gizmos") == 0) {
            if (outOn) *outOn = !gldbg::g_masks.master || gldbg::g_masks.gizmos;
            return true;
        }
        if (std::strcmp(layer, "colliders") == 0) {
            if (outOn) *outOn = g_showColliders;
            return true;
        }
        // 1.3.0 — A CAMADA «icons» (os glifos de editor: o altifalante do
        // Som + o losango dos TICs de campo; o MESMO modelo session-only
        // do colliders — default ON, a pref persiste na UI Compose)
        if (std::strcmp(layer, "icons") == 0) {
            if (outOn) *outOn = g_showIcons;
            return true;
        }
        // 1.3.5 — A CAMADA «playGrid»: a grelha DENTRO do Play (o toggle
        // explícito do chrome da janela; default OFF — o print do dono
        // 1.3.4 «a grelha à volta do jogo» morre AQUI). Session-only.
        if (std::strcmp(layer, "playGrid") == 0) {
            if (outOn) *outOn = g_playGridOn;
            return true;
        }
        return false;
    };
    bh.setViewportLayer = [](const char* layer, bool on) -> bool {
        if (std::strcmp(layer, "grid") == 0) {
            gldbg::g_masks.master = true;
            gldbg::g_masks.grid = on;
            elog::info("bridge: camada 'grid' = %s (session)", on ? "on" : "off");
            return true;
        }
        if (std::strcmp(layer, "gizmos") == 0) {
            gldbg::g_masks.master = true;
            gldbg::g_masks.gizmos = on;
            elog::info("bridge: camada 'gizmos' = %s (session)",
                       on ? "on" : "off");
            return true;
        }
        if (std::strcmp(layer, "colliders") == 0) {
            // 1.2.31: OS COLISORES VISÍVEIS — o toggle da barra do
            // viewport (session na engine; o DEFAULT e a persistência
            // são da UI Compose — o botão grava a pref e empurra AQUI)
            g_showColliders = on;
            elog::info("bridge: camada 'colliders' = %s (session)",
                       on ? "on" : "off");
            return true;
        }
        // 1.3.0 — A CAMADA «icons» (o MESMO modelo do colliders)
        if (std::strcmp(layer, "icons") == 0) {
            g_showIcons = on;
            elog::info("bridge: camada 'icons' = %s (session)",
                       on ? "on" : "off");
            return true;
        }
        // 1.3.5 — A CAMADA «playGrid» (a grelha EM Play; default OFF — o
        // jogo é o dono do ecrã; o chrome da janela liga-a se o dono quiser)
        if (std::strcmp(layer, "playGrid") == 0) {
            g_playGridOn = on;
            elog::info("bridge: camada 'playGrid' = %s (session)",
                       on ? "on" : "off");
            return true;
        }
        return false;
    };
    // 1.2.11 (FASE 4 · o Canva): criar elementos de UI pela bridge — o
    // MESMO caminho do «+» do editor C++ (ensureUiRoot + uiAddTree* com
    // os defaults da FONTE ÚNICA; o novo TIC fica SELECIONADO — o
    // uiAddTree* selecciona e o handle volta para o Canva)
    bh.uiAddElement = [](const char* kind) -> u64 {
        if (!kind || !kind[0]) return 0;
        const std::string k = kind;
        const f32 sw = g_ui.safeArea().left + g_ui.contentWidthPx() +
                       g_ui.safeArea().right;
        const f32 sh = g_ui.safeArea().top + g_ui.contentHeightPx() +
                       g_ui.safeArea().bottom;
        bool ok = false;
        if (k == "joystick") {
            ok = editor::uiAddTreeJoystick(g_scene, g_editor);
        } else {
            // o nome canónico do ELEMENTO (o vocabulário do .goni) → o
            // kind 0..13 do uiAddTreeElement (Panel..ScrollVert + os
            // widgets de valor 1.2.22: slider/toggle/healthbar)
            u32 elemKind = 0;
            bool known = true;
            if (k == "panel") elemKind = 0;
            else if (k == "label") elemKind = 1;
            else if (k == "button") elemKind = 2;
            else if (k == "image") elemKind = 3;
            else if (k == "menu") elemKind = 4;
            else if (k == "card") elemKind = 5;
            else if (k == "article") elemKind = 6;
            else if (k == "vbox") elemKind = 7;
            else if (k == "hbox") elemKind = 8;
            else if (k == "inputtext") elemKind = 9;
            else if (k == "scrollv") elemKind = 10;
            // 1.2.22 (Bloco C · os widgets de valor)
            else if (k == "slider") elemKind = 11;
            else if (k == "toggle") elemKind = 12;
            else if (k == "healthbar") elemKind = 13;
            else known = false;
            ok = known && editor::uiAddTreeElement(g_scene, g_editor, elemKind,
                                               sw, sh);
        }
        if (!ok) return 0;
        Tic* t = g_scene.get(g_editor.selected);
        return t ? ((static_cast<u64>(t->handle.generation) << 32) |
                    t->handle.index)
                 : 0;
    };
    // 1.2.11 — o PALCO da UI (a resolução do jogo + os insets; a FONTE é
    // a engine — o canvas do Canva desenha NO MESMO espaço do Play)
    // 1.2.29 — A JANELA DE PLAY: com uma PROPORÇÃO escolhida nas
    // Definições do Projecto o palco É o rect com a proporção DELA (o
    // fit ao content — a MESMA matemática do playwin::fit que dimensiona
    // a janela na UI Compose): o Canva edita o jogo COMO ele corre em
    // janela (WYSIWYG de PROPORÇÃO — as âncoras percentuais coincidem);
    // «auto» (o default) mantém o ecrã inteiro de sempre byte a byte.
    // Em PLAY COM JANELA publicada o palco É a janela (o espaço onde a
    // UI de jogo realmente corre — o ScopedScreen).
    bh.uiStage = [](f32* outW, f32* outH, f32* outIns) {
        const safe::Insets& sa = g_ui.safeArea();
        f32 sw = sa.left + g_ui.contentWidthPx() + sa.right;
        f32 sh = sa.top + g_ui.contentHeightPx() + sa.bottom;
        if (g_editor.playMode && g_playWindow.valid &&
            g_playWindow.w > 1.0f && g_playWindow.h > 1.0f) {
            sw = g_playWindow.w;
            sh = g_playWindow.h;
        } else {
            const f32 aspect = playwin::aspectValue(
                g_playAspect.load(std::memory_order_relaxed));
            if (aspect > 0.0f) {
                playwin::fit(aspect, sw, sh, sw, sh);
            }
        }
        if (outW) *outW = sw;
        if (outH) *outH = sh;
        if (outIns) {
            // em janela os insets são ZERO (o espaço é TODO útil); no
            // palco do ecrã os insets do sistema seguem a mandar
            if (g_editor.playMode && g_playWindow.valid) {
                outIns[0] = 0.0f; outIns[1] = 0.0f;
                outIns[2] = 0.0f; outIns[3] = 0.0f;
            } else {
                outIns[0] = sa.left;
                outIns[1] = sa.top;
                outIns[2] = sa.right;
                outIns[3] = sa.bottom;
            }
        }
    };
    // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: a ENGINE desenha
    // (drawUiTreePreview — o MESMO drawElement do Play; + os joysticks do
    // drawTouchControlsAt), LÊ (glReadPixels — o pipeline da thumb) e
    // devolve PNG base64 (a UI Compose BLITA no Canva)
    bh.uiPreviewRender = [](f32 maxW) -> const char* {
        return renderUiPreviewPng(maxW);
    };
    // 1.2.11 (FASE 4 · a aba Áudio): os CLIPES do projeto (o catálogo
    // «audio/*.gi» + os metadados do cache .gi)
    bh.audioClipCount = []() -> u32 {
        return static_cast<u32>(g_audioCatalog.size());
    };
    bh.audioClipInfo = [](u32 i, const char** outRel, f32* outSecs,
                          const char** outCodec) -> bool {
        if (i >= g_audioCatalog.size()) return false;
        const std::string& rel = g_audioCatalog[i];
        if (outRel) *outRel = rel.c_str();
        if (outSecs) {
            const GiClip* clip = audioClipFor(rel);
            *outSecs = clip ? clip->duration() : 0.0f;
        }
        if (outCodec) {
            const GiClip* clip = audioClipFor(rel);
            *outCodec = clip ? giCodecName(clip->codec) : "?";
        }
        return true;
    };
    // o MISTURADOR (o set PERSISTE no manifesto — o settings.audio do F5-A)
    bh.audioBusGain = [](const char* bus, f32* outGain) -> bool {
        u8 busId = 0;
        if (!audioBusFromName(bus ? bus : "", busId)) return false;
        if (outGain) *outGain = g_audioEngine.busGain[busId];
        return true;
    };
    bh.setAudioBusGain = [](const char* bus, f32 gain) -> bool {
        return setAudioBusGainPersist(bus, gain);
    };
    // o PREVIEW (o MESMO caminho do workspace C++: 1 voz, sem loop; o
    // clip "" PARA; o toggle decide a UI pelo preview.clip publicado)
    bh.audioPreview = [](const char* rel) -> bool {
        if (!rel || !rel[0]) {
            audioPreviewStop();
            return true;
        }
        const GiClip* clip = audioClipFor(rel);
        if (!clip) {
            return false;
        }
        audioPreviewStop();   // 1 voz de preview: a nova substitui a velha
        g_audioPreviewVoice = g_audioEngine.play(clip, false, 1.0f, 1.0f);
        g_audioPreviewClip = rel;
        elog::info("audio: preview (bridge) '%s' (%.2fs)", rel,
                   static_cast<double>(clip->duration()));
        return g_audioPreviewVoice >= 0;
    };
    bh.audioPreviewClip = []() -> const char* {
        return g_audioPreviewClip.c_str();
    };
    bh.audioPreviewPos = []() -> f32 {
        return g_audioEngine.voiceProgress(g_audioPreviewVoice);
    };
    // 1.2.19 (Bloco G · a fase de paridade) — O PICKER DE ASSETS do
    // Inspector: a FONTE ÚNICA é o applyAssetPick do seletor C++ (o bind
    // REAL do mesh/textura + o fit 0.8.9 + os 5 slots GTB1 + o undo —
    // o MESMO caminho dos botões; a bridge SÓ ecoa). rel "cube" (kind
    // mesh) = o cubo procedural; rel "" = LIMPAR (o none de 1.ª classe
    // da 0.8.12: o slot sai pelo deferred free do ponto seguro).
    bh.assignAsset = [](Handle tic, const char* kind, u32 slot,
                        const char* rel, char* outMsg,
                        size_t msgCap) -> bool {
        Tic* t = g_scene.get(tic);
        if (t == nullptr) {
            std::snprintf(outMsg, msgCap, "O TIC já não existe na cena.");
            return false;
        }
        if (!t->getComponent<MeshRenderer>()) {
            std::snprintf(outMsg, msgCap,
                          "O TIC '%s' não tem MeshRenderer (o asset aplica-"
                          "se ao componente de malha).",
                          t->name.c_str());
            return false;
        }
        const bool isMesh = std::strcmp(kind, "mesh") == 0;
        const std::vector<std::string>& cat =
            isMesh ? g_catalog.meshes : g_catalog.textures;
        int pick = -1;
        if (rel == nullptr || rel[0] == '\0') {
            pick = 1;   // none — limpa a ref (o MESMO none do seletor C++)
        } else if (isMesh && std::strcmp(rel, "cube") == 0) {
            pick = 2;   // o cubo procedural de sempre
        } else {
            for (size_t i = 0; i < cat.size(); ++i) {
                if (cat[i] == rel) {
                    // o layout do seletor: mesh tem none(1)+cube(2) antes
                    // dos ficheiros (i+3); textura só none(1) antes (i+2)
                    pick = static_cast<int>(i) + (isMesh ? 3 : 2);
                    break;
                }
            }
            if (pick < 0) {
                std::snprintf(outMsg, msgCap,
                              "'%s' não está no catálogo — importe-o na aba "
                              "Assets primeiro.",
                              rel);
                return false;
            }
        }
        const int menuKind = isMesh ? 1 : 2;
        const editor::TicSnap uBefore = editor::snapTic(g_scene, tic);
        const editor::AssetPickOutcome out =
            editor::applyAssetPick(g_scene, tic, menuKind, pick, g_catalog,
                                   makeAssetResolvers(),
                                   isMesh ? 0u : slot);
        if (!out.applied) {
            // o outcome vazio (TIC morto/sem MeshRenderer/pick fora do
            // catálogo) — o estado ANTERIOR fica intacto; a causa no log
            std::snprintf(outMsg, msgCap,
                          "A atribuição não foi aplicada (a causa está no "
                          "engine.log).");
            elog::warn("bridge: assetAssign '%s' ao TIC '%s' — sem efeito",
                       rel ? rel : "(none)", t->name.c_str());
            return false;
        }
        pushUndo(uBefore, g_scene.get(tic));
        elog::info("bridge: assetAssign %s '%s' ao TIC '%s' — %s",
                   isMesh ? "mesh" : "textura",
                   rel != nullptr && rel[0] != '\0' ? rel : "(none)",
                   t->name.c_str(), out.log);
        std::snprintf(outMsg, msgCap, "%s",
                      out.toast[0] != '\0' ? out.toast : "asset aplicado");
        return true;
    };
    // 1.2.19 — o IMPORT do HEIGHTMAP PNG do terreno: lê o staged (o
    // MESMO contrato do src do fsImport), decodifica (loadPng) e aplica
    // à grelha global (applyHeightmap — o resample bilinear com o
    // cinza-médio a 0); undoável (o TicSnap do terreno leva as alturas)
    bh.terrainHeightmap = [](Handle tic, const char* absPath, f32 amp,
                             char* outMsg, size_t msgCap) -> bool {
        Tic* t = g_scene.get(tic);
        if (t == nullptr) {
            std::snprintf(outMsg, msgCap, "O TIC já não existe na cena.");
            return false;
        }
        TerrainComp* ter = t->getComponent<TerrainComp>();
        if (ter == nullptr) {
            std::snprintf(outMsg, msgCap,
                          "O TIC '%s' não é um Terreno (o heightmap aplica-"
                          "se ao componente de terreno).",
                          t->name.c_str());
            return false;
        }
        std::vector<u8> bytes;
        if (!fileapi::readAll(absPath, bytes) || bytes.empty()) {
            std::snprintf(outMsg, msgCap,
                          "O ficheiro não foi lido (o picker ainda o tem?).");
            return false;
        }
        RawImage img;
        std::string perr;
        if (!loadPng(bytes.data(), bytes.size(), img, perr) || !img.ok()) {
            std::snprintf(outMsg, msgCap,
                          "O ficheiro não é um PNG válido%s%s",
                          perr.empty() ? "." : " — ",
                          perr.empty() ? "" : perr.c_str());
            return false;
        }
        // o ANTES da grelha INTEIRA (a pincelada GIGANTE do import: o
        // heightmap toca a patch toda). NOTA do undo: o TicSnap NÃO captura
        // uma grelha PLANA (o flat = vazio do serializer) — o caminho do
        // undo do terreno é o SculptUndoStack (o MESMO das pinceladas da
        // escultura T2; o seq partilhado faz o interleaving honesto com o
        // g_undo dos TICs). Só as ALTURAS (os pesos ficam intocados).
        terrain::SculptGrid antes;
        antes.h = ter->heights;
        ter->applyHeightmap(img.rgba.data(), img.width, img.height, amp);
        terrain::SculptGrid depois;
        depois.h = ter->heights;
        if (!g_sculptUndo.push(tic, t->name.c_str(), 0, 0,
                               ter->gridX() - 1u, ter->gridZ() - 1u,
                               antes, depois)) {
            // a recusa honesta do orçamento (o log conta; o import APLICA)
            elog::warn("terreno: o heightmap ficou SEM undo (orçamento)");
        }
        elog::info("bridge: terrainHeightmap %ux%u (amplitude %.3g) ao TIC "
                   "'%s' — %u vértices re-esculpidos",
                   (unsigned)img.width, (unsigned)img.height,
                   static_cast<double>(amp), t->name.c_str(),
                   (unsigned)(ter->gridX() * ter->gridZ()));
        std::snprintf(outMsg, msgCap,
                      "heightmap %ux%u aplicado (amplitude %.3g)",
                      (unsigned)img.width, (unsigned)img.height,
                      static_cast<double>(amp));
        return true;
    };
    // 1.2.19 — o CATÁLOGO para o picker (a FONTE ÚNICA é o
    // refreshCatalog — a MESMA lista do seletor C++)
    bh.assetCount = [](const char* kind) -> u32 {
        if (kind == nullptr) return 0;
        if (std::strcmp(kind, "mesh") == 0) {
            return static_cast<u32>(g_catalog.meshes.size());
        }
        if (std::strcmp(kind, "texture") == 0) {
            return static_cast<u32>(g_catalog.textures.size());
        }
        return 0;
    };
    bh.assetAt = [](const char* kind, u32 i) -> const char* {
        if (kind == nullptr) return nullptr;
        if (std::strcmp(kind, "mesh") == 0) {
            return i < g_catalog.meshes.size() ? g_catalog.meshes[i].c_str()
                                               : nullptr;
        }
        if (std::strcmp(kind, "texture") == 0) {
            return i < g_catalog.textures.size()
                       ? g_catalog.textures[i].c_str()
                       : nullptr;
        }
        return nullptr;
    };
    // 1.1.0 — UNDO/REDO (o MESMO g_undo dos botões da barra C++; o
    // selectTic acompanha — o MESMO comportamento do ta.undoPressed)
    // fase/terreno T2: o DESFACHER UNIFICADO (TICs + pinceladas — quem
    // sai primeiro é o MAIS RECENTE pelo seq partilhado)
    bh.canUndo = &g_editor.canUndo;
    bh.canRedo = &g_editor.canRedo;
    bh.undo = [] {
        const Handle uh = editorUndoAny();
        if (uh.valid()) {
            editor::selectTic(g_editor, uh);
            showToast("desfeito");
        } else {
            showToast("nada a desfazer");
        }
        return uh;
    };
    bh.redo = [] {
        const Handle rh = editorRedoAny();
        if (rh.valid()) {
            editor::selectTic(g_editor, rh);
            showToast("refeito");
        } else {
            showToast("nada a refazer");
        }
        return rh;
    };
    // 1.1.0 — o DUPLICATE (o deep clone do menu C++: duplicateWithChildren)
    bh.duplicateTic = [](Handle h) {
        if (!g_scene.get(h)) {
            return Handle::invalid();
        }
        g_clipSnap = editor::snapTic(g_scene, h);
        g_clipValid = true;   // o MESMO caminho do botão do viewport
        const Handle dup = editor::duplicateWithChildren(g_scene, h);
        if (dup.valid()) {
            showToast("TIC duplicado");
        }
        return dup;
    };
    // 1.1.0 — o GUARDAR (o MESMO «Guardar cena» do menu ≡: cena+manifesto)
    bh.saveScene = [] {
        if (!g_projectReady || !g_storage) {
            return false;
        }
        const bool ok = g_project.saveActiveScene(*g_storage, g_scene) &&
                        g_project.saveManifest(*g_storage);
        armThumbCapture();
        showToast(ok ? "cena salva" : "falha ao salvar");
        if (ok) {
            // o baseline do dirty do autosave acompanha (o MESMO
            // contrato do autoSaveOnSceneLoaded)
            g_autoLastDump = SceneSerializer::dump(g_scene);
            elog::info("bridge: cena guardada (saveActiveScene+manifesto)");
        } else {
            elog::error("bridge: a gravação FALHOU");
        }
        return ok;
    };
    // 1.1.0 — o REPARENT (o MESMO consumo do drag da hierarquia C++:
    // canReparentTo revalida + reparentTic + undo push; invalid = raiz)
    bh.reparentTic = [](Handle child, Handle parent) {
        if (!g_scene.get(child)) {
            return false;
        }
        if (!editor::canReparentTo(g_scene, child, parent)) {
            showToast("reparent recusado (alvo inválido ou ciclo)");
            return false;
        }
        const editor::TicSnap before = editor::snapTic(g_scene, child);
        if (!editor::reparentTic(g_scene, child, parent)) {
            return false;
        }
        g_undo.push(before, editor::snapTic(g_scene, child), child);
        showToast(parent.valid() ? "reparent concluído" : "TIC movido para a raiz");
        return true;
    };
    // 1.1.0 — o SNAP (o chip [snap: N] da barra C++)
    bh.snapValue = &g_snapValue;
    // 1.2.4.4 — a PROFUNDIDADE dos stacks do undo (os DOIS intercalados:
    // TICs + escultura — a curva do stress e o dump do detector leem-na)
        bh.undoDepth = [] {
            return static_cast<int>(g_undo.count) +
                   static_cast<int>(g_sculptUndo.count());
        };
    // fase/terreno T2 — A ESCULTURA: os params vivem NA ENGINE (o padrão
    // gizmoMode); a toolbar Compose lê o "sculpt" do snapshot e manda o
    // "sculptSet" — a bridge escreve AQUI com as clamps de defesa
    bh.sculpt = &g_sculptParams;
    bh.setSnapValue = [](f32 v) {
        g_snapValue = v < 0.0f ? 0.0f : v;
        elog::info("bridge: snapping %s", g_snapValue > 0.0f ? "ligado" : "desligado");
    };
    // 1.2.28 (R-086 · O BOOT PASSIVO): o hook bootState e o engineLoopDiag
    // da 1.2.26/1.2.27 SAÍRAM da Host — o campo "boot" do snapshot (o
    // mínimo E o completo) nasce dos ATÓMICOS do BootTrace lidos pela
    // PRÓPRIA bridge (o snapshot mínimo na thread do POLL — ver
    // bridge::snapshotCopy; a engine NÃO toma um mutex durante o boot).
    // 1.3.0 (AUDITORIA-TPS §6/§15) — AS CENAS: os MESMOS motores dos
    // menus C++ (nada de semântica nova; os toasts continuam a sair da
    // engine — a UI Compose correlaciona pelo eco fs). O retorno é o
    // efeito OBSERVÁVEL (a lista/ativa mudaram) — as funções de motor
    // são void com toast, o observável é honesto e barato.
    bh.sceneCount = []() -> u32 {
        return g_projectReady ? static_cast<u32>(g_project.scenes.size()) : 0u;
    };
    bh.sceneAt = [](u32 i, const char** outRel) -> bool {
        if (!g_projectReady || i >= g_project.scenes.size()) return false;
        if (outRel) *outRel = g_project.scenes[i].c_str();
        return true;
    };
    bh.activeSceneIndex = []() -> u32 {
        return g_projectReady ? g_project.activeScene : 0u;
    };
    bh.sceneCreate = [](const char* name) -> bool {
        if (!g_projectReady || !g_storage || !name || !name[0]) return false;
        const u32 before = static_cast<u32>(g_project.scenes.size());
        createSceneNamed(name);   // guarda a atual + cria + ativa + manifesto
        return static_cast<u32>(g_project.scenes.size()) > before;
    };
    bh.sceneRename = [](u32 idx, const char* name) -> bool {
        if (!g_projectReady || !g_storage || !name || !name[0]) return false;
        if (idx >= g_project.scenes.size()) return false;
        const std::string before = g_project.scenes[idx];
        renameSceneInProject(idx, name);   // copia→escreve→remove o velho
        return g_project.scenes[idx] != before;
    };
    bh.sceneDuplicate = [](u32 idx) -> bool {
        if (!g_projectReady || !g_storage) return false;
        if (idx >= g_project.scenes.size()) return false;
        const u32 before = static_cast<u32>(g_project.scenes.size());
        duplicateSceneInProject(idx);   // «main.001» SEM roubar o foco
        return static_cast<u32>(g_project.scenes.size()) > before;
    };
    bh.sceneDelete = [](u32 idx) -> bool {
        if (!g_projectReady || !g_storage) return false;
        if (idx >= g_project.scenes.size()) return false;
        const u32 before = static_cast<u32>(g_project.scenes.size());
        deleteSceneInProject(idx);   // recusa a ATIVA (toasts da engine)
        return static_cast<u32>(g_project.scenes.size()) < before;
    };
    bh.sceneSwitch = [](u32 idx) -> bool {
        if (!g_projectReady || !g_storage) return false;
        if (idx >= g_project.scenes.size() || idx == g_project.activeScene) {
            return false;
        }
        doSwitchScene(idx);   // GRAVA a cena atual ANTES (nada se perde)
        return g_project.activeScene == idx;
    };
    // 1.3.0 (AUDITORIA-TPS §0.3) — O DIÁLOGO DO AUTO-SAVE na bridge: o
    // pedido é o g_editor.autoAsk (armado 1× no boot pelo decide()); as
    // escolhas chamam o MESMO núcleo do diálogo C++ (as funções novas
    // partilhadas — zero cópia de lógica)
    bh.autosaveAskActive = [] { return g_editor.autoAsk; };
    bh.autosaveRecover = [] { return autosavePerformRecovery(); };
    bh.autosaveDiscard = [] { autosavePerformDiscard(); };
    // 1.3.2 (AUDITORIA-TPS §0 · PARTE C) — A PARIDADE DO EDITOR C++: os
    // MESMOS caminhos dos menus C++ (o toast vive DENTRO de cada função —
    // o padrão da casa desde a 1.1.0); os PONTEIROS de estado publicam o
    // eco no snapshot (o padrão do snapValue).
    bh.alignCamToView = [](char* msg, size_t cap) -> bool {
        (void)msg;
        (void)cap;   // o texto é do TOAST (o MESMO do ch==5 do ⋮ do C++)
        Tic* t = g_scene.get(g_editor.selected);
        Transform3D* tr = t ? t->getComponent<Transform3D>() : nullptr;
        if (!t || !tr) {
            showToast("seleciona um TIC com transform (a câmara)");
            return false;
        }
        camgizmo::alignToView(*tr, g_camera);
        showToast("câmara alinhada à vista");
        elog::info("editor: câmara '%s' alinhada à vista (bridge)",
                   t->name.c_str());
        return true;
    };
    // a MÃOZINHA: o g_editor.panMode é o gate do updateCameraOrbit (o
    // toque do buraco JÁ chega lá pela bridge — faltava o interruptor)
    bh.setPanMode = [](bool on) { g_editor.panMode = on; };
    bh.panMode = &g_editor.panMode;
    // o COLAR do clipboard (o choice 11 do menu ≡: pasteAsNew + o undo
    // DENTRO; o clipboard arma-se no duplicateTic — o contrato do C++)
    bh.pasteTic = []() -> Handle {
        if (!g_clipValid) {
            showToast("nada para colar (duplica um TIC primeiro)");
            return Handle::invalid();
        }
        const editor::TicSnap before;   // vazio = criação (o MESMO do menu)
        const Handle h = editor::pasteAsNew(g_scene, g_clipSnap);
        if (h.valid()) {
            g_undo.push(before, editor::snapTic(g_scene, h), h);
            editor::selectTic(g_editor, h);
            showToast("TIC colado");
        }
        return h;
    };
    bh.clipArmed = &g_clipValid;
    // o HDRI pela bridge (o NÚCLEO PARTILHADO do browserImportHdri — o
    // MESMO código nos DOIS caminhos; o staged do picker SAF chega por
    // src ABSOLUTO, o contrato do terrainHeightmap/fsImport)
    bh.envHdri = [](Handle tic, const char* src, char* msg,
                    size_t cap) -> bool {
        Tic* t = g_scene.get(tic);
        Environment* env = t ? t->getComponent<Environment>() : nullptr;
        if (!t || !env) {
            std::snprintf(msg, cap, "seleciona um TIC WorldEnvironment");
            return false;
        }
        std::vector<u8> bytes;
        if (!fileapi::readAll(src, bytes) || bytes.empty()) {
            std::snprintf(msg, cap, "leitura falhou (causa no engine.log)");
            elog::error("environment: leitura do HDRI '%s' FALHOU (bridge)",
                        src);
            return false;
        }
        const char* slash = std::strrchr(src, '/');
        const char* base = slash ? slash + 1 : src;
        return hdriImportApply(*env, *t, base, src, bytes, msg, cap);
    };
    bridge::install(bh);
}

// ---------------------------------------------------------------------------
// 1.2.28 (R-086 · O WATCHDOG SAIU): o watchdog do boot da 1.2.26/1.2.27
// (TERM+INIT SINTÉTICO + teto de retries) foi REVERTIDO — a regra do
// hotfix: o caminho crítico do arranque volta ao nível da 1.2.25, SEM
// NADA que possa re-entrar no ciclo de lifecycle por conta própria. O
// diagnóstico da falha fica PASSIVO (os marcadores BOOT n/N no log, o
// boot-trace.txt, o átomico fail — a UI mostra o passo/motivo); o dono
// recomeça À MÃO (sair e voltar a entrar — o INIT REAL do sistema).
// ---------------------------------------------------------------------------

void android_main(android_app* app) {
    g_bootTime = nowSeconds();   // 0.12-Z F0: os timestamps de lifecycle
    glResourcesRegister();       // 0.12-Z F1: as camadas do gestor, UMA vez
    // F5.1-hotfix: log DUPLO (logcat + ficheiro) desde a 1ª linha.
    // O boot ainda não tem os paths da activity? O elog usa o fallback
    // android (Android/data/vv.goni/files/logs) — JNI_OnLoad já escreveu
    // 0.8.12 — a linha de VERSÃO do arranque é o BANNER da identidade
    // (boot: G.One VV <versão> versionCode <N> sha256 <…> git <…>) — vem
    // da JNI (build_info.txt que o CI escreve em 2 passes); o banner
    // com a changelog da campanha segue-se para o dono ler no log viewer.
    elog::info("G.One VV 0.9.0 — EDITOR POLISH + DESIGN SYSTEM (spec A-M): "
               "tabela de tokens + 49 ícones outline + hierarquia com "
               "ícones de tipo/pesquisa/multi-seleção + inspector com "
               "secções colapsáveis e caixas X/Y/Z 48dp + top bar 56/tab "
               "bar 48 com underline accent + viewport com stack "
               "undo/redo/save/dup/paste e toolbar rotulada + painel de "
               "baixo com Ficheiros/Consola/Animação e drawer 240 + status "
               "24dp + MENU/CENAS ancorados com scrim + página de Settings "
               "com secções e imersivo + toasts bottom-center + undo/redo "
               "por snapshot + miniaturas de projeto PNG no save + layout "
               "persistente (layout.json)");
    {
        const char* root0 = app->activity
            ? (app->activity->externalDataPath ? app->activity->externalDataPath
                                               : app->activity->internalDataPath)
            : nullptr;
        if (root0) {
            static char logsDir[512];
            std::snprintf(logsDir, sizeof(logsDir), "%s/logs", root0);
            elog::init(logsDir);
        }
    }
    // F5.1-hotfix: crash dump PERMANENTE (todas as builds) — SIGSEGV/ABRT/
    // BUS/FPE → crash-<ts>.dump legível (função+offset) no MESMO diretório
    // do engine.log; o dump também é marcado no log ("CRASH …").
    vv::crash::install(elog::dir());
    elog::info("logs: %s (ativo=%d)", elog::dir()[0] ? elog::dir() : "<só-logcat>",
               elog::active() ? 1 : 0);

    // 1.2.28 (R-086 · O TRAÇO PASSIVO): o boot-trace.txt abre AQUI — UMA
    // linha fina por passo do arranque (fwrite+fflush; a engine é a ÚNICA
    // escritora — zero mutex). Se o processo morrer a meio do boot, o
    // ficheiro diz a verdade até ao último passo escrito.
    boottrace::begin(buildinfo::g_version);
    boottrace::setStep(boottrace::kStepPre);

    // 0.9.6.1 (PASSO 0 · R-018): a DENSIDADE do device (DisplayMetrics.
    // density == AConfiguration_getDensity/160) entra ANTES de qualquer
    // layout — era a origem do bug das medidas dp desenhadas como px. O
    // harness/testes ficam a 1.0 (o stub devolve 160) e o c33_virtual prova
    // o mecanismo com 2.0 injetados (FASE 12.10).
    {
        const i32 dpi = app->config ? AConfiguration_getDensity(app->config)
                                    : ACONFIGURATION_DENSITY_DEFAULT;
        const f32 dens =
            static_cast<f32>(dpi > 0 ? dpi : ACONFIGURATION_DENSITY_DEFAULT) /
            160.0f;
        theme::setDensity(dens);
        editor::applyDensity();
        elog::info("display: densidade %.3f (dpi %d/160) aplicada ao "
                   "layout (dp real — R-018)",
                   (double)theme::g_density, (int)dpi);
        // 0.9.6.18 (HOTFIX D4a): a FONTE do locale para a tabela
        // localizada (ui/Strings.h) — AConfiguration_getLanguage no MESMO
        // ponto da densidade; o default é PT (a língua base da casa)
        {
            char lang[4] = {0, 0, 0, 0};
            if (app->config) {
                AConfiguration_getLanguage(app->config, lang);
            }
            strings::setLocale(lang);
            elog::info("display: locale '%s' — a tabela localizada serve "
                       "«%s»",
                       strings::locale(),
                       strings::tr(strings::Key::SettingsTitle));
        }
    }

    // 0.8.11: o callback do backend puxa o MISTURADOR (instala 1× — o
    // g_mix do AudioOut aponta para o AudioEngine global)
    vv::audioout::setMixFn([](f32* out, u32 frames, u32 ch, u32 rate) {
        g_audioEngine.mix(out, frames, ch, rate);
    });
#ifdef __ANDROID__
    // a VM do glue alimenta o fallback AudioTrack (JNI) e a GRAVAÇÃO
    // (AudioRecord) — as threads de áudio nascem desanexadas
    vv::audioout::setVm(app->activity->vm);
    g_audioVm = app->activity->vm;
#endif

    // 0.8.10 — BANNER DE VERSÃO no boot log (a identidade da build —
    // versionCode/git/sha — é a 1ª linha que o log viewer mostra)
    elog::info("%s", vv::buildinfo::banner().c_str());

    // 0.6.7 — REENTRADA do android_main: a lib goni_vv fica CARREGADA no
    // processo (o static init NÃO volta a correr) e uma NOVA VvActivity
    // (reentrar no editor depois de "Sair para projetos") arranca ESTE
    // android_main PELA 2ª VEZ — os globais estáticos trazem o estado da
    // sessão anterior. Reset de TODO o estado de editor/cena/play/input:
    //   • os recursos GL já foram destruídos no TERM_WINDOW (0.6.7-a) —
    //     nada aqui toca em GL;
    //   • os storages/projeto são remontados ABAIXO (slot do gestor ou
    //     fallback app-private) — os unique_ptr substituem os antigos;
    //   • TickGroups É esvaziado: sem isto, a física seria registada 2× e
    //     daria DOIS passos por frame;
    //   • g_windowInits/g_windowTerms NÃO são resetados — são contadores
    //     do PROCESSO (o INIT_WINDOW da reentrada loga "contexto
    //     RE-CRIADO", que é a verdade).
    if (g_windowInits > 0 || g_windowTerms > 0) {
        elog::info("lifecycle: REENTRADA do android_main (janelas anteriores: "
                   "%u init(s), %u term(s)) — reset do estado de editor",
                   g_windowInits, g_windowTerms);
    }
    g_systems.clear();
    // GCC 13.3 do runner (ubuntu-24.04) tem um ICE em gimple_add_tmp_var
    // com o temporário prvalue braced — a variável nomeada aplica os
    // mesmos NSDMIs e copia; inclui playMode = false (0.6.8) e
    // uiMode/seleção de elemento (0.7.0)
    editor::EditorState editorFresh;
    g_editor = editorFresh;
    g_timeline = timeline::State{};   // 0.8.0: scrub/keys/preview da sessão anterior não vingam
    g_animSystem.enabled = false;    // 0.8.0: idem física (gate fechado)
    g_playSnap = PlaySnapshot{};
    g_playUi = PlayUiPress{};   // 0.7.0: nenhum on-click de UI armado
    g_sceneTrans = ui::SceneTransition{};   // 0.7.1: transição morta
    g_sceneTransIdx = 0xFFFFFFFFu;
    g_browser = FileBrowserState{};   // 0.7.2: browser fechado
    g_applyAsk = ApplyAskState{};
    g_scene.clear();
    g_primOwners.clear();   // 0.8.10: TERM_WINDOW já destruiu (ids=0, no-op)
    g_primGrave.clear();
    g_input.resetAll();
    g_viewportTouches.reset();
    for (auto& samples : g_receivedViewportTouch) {
        for (auto& sample : samples) sample = {};
    }
    g_project = Project{};
    g_projectReady = false;
    g_prevAssetMenu = 0;
    g_catalog.meshes.clear();
    g_catalog.textures.clear();
    g_importCands.clear();
    g_logLines.clear();
    g_logDumps.clear();
    g_toast[0] = '\0';
    g_toastT = 0.0f;
    g_lastUiStats = DrawStats{};
    g_orbit = editor::OrbitState{};
    g_texCache.reset();       // referenciam o storage antigo — libertados
    g_pipeline.reset();        // ANTES dele (remontados quando houver storage)
    thumbJobWait();   // 0.9.6.18 (D7): o worker nunca sobrevive ao storage
    g_storage.reset();   // o antigo é destruído; remontado abaixo

    // F5-A: storage do projeto — F5.4: GESTOR DE PROJETOS. O arranque
    // ESPERE (até 3s) pelo projeto escolhido no ecrã inicial: a VvActivity
    // empurra em nativeOpenProject (extras do Intent) → ProjectSlot.
    // Chegou + handshake OK → SafStorage sobre a pasta SAF (a estrutura
    // project.goni/scenes/meshes/textures é criada por openOrCreate).
    // Sem projeto SAF → fallback app-private (comportamento 0.6.x).
    {
        const char* root = nullptr;
        const bool isExternal = app->activity &&
                                app->activity->externalDataPath != nullptr;
        if (app->activity) {
            root = app->activity->externalDataPath
                       ? app->activity->externalDataPath
                       : app->activity->internalDataPath;
        }
        // F5.2 (item 5): BOOT SELF-CHECK — o resultado do mapeamento
        // (getExternalFilesDir null?) e o errno de cada fopen/opendir
        // falhado ficam no engine.log ANTES de qualquer I/O pesado.
        fileapi::logStorageSelfCheck(root, isExternal);

        elog::info("storage: à espera do projeto do gestor (ProjectSlot, "
                   "timeout 3000ms)");
        storage::ProjectRequest req;
        bool safReady = false;
        if (storage::projectSlot().waitFor(&req, 3000)) {
            if (storage::handshakeOk()) {
                g_storage = std::make_unique<SafStorage>(storage::jniSafIo(),
                                                         req.treeUri);
                if (Project::openOrCreate(*g_storage, req.name, g_project, req.starter)) {
                    safReady = true;
                    g_projectReady = g_project.activeScenePath() != nullptr;
                    elog::info("projeto: '%s' pronto (SAF) — %u cena(s), "
                               "ativa=%s",
                               g_project.name.c_str(),
                               (unsigned)g_project.scenes.size(),
                               g_projectReady
                                   ? g_project.activeScenePath()->c_str()
                                   : "-");
                } else {
                    elog::error("projeto: '%s' SAF inutilizável — fallback "
                                "app-private",
                                req.name.c_str());
                    thumbJobWait();   // 0.9.6.18 (D7): o worker não sobrevive
                    g_storage.reset();
                }
            } else {
                elog::error("storage: projeto '%s' recebido mas ponte Java "
                            "indisponível (handshake) — modo app-private",
                            req.name.c_str());
            }
        } else {
            elog::info("storage: sem projeto SAF no arranque (timeout ou "
                       "lançamento direto) — modo app-private");
        }

        if (!safReady) {
            if (root) {
                g_storage = std::make_unique<FsStorage>(root);
                // F5.2: ponte Java (janela de permissões + retorno + export logs)
                storage::setHandler(&onStorageResult, nullptr);
                if (Project::openOrCreate(*g_storage, "projeto", g_project)) {
                    g_projectReady = g_project.activeScenePath() != nullptr;
                    elog::info("projeto: '%s' pronto em %s (%u cena(s), "
                               "ativa=%s)",
                               g_project.name.c_str(), root,
                               (unsigned)g_project.scenes.size(),
                               g_projectReady
                                   ? g_project.activeScenePath()->c_str()
                                   : "-");
                } else {
                    elog::error("projeto: storage inutilizável em %s — editor "
                                "sem persistência", root);
                }
            } else {
                elog::error("projeto: sem externalDataPath/internalDataPath — "
                            "editor sem persistência");
            }
        } else {
            // F5.2: ponte Java (janela de permissões + retorno + export logs)
            storage::setHandler(&onStorageResult, nullptr);
        }
        if (g_storage) {
            // F5.1-A: cache/pipeline vivem enquanto o storage viver
            g_texCache = std::make_unique<TextureCache>(*g_storage);
            g_pipeline = std::make_unique<TexturePipeline>(g_hwCompressor,
                                                           *g_texCache);
            // 0.12-A (A-2): o catálogo + a árvore res:// nascerão com o
            // projeto PRONTO (antes, o 1.º preenchimento só ocorria ao abrir
            // um seletor/import — o drawer Ficheiros mostrava «0 cena(s)»
            // e o Assets «sem ficheiros» com modelo importado de sessões
            // anteriores; o mesmo gap que o pin ficheiros_conta_cenas trava)
            refreshCatalog();
        }
        // F5.2: estado da permissão NO ARRANQUE (o Settings mostra o modo;
        // API < 30 → sem suporte → app-private sem nunca pedir).
        // F5.3: o estado do HANDSHAKE entra na mesma linha — se a ponte
        // Java estiver morta, o log diz "handshake=0" (a causa real) em vez
        // de sugerir que o sistema é que não suporta All Files Access.
        {
            bool mgr = false;
            const bool supported = storage::jniStorageApiSupported(&mgr);
            g_perm.setMode(storage::resolveMode(supported, mgr));
            elog::info("storage: All Files Access — handshake=%d supported=%d "
                       "manager=%d → modo %s",
                       storage::handshakeOk() ? 1 : 0,
                       supported ? 1 : 0, mgr ? 1 : 0,
                       storage::modeLabel(g_perm.mode()));
            // F5.5: granted=1/0 da transição de BOOT (a 1ª linha do
            // all-files que o log viewer mostra num arranque frio)
            logAllFilesGranted(supported && mgr, "boot", /*force=*/true);
        }
        // [boot 2/6] storage — passo crítico do arranque (ficheiro legível
        // no device: se o boot morrer aqui, o dono vê exatamente onde)
        // 1.2.28 (R-086): o marcador passivo (boot-trace.txt + átomicos —
        // o passo 2 publica-se ANTES da janela existir; o fail do storage
        // NÃO é fatal: o editor segue sem persistência)
        bootMark(2, "storage (projeto)", g_storage != nullptr,
                 "sem storage — o editor segue sem persistência");
        elog::info("[boot 2/6] storage %s (origem=%s, modo=%s)",
                   g_storage ? "OK" : "FALHOU",
                   safReady ? "SAF (pasta escolhida)"
                            : (app->activity && app->activity->externalDataPath
                                   ? "app-private (external)"
                                   : "app-private (internal)"),
                   storage::modeLabel(g_perm.mode()));
    }

    // F3/F4: systems do engine (ordem interna ao grupo = registo)
    // 0.8.0 (F7): a ANIMAÇÃO registra ANTES do TransformSystem — escreve
    // pos/rot/scale (updateWorld já no apply); o Transform reconfirma o
    // cache no mesmo passo (nunca vê dados meio-escritos)
    g_systems.add(TickGroup::Update, &g_animSystem);
    g_systems.add(TickGroup::Update, &g_voni);   // 0.9.2: scripts ANTES do
    // transform cache (move() reflete no world do MESMO passo)
    voniInstallHooks();   // 0.9.2: transition.for + nome da cena atual
    g_systems.add(TickGroup::Update, &g_transformSystem);
    g_systems.add(TickGroup::Physics, &g_physics);   // entre Update e PostUpdate
    elog::info("[boot 5/6] physics OK (tickgroups Update+Physics registados; "
               "animação no Update antes do transform)");
    bootMark(5, "sistemas (physics/tickgroups)", true);

    app->onAppCmd = onAppCmd;
    app->onInputEvent = onInputEvent;

    // ILLUSION 1.0.0 (STAGE 1) — a ponte editor↔engine: a MESMA instalação
    // do device (installEditorBridgeHost — extraída na 1.2.4.4 para o
    // stress do c33_virtual usar a fiação REAL sem duplicar nada)
    installEditorBridgeHost();

    double last = nowSeconds();
    while (true) {
        int ident = 0, events = 0;
        android_poll_source* source = nullptr;
        // 1.2.28 (R-086): o poll volta à 1.2.25 — timeout 0 quando pronto,
        // bloqueio INDEFINIDO enquanto a janela não existe/boot não completa
        // (o watchdog com poll 500 ms da 1.2.26 SAIU; o sistema manda o
        // INIT que falta — o dono recomeça à mão se o boot morrer)
        while ((ident = ALooper_pollAll(g_ready ? 0 : -1, nullptr, &events,
                                        reinterpret_cast<void**>(&source))) >= 0) {
            if (source) {
                source->process(app, source);
            }
            if (app->destroyRequested) {
                LOGI("loop: destroyRequested — fim");
                // ILLUSION 1.0.0: a bridge fecha com o loop (a lib pode
                // ficar carregada — o próximo android_main reinstala)
                bridge::shutdown();
                // 1.2.10 (FASE 3.1): o worker de I/O SAF também — join
                // honesto ANTES da activity morrer (nenhum op content:// a
                // meio quando o processo encerra)
                storage::safIoShutdown();
                return;
            }
        }
        if (!g_ready) {
            // 1.2.28 (R-086): o watchdog da 1.2.26/1.2.27 SAIU — o loop
            // volta a adormecer no poll(-1) quando o boot não completou
            // (o nível da 1.2.25; a falha está registada de forma PASSIVA
            // no boot-trace/átomicos e a UI mostra o passo/motivo)
            last = nowSeconds();
            continue;
        }

        // F5.1-hotfix (auditoria JNI) / F5.2: resultados da Activity (retorno
        // das definições de permissão) chegam do thread da UI e são
        // processados AQUI (thread da engine, EGL corrente) — o handler toca
        // em storage/scene/GPU e não pode correr no thread Java (crash
        // garantido sem contexto GL). Se a janela não está pronta, o
        // resultado fica na fila e é consumido mais tarde.
        while (storage::pollResult()) {
        }

        const double nowT = nowSeconds();
        const double realDt = nowT - last;
        last = nowT;
        g_frameDt = static_cast<f32>(realDt);   // 0.7.1: relógio da transição
        // ILLUSION 1.0.0 (STAGE 1) — A PONTE por frame: drena os comandos
        // da UI Compose (select/transform/fs/play/touch) NESTE ponto seguro
        // (depois do input nativo, antes dos passos fixos e do draw — o
        // efeito é do MESMO frame) e publica o snapshot de estado (ver o
        // contrato em editor-bridge/EditorBridge.h)
        bridge::frameTick(g_frameDt);
        // 0.12-E (E-1): o relógio sobrevive ao fogo SDF abortado — os
        // EFEITOS 2.5D da FASE 3 (a textura de ruído em scroll lento nas
        // bordas ativas) consomem-no (o mesmo t = a mesma textura — o
        // determinismo dos pins); o Fire.h/fbm MORREU com a D-3.
        sdf::g_time += g_frameDt;

        // Loop de timestep fixo (guard anti-spiral dentro de Time).
        // FASE UI B: o PAUSE congela o MUNDO — os passos fixos não correm
        // (o acumulador não cresce: o tempo retoma exatamente onde parou)
        // e o render continua (a play bar diz «em pausa»)
        const bool frozen = g_editor.playMode && g_editor.paused;
        const u32 steps = frozen ? 0u : g_time.beginFrame(realDt);
        for (u32 s = 0; s < steps; ++s) {
            // F3: cada passo fixo roda os TickGroups na ordem
            // PreUpdate → Update → PostUpdate → Render
            g_systems.run(g_scene, static_cast<f32>(g_time.fixedDt));
            // 1.2.12 (ADR-008 · FASE 5): O PASSO DOS NPCs — a FUNÇÃO
            // (o harness do c33_virtual chama DIRETO: o MESMO passo que
            // o loop real dá; o padrão do g_voni.tick da 9.4)
            if (g_editor.playMode && !g_editor.paused) {
                npcPlayStep(static_cast<f32>(g_time.fixedDt));
            }
            if (g_editor.playMode && !g_editor.paused) {
                // 1.3.4 (a linha TPS — §10): O PASSO DA VIDA (a FONTE ÚNICA
                // em components/HealthComp.h — o molde do PlaySnapshot):
                // o dano da V.ONI escreveu o hp; AQUI morre/renasce
                healthPlayStep(g_scene,
                               static_cast<f32>(g_time.fixedDt));
            }
            g_time.endStep();
        }

        frame();
        // 0.9.6 (G6): a marca da APRESENTAÇÃO — a cada frame (barato e
        // idempotente: guarda a 1ª do processo para o cold e a 1ª após
        // cada onResume para o warm — ver core/Bench)
        bench::markFirstFrame();

        autoSaveTick(realDt);   // 0.12-QoL D: o timer 180s + o flash do ✓

        if (g_toastT > 0.0f) {
            g_toastT -= static_cast<f32>(realDt);
        }

        g_fpsAccum += realDt;
        ++g_fpsFrames;
        if (g_fpsAccum >= 0.5) {
            g_fps = static_cast<f32>(g_fpsFrames / g_fpsAccum);
            g_fpsAccum = 0.0;
            g_fpsFrames = 0;
        }
    }
}
