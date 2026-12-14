#pragma once
// editor-bridge/EditorBridge.h — A PONTE EDITOR↔ENGINE do ILLUSION (Etapa 1
// do ROADMAP, antecipada ao mínimo que a reconstrução Compose precisa).
//
// O CONTRATO (ROADMAP-ILUSION.md §6, decisão D-2 aplicada):
//   · A UI Compose NÃO toca no estado da engine — fala SÓ com esta ponte;
//   · Comandos são ASSÍNCRONOS: o lado JNI enfileira (mutex curto) e o
//     FRAME LOOP da engine drena no ponto SEGURO (bridge::frameTick, logo
//     depois do drain do InputState) — a thread de render NUNCA bloqueia
//     à espera da UI e a UI nunca espera a engine;
//   · O estado volta por SNAPSHOTS IMUTÁVEIS: o frameTick constrói o JSON
//     de estado (árvore de TICs, seleção, transform, componentes, consola,
//     estatísticas, play) e publica por troca de string (o lado JNI lê
//     uma CÓPIA sob o mesmo mutex curto) — o padrão PlaySnapshot é o molde;
//   · Operações de ficheiros correm NA THREAD DA ENGINE via ProjectStorage
//     (o MESMO caminho SAF/Fs do editor C++ — scoped storage respeitado
//     por construção; uma operação que falhou devolve false e a CAUSA no
//     fsResults do snapshot — nunca um sucesso fingido);
//     fsList: {dir, source?}, com "" = raiz do projeto e rel paths nos
//     filhos; «source» (Assets/V.ONI) só serve para diagnóstico.
//     O picker usa ScriptBridge: scriptOpen {rel}, scriptCreate {rel, handle?},
//     scriptAttach {rel, handle} → data:{rel,text}; scriptSave {rel,text}
//     → diagnóstico do compilador. Caminhos relativos .voni; texto ≤ 128 KiB.
//     fsImport: {src, name} → data=true se o trabalho foi aceite,
//     não se terminou; recusa do host → ok=false com err.
//   · Miniaturas: o frameTick materializa até kThumbBudget PNGs por frame
//     (ThumbIndex — o MESMO índice do browser C++) num registo de blobs
//     limitado (LRU); o JNI copia os bytes sob mutex — decode fica no lado
//     Kotlin (assíncrono, fora da render path).
//
// THREADING (o mapa):
//   thread JNI (main Android)  : enqueueCommand / snapshotCopy / blobCopy /
//                                ping / install / shutdown
//   thread engine (android_main): frameTick (drain + executar + publicar)
//   As estruturas partilhadas: fila de comandos (deque+mutex), o snapshot
//   (string+mutex) e os blobs (map+mutex) — críticos de microssegundos,
//   nunca na render path.
//
// GL-free / Android-free: compila e roda na suíte do CI Linux (os testes
// test_editor_bridge.cpp instalam um Host com Scene+FakeStorage reais).
// A bridge NÃO conhece a UI (nem a C++ nem a Compose) — é a única
// superfície que os dois lados partilham.
//
// ILLUSION 1.1.0 (STAGE 1.1 — o REDESIGN da UI): o protocolo SOBE para 2
// com a DESCOBERTA REAL (o catálogo de presets/componentes publicado pela
// ENGINE no snapshot — a UI NUNCA mais hardcodifica listas; a fonte única
// é o PresetKind do core/Presets.h + o ComponentRegistry do
// core/ComponentStore.cpp) e com a EDIÇÃO POR COMPONENTE (attach/detach/
// setComponentProp — os MESMOS campos que o Inspector C++ edita, com as
// MESMAS clamps; o detach despacha no storage do tipo pelo nome do
// registo). Os comandos novos undo/redo/duplicate/save/reparent/snap
// apontam às MESMAS funções dos botões C++ — ZERO semântica nova na
// engine (a cláusula «preserve the engine» do briefing).
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Handle.h"
#include "core/ProjectStorage.h"
#include "core/Types.h"
#include "render/DrawStats.h"

namespace vv {
namespace scene_scale { struct Meter; }
namespace terrain { struct SculptParams; }   // fase/terreno T2 (ui/TerrainSculpt.h)

class Scene;
class VoniSystem;
struct Tic;

namespace bridge {

namespace animation { class DrawPose; }

// versão do CONTRATO da bridge (o ping do lado Kotlin confere; mudanças
// incompatíveis no JSON sobem este número — a UI recusa falar com uma
// bridge mais velha em vez de mentir com parse quebrado). 1.1.0: 1→2 (o
// catálogo no snapshot + os props do inspector ganharam id/editável +
// canUndo/canRedo/dirty/snap/save — o decode 1.x não perceberia os
// campos novos SEM os ids e mentiria «só leitura»)
constexpr u32 kProtocol = 2;

// Identidade de TIC no JSON: selection, hierarchy[*].h (incluindo filhos)
// e inspector.h são strings decimais do u64 (generation << 32 | index).
// Comandos handle/parent aceitam esse formato ou um Number inteiro legado
// em [0, 2^53-1]; "0" é a sentinela sem seleção/pai (não é um TIC).
// attachComponent aceita uma string "attachReqId". O resultado real volta em
// "attachResults" (últimos 32): {reqId, handle, component, ok, err?}, com
// reqId/handle em strings. A aceitação na fila não confirma a mutação.
// setAuthoredLighting {enabled:bool}: comparação de sessão, sem tocar na
// cena; volta em authoredLighting {enabled, cpuMs?, submitted} quando suportado.
// cpuMs só aparece com amostra válida e a iluminação ligada.

// orçamento de miniaturas materializadas por frameTick (o browser pede;
// a engine serve devagar — 2 por frame nunca rouba o orçamento do render)
constexpr int kThumbBudget = 2;
// teto do registo de blobs (LRU simples por tick de uso)
constexpr int kBlobMaxEntries = 96;
// teto de UM blob (thumb 256×256 PNG típico 20–120 KB; 512 KB = defesa)
constexpr size_t kBlobMaxBytes = 512u * 1024u;

// ---- o lado da ENGINE instala isto (main.cpp, 1 chamada) ----------------
struct Host {
    // estado LIDO pela bridge (ponteiros vivos enquanto a engine viver)
    Scene*          scene = nullptr;        // a cena ATIVA
    VoniSystem*     voni = nullptr;         // Phase 1: the classic Script VM
    // o storage vem por FUNÇÃO: o unique_ptr do main troca entre projetos
    // — um ponteiro cru instalado no boot ficaria VELHO (o acesso é no
    // frame, sempre ao ATIVO; nullptr = sem projeto aberto)
    ProjectStorage* (*storage)() = nullptr;
    Handle*         selected = nullptr;    // &g_editor.selected
    const bool*     playMode = nullptr;    // &g_editor.playMode
    const bool*     paused = nullptr;      // &g_editor.paused
    const f32*      fps = nullptr;         // o fps do status line
    int*            viewportRenderMode = nullptr;
    const scene_scale::Meter* viewportRenderMeter = nullptr;
    // Dados da thread da engine. CPU = recolha + envio dos uniforms, não GPU.
    bool*           authoredLightingEnabled = nullptr;
    const f32*      authoredLightingCpuMs = nullptr;
    const u32*      authoredLightingSubmitted = nullptr;
    const DrawStats* drawStats = nullptr;  // os contadores da FONTE ÚNICA
    const char*     (*projectName)() = nullptr;   // nome do projeto aberto
    const char*     (*activeScene)() = nullptr;   // cena ativa do manifesto

    // o job de import (atómicos do g_importJob — leitura segura)
    const std::atomic<bool>* importActive = nullptr;
    const std::atomic<u64>*  importBytesDone = nullptr;
    const std::atomic<u64>*  importBytesTotal = nullptr;

    // AÇÕES que vivem no main.cpp (a bridge não as duplica — chama as
    // MESMAS funções que os botões C++ chamam; ponteiros de função porque
    // as originais vivem em anonymous namespace)
    void  (*enterPlay)() = nullptr;
    void  (*leavePlay)() = nullptr;
    void  (*setPaused)(bool) = nullptr;
    // 1.2.29 — A JANELA DE PLAY: a proporção das DEFINIÇÕES DO PROJECTO
    // (a UI Compose dimensiona a janela por ELA; a persistência é do
    // settings.goni do projeto — o MESMO sítio do keepSource/texPerfil).
    // setPlayAspect devolve false se o rótulo não está na tabela (a
    // recusa honesta: o snapshot publica o valor REAL da engine).
    bool  (*setPlayAspect)(const char* label) = nullptr;
    const char* (*playAspectLabel)() = nullptr;
    // 1.3.5 — a CÂMARA DE JOGO: a cena TEM um TIC de câmara ATIVO? (o
    // snapshot "play.camera" publica-o; a janela de Play avisa o dono
    // quando NÃO tem — «sem câmara: aviso claro» do print 1.3.4).
    bool  (*playHasCamera)() = nullptr;

    // 1.1.0 — UNDO/REDO (os MESMOS g_undo dos botões C++; os canUndo/
    // canRedo são os campos do EditorState que o main refresca por frame)
    const bool* canUndo = nullptr;
    const bool* canRedo = nullptr;
    Handle (*undo)() = nullptr;   // devolve o TIC tocado (invalid = nada)
    Handle (*redo)() = nullptr;
    // 1.2.4.4 — a PROFUNDIDADE dos stacks (o pedido do dono: a curva do
    // stress + o detector de travamento leem-na no snapshot; os DOIS
    // stacks intercalados contam — o de TICs + o da escultura). null =
    // a bridge não publica (a UI velha ignora o campo aditivo).
    int (*undoDepth)() = nullptr;    // entradas retidas nos DOIS stacks
    // 1.1.0 — AÇÕES DO EDITOR que faltavam à UI Compose (as MESMAS dos
    // menus C++: o duplicate do menu de contexto, o guardar do menu ≡,
    // o reparent do drag da hierarquia — com a validação canReparentTo
    // E o pushUndo DENTRO da função apontada, nunca na bridge)
    Handle (*duplicateTic)(Handle) = nullptr;   // invalid = falhou
    bool  (*saveScene)() = nullptr;             // o saveActiveScene do main
    bool  (*reparentTic)(Handle child, Handle parent) = nullptr; // parent inválido = raiz
    // 1.1.0 — o SNAP do transform (o chip [snap: N] da barra C++)
    const f32* snapValue = nullptr;
    void  (*setSnapValue)(f32 v) = nullptr;
    // fase/terreno T2 — A ESCULTURA: os params vivem NA ENGINE (o padrão
    // gizmoMode/snapValue); o comando "sculptSet" escreve com as clamps de
    // defesa e o snapshot publica o objeto "sculpt" (tool/radius/strength/
    // falloff — a UI nunca hardcoda defaults). nullptr = sem escultura
    // (a UI esconde o grupo da toolbar).
    terrain::SculptParams* sculpt = nullptr;
    Handle (*createTicPreset)(const char* preset) = nullptr;  // invalid=erro
    bool  (*deleteTic)(Handle) = nullptr;                     // undoável
    bool  (*renameTic)(Handle, const char*) = nullptr;
    bool  (*startImport)(const char* absPath, const char* safeName) = nullptr;
    void  (*refreshCatalog)() = nullptr;   // pós file-op (meshes/textures)
    int   (*gizmoMode)() = nullptr;        // 0=mover 1=rodar 2=escalar
    void  (*setGizmoMode)(int mode) = nullptr;
    void  (*resetCamera)() = nullptr;      // o «Repor câmara» da 0.12-Z2 F2
    // 1.2.10 (FASE 3.2) — AS CAMADAS DO VIEWPORT (a grelha/gizmos da
    // toolbar do dono): session-only (nunca serializado — o MESMO
    // contrato dos masks do gldbg); devolve false se a camada é
    // desconhecida (o comando responde erro honesto)
    bool  (*viewportLayer)(const char* layer, bool* outOn) = nullptr;
    bool  (*setViewportLayer)(const char* layer, bool on) = nullptr;
    // 1.2.11 (FASE 4 · o Canva do dono): criar um ELEMENTO DE UI pela
    // bridge — o MESMO caminho do «+» do editor C++ (ensureUiRoot +
    // uiAddTreeElement/uiAddTreeJoystick: os defaults da FONTE ÚNICA e o
    // TIC filho da raiz). kind pelo NOME canónico ("panel", "label",
    // "button", "image", "joystick", "vbox", "hbox", "menu", "card",
    // "article", "inputtext", "scrollv"); devolve o handle RAW (0=falhou)
    u64   (*uiAddElement)(const char* kind) = nullptr;
    // 1.2.11 — o PALCO da UI: a resolução do jogo + os insets safe-area
    // (o canvas do Canva desenha NO MESMO espaço do Play; a FONTE é a
    // engine — o Kotlin nunca replica as fórmulas)
    void  (*uiStage)(f32* outW, f32* outH, f32* outInsets) = nullptr;
    // 1.3.7 (AUDITORIA-UI §4-C1) — o PREVIEW do Canva: a ENGINE renderiza
    // a árvore de UI pelo MESMO código do Play (drawUiTreePreview + os
    // joysticks) no canto do framebuffer, lê os pixels e devolve PNG
    // BASE64 ("" = sem árvore/árvore vazia). maxW = a largura-alvo do
    // preview (default 480). O comando é a pedido (nunca por frame).
    const char* (*uiPreviewRender)(f32 maxW) = nullptr;
    // 1.2.11 (FASE 4 · a aba Áudio): os CLIPES do projeto (o catálogo
    // «audio/*.gi» do main), o MISTURADOR por barramento (o SET persiste
    // no manifesto do projeto — settings.audio) e o PREVIEW (o MESMO
    // misturador, 1 voz; "" para o rel = PARAR)
    u32   (*audioClipCount)() = nullptr;
    bool  (*audioClipInfo)(u32 i, const char** outRel, f32* outSecs,
                           const char** outCodec) = nullptr;
    bool  (*audioBusGain)(const char* bus, f32* outGain) = nullptr;
    bool  (*setAudioBusGain)(const char* bus, f32 gain) = nullptr;
    bool  (*audioPreview)(const char* rel) = nullptr;
    const char* (*audioPreviewClip)() = nullptr;   // "" = parado
    f32   (*audioPreviewPos)() = nullptr;          // 0..1 (-1 = parado)
    // touch → InputState (o MESMO estado puro do AInputQueue; o overlay
    // Compose injeta os toques da zona do viewport por aqui)
    void  (*touchDown)(f32 x, f32 y, i32 pointerId) = nullptr;
    void  (*touchMove)(f32 x, f32 y, i32 pointerId) = nullptr;
    void  (*touchUp)(f32 x, f32 y, i32 pointerId) = nullptr;
    void  (*touchCancel)(f32 x, f32 y, i32 pointerId) = nullptr;
    // 1.2.19 (Bloco G · a fase de paridade): o PICKER de assets do
    // Inspector — o MESMO applyAssetPick do editor C++ (a FONTE ÚNICA:
    // bind + o fit 0.8.9 + os 5 slots GTB1 + o undo). kind: "mesh" |
    // "texture"; slot: o índice do slot de textura (0..4 — só kind
    // texture); rel: o caminho do CATÁLOGO ("" = LIMPAR a ref; "cube" no
    // kind mesh = o cubo procedural). Devolve false + outMsg (a recusa
    // honesta) ou true + outMsg (o feedback do apply — o toast do C++;
    // a UI Compose mostra-o pelo fsResult).
    bool  (*assignAsset)(Handle tic, const char* kind, u32 slot,
                         const char* rel, char* outMsg, size_t msgCap) = nullptr;
    // 1.2.19 — o IMPORT do HEIGHTMAP PNG do TerrenoComp: lê o ficheiro
    // em absPath (o staged do picker SAF — o MESMO contrato do src do
    // fsImport), decodifica o PNG (loadPng) e aplica à grelha global
    // pela applyHeightmap (o resample bilinear; amp em unidades de
    // mundo). Undoável (o TicSnap do terreno leva as alturas). O mesmo
    // contrato de mensagem do assignAsset.
    bool  (*terrainHeightmap)(Handle tic, const char* absPath, f32 amp,
                              char* outMsg, size_t msgCap) = nullptr;
    // 1.2.19 — o CATÁLOGO para o picker (a MESMA lista do seletor C++:
    // assets/*.gmesh + meshes/ legado / assets/*.gtext + textures/
    // legado; o refreshCatalog é a FONTE ÚNICA). kind: "mesh" |
    // "texture"; assetAt devolve nullptr fora da faixa.
    u32   (*assetCount)(const char* kind) = nullptr;
    const char* (*assetAt)(const char* kind, u32 i) = nullptr;
    // 1.3.0 (AUDITORIA-TPS §6/§15) — AS CENAS NO COMPOSE: os MESMOS
    // motores dos menus C++ (createSceneNamed/renameSceneInProject/
    // duplicateSceneInProject/deleteSceneInProject/doSwitchScene — tudo
    // no main.cpp; ZERO semântica nova na engine). A UI lista por
    // sceneAt (o REL de scenes/; o nome de exibição é basename sem
    // extensão) e troca por ÍNDICE (o índice do manifesto — mais robusto
    // que nome). O switch GRAVA a cena atual antes (o contrato de
    // sempre do doSwitchScene: nada se perde na troca); o delete recusa
    // a cena ATIVA (ative outra primeiro — a MESMA regra do menu C++;
    // o 2.º toque de confirmação é da UI Compose).
    u32   (*sceneCount)() = nullptr;
    bool  (*sceneAt)(u32 i, const char** outRel) = nullptr;
    u32   (*activeSceneIndex)() = nullptr;
    bool  (*sceneCreate)(const char* name) = nullptr;   // cria E ativa
    bool  (*sceneRename)(u32 idx, const char* newName) = nullptr;
    bool  (*sceneDuplicate)(u32 idx) = nullptr;         // SEM ativar
    bool  (*sceneDelete)(u32 idx) = nullptr;            // 2.º toque é da UI
    bool  (*sceneSwitch)(u32 idx) = nullptr;            // guarda a atual
    // 1.3.0 (AUDITORIA-TPS §0.3) — O DIÁLOGO DE RECUPERAÇÃO DO AUTO-SAVE
    // no Compose: com o overlay ligado o caminho clássico NUNCA corre e
    // o pedido do g_editor.autoAsk morria calado (risco de perda
    // silenciosa de trabalho). O snapshot publica o pedido; as escolhas
    // chamam o MESMO código do diálogo C++ (autosaveRecover =
    // loadAutosave + migração + baseline do dirty; autosaveDiscard =
    // remove do ficheiro).
    bool  (*autosaveAskActive)() = nullptr;
    bool  (*autosaveRecover)() = nullptr;
    void  (*autosaveDiscard)() = nullptr;
    // 1.3.2 (AUDITORIA-TPS §0 · a PARTE C) — A PARIDADE DO EDITOR C++:
    // as 4 linhas «FALTA» da matriz §0 + o HDRI de §4. Os hooks chamam o
    // MESMO código dos menus C++ (o toast vive DENTRO da função apontada);
    // os PONTEIROS de estado publicam o eco no snapshot «editor» (o
    // padrão do snapValue — a UI nunca hardcoda).
    bool  (*alignCamToView)(char* msg, size_t cap) = nullptr;  // o ch==5 ⋮
    void  (*setPanMode)(bool on) = nullptr;   // a MÃOZINHA (1 dedo = pan)
    const bool* panMode = nullptr;            // &g_editor.panMode
    Handle (*pasteTic)() = nullptr;           // o pasteAsNew + undo do menu
    const bool* clipArmed = nullptr;          // &g_clipValid (o eco «clip»)
    bool  (*envHdri)(Handle tic, const char* src,
                     char* msg, size_t cap) = nullptr;  // o núcleo do browser
    // 1.2.28 (R-086 · O BOOT PASSIVO): os hooks engineLoopDiag (1.2.26) e
    // bootState (1.2.27) SAÍRAM — o anel EngineLoopDiag foi revertido e o
    // campo "boot" do snapshot nasce dos ATÓMICOS do platform/BootTrace.h
    // lidos pela PRÓPRIA bridge (o snapshot mínimo na thread do POLL —
    // bridge::snapshotCopy; a engine NÃO toma o mutex da bridge durante o
    // arranque — a suspeita da regressão 1.2.26/1.2.27 no C33).
};

// instala/desinstala (android_main arranque/termo; idempotente)
void install(const Host& host);
void shutdown();
bool installed();

// ---- lado JNI (thread Android main; NÃO toca na Scene) ------------------
// enfileira um comando JSON (objeto {"op": "..."}). Devolve true se foi
// aceito (formato mínimo validado AQUI; semântica na engine). Comandos
// desconhecidos viram linha E/ na consola — a UI vê o erro no snapshot.
bool enqueueCommand(const char* json, size_t len);

// CÓPIA do último snapshot publicado ("" se ainda nenhum — a UI mostra o
// estado de carregamento honesto, nunca dados velhos fingindo-se atuais).
// 1.2.28 (R-086 · O BOOT PASSIVO): enquanto o arranque não completou (o
// frameTick NUNCA corre sem g_ready), o SNAPSHOT MÍNIMO do boot nasce AQUI
// — na thread do POLL — dos ATÓMICOS do BootTrace (step/fail/retries/
// frames/ready) + o tail do engine.log. A ENGINE não toma UM único mutex
// da bridge no caminho crítico do arranque (o publishBootState da 1.2.27
// SAÍU); a UI mantém o boot visível (o campo "boot", o formato de sempre)
// e o separador Consola actualiza-se com os marcadores BOOT n/N MESMO com
// o motor parado. Quando o boot completa, o 1.º frameTick publica o
// snapshot COMPLETO e o poll volta ao caminho de sempre.
std::string snapshotCopy();

// 1.2.4.4 — a PROFUNDIDADE ATUAL da fila de comandos (o stress do
// c33_virtual + o dump do detector leem-na; o mesmo mutex curto).
size_t pendingCount();

// 1.2.4.4 — A SONDA do detector de travamento (o pedido do dono: o dump
// com «fila da bridge, último comando enviado, estado do lock/mutex»).
// NUNCA bloqueia: try_lock — se o mutex estiver PRESO noutro lado, a
// sonda devolve held=true e sai na hora (o dump nunca vira a vítima).
// Com o lock em mão: held=false + a fila + o ANEL dos últimos comandos
// (Shared.cmdRing — escrito no enqueue) + o installed. A thread do dump
// (o poll Kotlin) chama via JNI; o texto sai cru para o ficheiro.
std::string probe();

// CÓPIA dos bytes de um blob pedido ("thumb:<rel>") — false = ausente (a
// UI pede de novo no próximo tick; o frameTick materializa devagar)
bool blobCopy(const std::string& key, std::vector<u8>& out);

// ping de sanidade: "ok <protocolo> <projeto>" ou "nok"
std::string ping();

// ---- lado ENGINE (thread do android_main) --------------------------------
// drena a fila, executa, publica o snapshot (throttle interno) e serve
// miniaturas. Chamado 1× por frame ANTES do draw da UI.
void frameTick(f32 dt);

// Engine thread: restrict the temporary editor pose to the 3D render pass.
animation::DrawPose animationPreviewDraw();

// liga/desliga o overlay Compose na engine: quando ON, o main.cpp deixa de
// desenhar os painéis C++ (o viewport ganha o contentRect inteiro — o
// MESMO efeito visual do modo Play, sem tocar no playMode). O fallback
// (overlay OFF) devolve o editor C++ INTACTO — nenhuma funcionalidade é
// removida, é a coexistência de transição do ROADMAP §5-3.
bool composeOverlayActive();

// 1.2.25 (o adendo V.ONI · Bloco F): o NÚCLEO do attach SEM o envelope
// da bridge (o MESMO caminho do op attachComponent — o registo da engine
// decide, o attachable/requires do CompMeta, a recusa honesta de sempre).
// A V.ONI chega aqui pelo hook que o main instala no VoniSystem; a
// bridge segue pelo op de sempre (UMA só defesa). Devolve nullptr se
// montou, ou a frase do MOTIVO (o detail das dependências).
const char* attachComponentToTic(Scene& scene, Tic& t,
                                 const std::string& comp,
                                 std::string& detail);

// 1.2.25: marca o snapshot para REPUBLICAR já no próximo frameTick (o
// attach/escrita vindos DA V.ONI — fora da fila de comandos da bridge;
// sem isto o fallback de 100 ms apanha, com isto a UI vê no MESMO frame)
void markSnapshotDirty();

// 1.2.0 — O RECT DO VIEWPORT COMPOSE (o modelo de medida AUTORITÁTIVO da
// Stage 1.2): a UI Compose é o dono do layout do espaço de trabalho e
// publica o rect do BURACO do viewport (px, coords da SUPERFÍCIE/janela
// da engine — origem no canto sup-esq) pelo comando "viewportRect"; a
// engine recorta o pass 3D (glViewport+scissor), o aspect da câmara, o
// gizmo, o orbit e o tap-pick por ESTE rect. Protocolo 2 CONTINUA (o
// campo é ADITIVO no snapshot — o decode 1.1.0 ignora-o sem mentir; uma
// bridge 1.1.0 sem o comando mantém o fallback panelsRect de sempre).
// devolve false se a UI nunca publicou um rect válido (o chamador usa o
// fallback); out = {x, y, w, h} em px da superfície (top-left origin).
bool composeViewportRect(f32 out[4]);

// 1.2.0 — O CLAMP PURO do rect publicado contra o content-rect da engine
// (a UI não conhece os insets da engine; a engine não confia em números
// que vêm de fora — GL-free, aferrado por pin). Interseção com
// [0,0,cw,ch]; resultado menor que kViewportMinPx = rect inválido.
// devolve true se o rect saiu utilizável (out preenchido).
bool clampViewportToContent(f32 x, f32 y, f32 w, f32 h,
                            f32 cw, f32 ch, f32 out[4]);

// 1.2.29 — A JANELA DE PLAY SOBREPOSTA: a UI Compose publica o rect da
// janela do jogo (px, coords da SUPERFÍCIE) pelo comando "playWindowRect"
// ENQUANTO o Play corre — o canal é PRÓPRIO (nunca o viewportRect do
// editor: o buraco do editor continua publicado POR BAIXO da janela).
// devolve false se não há janela válida publicada (o main segue no Play
// clássico de ecrã inteiro — o comportamento de sempre byte a byte).
bool composePlayWindowRect(f32 out[4]);

// 1.2.29 — esvazia a janela publicada (o fim do Play: o op "stop" da
// bridge chama — um rect VELHO nunca atravessa uma sessão de Play nova).
void composePlayWindowClear();

} // namespace bridge
} // namespace vv
