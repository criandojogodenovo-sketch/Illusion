// tests/test_editor_bridge.cpp — ILLUSION 1.0.0 (STAGE 1): os pins da
// PONTE editor↔engine (editor-bridge/EditorBridge.h — o contrato).
//
// O que se aferra AQUI (cada caso é um contrato do header):
//   · instalação/ping/protocolo — a UI recusa bridges velhas;
//   · a fila: comandos só executam NO frameTick (a thread JNI nunca toca
//     na Scene — o mapa de threading do header);
//   · o snapshot: publica e é CÓPIA (o valor não muda por baixo);
//   · select/setTransform/rename/visible/create/delete — as operações de
//     TIC com uma Scene REAL (o mesmo caminho do editor);
//   · play/pause/stop — chamam os callbacks do Host (os MESMOS que os
//     botões C++ chamam);
//   · touch down/move/up — chegam ao InputState pelos hooks inject;
//   · fs: list/mkdir/write/copy/rename/delete com o FakeStorage — o
//     resultado volta ASSÍNCRONO por reqId (a correlação da UI), e uma
//     operação que FALHOU devolve ok=false com a CAUSA (nunca sucesso
//     fingido);
//   · overlay: setOverlay liga/desliga (o fallback do editor C++);
//   · defesas: comando desconhecido → erro; JSON podre → ignorado com E/;
//     fila cheia (512) → descarta com E/.
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "FakeSafIo.h"
#include "FakeStorage.h"
#include "TestFramework.h"
#include "core/CameraUtil.h"
#include "core/ComponentStore.h"
#include "core/FsStorage.h"
#include "core/Json.h"
#include "core/Parked.h"   // 1.2.28: os presets estacionados no catálogo
#include "core/Presets.h"   // 1.1.0: o catálogo nasce do PresetKind REAL
#include "core/SafStorage.h"
#include "components/AmbientEnvironment.h"
#include "components/AudioPlayer.h"
#include "components/CameraComp.h"
#include "components/Light.h"
#include "components/ParticleEmitter.h"
#include "components/WindTIC.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/TransformSystem.h"
#include "core/VoniSystem.h"
#include "editor-bridge/EditorBridge.h"
#include "math/Math.h"
#include "platform/InputState.h"
#include "render/Camera.h"
#include "render/SceneScale.h"
#include "ui/EditorUi.h"
#include "ui/ScriptEditor.h"
#include "ui/UiEditor.h"

using namespace vv;

TEST(bridge_render_resolution_request_and_presented_echo) {
    int mode = 100;
    scene_scale::Meter meter;
    bridge::Host host;
    host.viewportRenderMode = &mode;
    host.viewportRenderMeter = &meter;
    bridge::install(host);
    const auto enqueue = [](const std::string& command) {
        return bridge::enqueueCommand(command.data(), command.size());
    };

    EXPECT(enqueue(R"({"op":"setViewportRenderMode","mode":-1440})"));
    EXPECT(mode == 100); // only the engine thread consumes the queued request
    bridge::frameTick(0.2f);
    EXPECT(mode == -1440);
    EXPECT(bridge::snapshotCopy().find("\"requested\":-1440") != std::string::npos);
    EXPECT(bridge::snapshotCopy().find("\"width\":0") != std::string::npos);

    for (const char* bad : {"-1440.5", "1440", "null", "\"-1080\""}) {
        EXPECT(enqueue(std::string(R"({"op":"setViewportRenderMode","mode":)") + bad + "}"));
    }
    bridge::frameTick(0.2f);
    EXPECT(mode == -1440);

    meter.frame = {-1440, {880, 500}, {2534, 1440}, true};
    for (int i = 0; i <= 32; ++i) meter.present(5.0 + i / 60.0);
    bridge::frameTick(0.2f);
    const std::string json = bridge::snapshotCopy();
    EXPECT(json.find("\"mode\":-1440") != std::string::npos);
    EXPECT(json.find("\"offscreen\":true") != std::string::npos);
    EXPECT(json.find("\"width\":2534") != std::string::npos);
    EXPECT(json.find("\"fps\":60") != std::string::npos);
    bridge::shutdown();
}

TEST(bridge_authored_lighting_session_switch_and_cpu_echo) {
    bool enabled = true;
    f32 cpuMs = 0.125f;
    u32 submitted = 3;
    bridge::Host host;
    host.authoredLightingEnabled = &enabled;
    host.authoredLightingCpuMs = &cpuMs;
    host.authoredLightingSubmitted = &submitted;
    bridge::install(host);
    const auto tick = [](const char* cmd) {
        EXPECT(bridge::enqueueCommand(cmd, std::strlen(cmd)));
        bridge::frameTick(0.2f);
        return bridge::snapshotCopy();
    };
    auto s = tick(R"({"op":"setAuthoredLighting","enabled":"false"})");
    EXPECT(enabled);
    EXPECT(s.find(R"("authoredLighting":{"enabled":true,"cpuMs":0.125,"submitted":3})") != std::string::npos);
    EXPECT(s.find(R"("dirty":false)") != std::string::npos);
    s = tick(R"({"op":"setAuthoredLighting","enabled":false})");
    EXPECT(!enabled);
    EXPECT(s.find(R"("authoredLighting":{"enabled":false,"submitted":0})") != std::string::npos);
    EXPECT(s.find(R"("dirty":false)") != std::string::npos);
    cpuMs = std::numeric_limits<f32>::quiet_NaN();
    s = tick(R"({"op":"setAuthoredLighting","enabled":true})");
    EXPECT(enabled);
    EXPECT(s.find(R"("authoredLighting":{"enabled":true,"submitted":3})") != std::string::npos);
    cpuMs = -1.0f;
    s = tick(R"({"op":"ping"})");
    EXPECT(s.find(R"("authoredLighting":{"enabled":true,"submitted":3})") != std::string::npos);
    bridge::shutdown();

    bridge::install(bridge::Host{});
    s = tick(R"({"op":"setAuthoredLighting","enabled":false})");
    EXPECT(s.find(R"("authoredLighting")") == std::string::npos);
    bridge::shutdown();
}

namespace {

// o Host de teste: Scene real + FakeStorage + gravadores de chamadas.
// Os callbacks do Host são PONTEIROS DE FUNÇÃO (a bridge não guarda
// estado por chamador) — os lambdas têm de ser SEM captura; o alvo é o
// g_th estático (os casos correm sequenciais no runner — um alvo por vez)
struct TestHost {
    Scene scene;
    FakeStorage storage;
    ProjectStorage* overrideStorage = nullptr;
    VoniSystem voni;
    Handle selected = Handle::invalid();
    bool playMode = false;
    bool paused = false;
    f32 fps = 60.0f;
    DrawStats stats{123, 4, 2};
    std::atomic<bool> importActive{false};
    bool importAccepted = true;
    int importCalls = 0;
    std::atomic<u64> importDone{0}, importTotal{0};
    // gravadores (os callbacks foram MESMO chamados?)
    int enterPlayCalls = 0, leavePlayCalls = 0, pauseCalls = 0;
    int gizmoModeSet = -1, resetCameraCalls = 0;
    // 1.2.10 — as camadas do viewport + o eco do modo (o SELECIONAR lê-se)
    int gizmoModeState = 0;
    bool layerGrid = true, layerGizmos = true;
    std::string lastLayer;
    bool lastLayerOn = false;
    int layerSetCalls = 0;
    std::vector<std::string> touches;
    int refreshCatalogCalls = 0;
    // 1.1.0 — os gravadores dos comandos novos
    int undoCalls = 0, redoCalls = 0, duplicateCalls = 0;
    int saveCalls = 0, reparentCalls = 0;
    bool canUndo = false, canRedo = false;
    f32 snapValue = 0.5f;
    Handle reparentLastParent;
    Handle undoRet = Handle::invalid(), redoRet = Handle::invalid();
    bool saveRet = true;
    // 1.2.31 — a camada «colliders» + 1.3.0 a «icons» (o eco do snapshot
    // publica as duas — o MESMO modelo do grid/gizmos)
    bool layerColliders = true, layerIcons = true;
    // 1.3.0 — os gravadores dos ops de CENA (a lista/ativa e os 5 ops)
    std::vector<std::string> scenesList;
    u32 activeSceneIdx = 0;
    int sceneCreateCalls = 0, sceneRenameCalls = 0, sceneDuplicateCalls = 0;
    int sceneDeleteCalls = 0, sceneSwitchCalls = 0;
    std::string sceneCreateName, sceneRenameName;
    u32 sceneRenameIdx = 0, sceneDuplicateIdx = 0, sceneDeleteIdx = 0;
    u32 sceneSwitchIdx = 0;
    bool sceneCreateRet = true, sceneRenameRet = true;
    bool sceneDuplicateRet = true, sceneDeleteRet = true, sceneSwitchRet = true;
    // 1.3.0 — o diálogo do auto-save (o ask no snapshot + as 2 escolhas)
    bool autosaveAskState = false;
    int autosaveRecoverCalls = 0, autosaveDiscardCalls = 0;
    bool autosaveRecoverRet = true;
    // 1.3.2 — os gravadores do parity §0 (align/pan/paste/hdri)
    int alignCamCalls = 0;
    bool alignCamRet = true;
    bool panModeState = false;
    int setPanModeCalls = 0;
    bool lastPanMode = false;
    int pasteCalls = 0;
    Handle pasteRet = Handle::invalid();
    bool clipState = false;
    int envHdriCalls = 0;
    std::string envHdriSrc, envHdriMsg;
    Handle envHdriTic = Handle::invalid();
    bool envHdriRet = false;

    bridge::Host host();
};

static TestHost* g_th = nullptr;

inline bridge::Host TestHost::host() {
    g_th = this;
    bridge::Host h;
    h.scene = &scene;
    h.voni = &voni;
        h.storage = []() -> ProjectStorage* {
            return g_th->overrideStorage ? g_th->overrideStorage : &g_th->storage;
        };
        h.selected = &selected;
        h.playMode = &playMode;
        h.paused = &paused;
        h.fps = &fps;
        h.drawStats = &stats;
        h.importActive = &importActive;
        h.importBytesDone = &importDone;
        h.importBytesTotal = &importTotal;
        h.projectName = [] { return "ProjetoTeste"; };
        h.activeScene = [] { return "main"; };
        h.enterPlay = [] { ++g_th->enterPlayCalls; g_th->playMode = true; };
        h.leavePlay = [] { ++g_th->leavePlayCalls; g_th->playMode = false; };
        h.setPaused = [](bool p) { ++g_th->pauseCalls; g_th->paused = p; };
        h.createTicPreset = [](const char*) {
        return g_th->scene.create("NovoTIC");
        };
        h.deleteTic = [](Handle h2) {
        Tic* t = g_th->scene.get(h2);
        if (!t) return false;
        return g_th->scene.destroy(h2);
        };
        h.renameTic = [](Handle h2, const char* n) {
        Tic* t = g_th->scene.get(h2);
        if (!t || !n || !n[0]) return false;
        t->name = n;
        return true;
        };
        h.startImport = [](const char*, const char*) {
            ++g_th->importCalls;
            return g_th->importAccepted;
        };
        h.refreshCatalog = [] { ++g_th->refreshCatalogCalls; };
        h.gizmoMode = [] { return g_th->gizmoModeState; };
        h.setGizmoMode = [](int m) {
            g_th->gizmoModeSet = m;
            g_th->gizmoModeState = m;   // o eco (o pin do SELECIONAR lê-o)
        };
        // 1.2.10 — as camadas do viewport (o espelho mínimo dos masks)
        h.viewportLayer = [](const char* layer, bool* outOn) -> bool {
            if (!layer) return false;
            if (std::strcmp(layer, "grid") == 0) {
                if (outOn) *outOn = g_th->layerGrid;
                return true;
            }
            if (std::strcmp(layer, "gizmos") == 0) {
                if (outOn) *outOn = g_th->layerGizmos;
                return true;
            }
            // 1.2.31/1.3.0 — as camadas novas (o espelho do hook da engine)
            if (std::strcmp(layer, "colliders") == 0) {
                if (outOn) *outOn = g_th->layerColliders;
                return true;
            }
            if (std::strcmp(layer, "icons") == 0) {
                if (outOn) *outOn = g_th->layerIcons;
                return true;
            }
            return false;
        };
        h.setViewportLayer = [](const char* layer, bool on) -> bool {
            ++g_th->layerSetCalls;
            if (!layer) return false;
            if (std::strcmp(layer, "grid") == 0) {
                g_th->layerGrid = on;
                g_th->lastLayer = layer;
                g_th->lastLayerOn = on;
                return true;
            }
            if (std::strcmp(layer, "gizmos") == 0) {
                g_th->layerGizmos = on;
                g_th->lastLayer = layer;
                g_th->lastLayerOn = on;
                return true;
            }
            if (std::strcmp(layer, "colliders") == 0) {
                g_th->layerColliders = on;
                g_th->lastLayer = layer;
                g_th->lastLayerOn = on;
                return true;
            }
            if (std::strcmp(layer, "icons") == 0) {
                g_th->layerIcons = on;
                g_th->lastLayer = layer;
                g_th->lastLayerOn = on;
                return true;
            }
            return false;
        };
        // 1.3.0 — AS CENAS + O AUTO-SAVE (os gravadores dos ops novos)
        h.sceneCount = []() -> u32 {
            return static_cast<u32>(g_th->scenesList.size());
        };
        h.sceneAt = [](u32 i, const char** outRel) -> bool {
            if (i >= g_th->scenesList.size()) return false;
            if (outRel) *outRel = g_th->scenesList[i].c_str();
            return true;
        };
        h.activeSceneIndex = []() -> u32 { return g_th->activeSceneIdx; };
        h.sceneCreate = [](const char* name) -> bool {
            ++g_th->sceneCreateCalls;
            g_th->sceneCreateName = name ? name : "";
            return g_th->sceneCreateRet;
        };
        h.sceneRename = [](u32 idx, const char* name) -> bool {
            ++g_th->sceneRenameCalls;
            g_th->sceneRenameIdx = idx;
            g_th->sceneRenameName = name ? name : "";
            return g_th->sceneRenameRet;
        };
        h.sceneDuplicate = [](u32 idx) -> bool {
            ++g_th->sceneDuplicateCalls;
            g_th->sceneDuplicateIdx = idx;
            return g_th->sceneDuplicateRet;
        };
        h.sceneDelete = [](u32 idx) -> bool {
            ++g_th->sceneDeleteCalls;
            g_th->sceneDeleteIdx = idx;
            return g_th->sceneDeleteRet;
        };
        h.sceneSwitch = [](u32 idx) -> bool {
            ++g_th->sceneSwitchCalls;
            g_th->sceneSwitchIdx = idx;
            return g_th->sceneSwitchRet;
        };
        h.autosaveAskActive = [] { return g_th->autosaveAskState; };
        h.autosaveRecover = [] {
            ++g_th->autosaveRecoverCalls;
            return g_th->autosaveRecoverRet;
        };
        h.autosaveDiscard = [] { ++g_th->autosaveDiscardCalls; };
        // 1.3.2 — o parity §0: align/pan/paste/hdri (os MESMOS caminhos dos
        // menus C++ pelos gravadores; os PONTEIROS publicam o eco no snapshot)
        h.alignCamToView = [](char* msg, size_t cap) {
            (void)msg; (void)cap;
            ++g_th->alignCamCalls;
            return g_th->alignCamRet;
        };
        h.setPanMode = [](bool on) {
            ++g_th->setPanModeCalls;
            g_th->lastPanMode = on;
            g_th->panModeState = on;
        };
        h.panMode = &g_th->panModeState;
        h.pasteTic = [] {
            ++g_th->pasteCalls;
            return g_th->pasteRet;
        };
        h.clipArmed = &g_th->clipState;
        h.envHdri = [](Handle tic, const char* src, char* msg, size_t cap) {
            ++g_th->envHdriCalls;
            g_th->envHdriTic = tic;
            g_th->envHdriSrc = src ? src : "";
            std::snprintf(msg, cap, "%s", g_th->envHdriMsg.c_str());
            return g_th->envHdriRet;
        };
        // 1.1.0 — os ponteiros novos (undo/redo/duplicate/save/reparent/snap)
        h.canUndo = &g_th->canUndo;
        h.canRedo = &g_th->canRedo;
        h.undo = [] { ++g_th->undoCalls; return g_th->undoRet; };
        h.redo = [] { ++g_th->redoCalls; return g_th->redoRet; };
        h.duplicateTic = [](Handle h2) {
            ++g_th->duplicateCalls;
            Tic* t = g_th->scene.get(h2);
            if (!t) return Handle::invalid();
            // o espelho mínimo do duplicateWithChildren (o TIC + os
            // componentes SÓ o suficiente ao pin: um TIC novo com o mesmo
            // nome + sufixo)
            const Handle hd = g_th->scene.create(std::string(t->name) + ".001");
            if (g_th->scene.components().transforms().find(h2)) {
                g_th->scene.components().add<Transform3D>(hd);
            }
            if (g_th->scene.components().audioPlayers().find(h2)) {
                g_th->scene.components().add<AudioPlayer>(hd);
            }
            return hd;
        };
        h.saveScene = [] { ++g_th->saveCalls; return g_th->saveRet; };
        h.reparentTic = [](Handle child, Handle parent) {
            ++g_th->reparentCalls;
            Tic* t = g_th->scene.get(child);
            if (!t) return false;
            g_th->reparentLastParent = parent;
            t->parent = parent.valid()
                ? static_cast<i32>(parent.index) : -1;
            return true;
        };
        h.snapValue = &g_th->snapValue;
        h.setSnapValue = [](f32 v) { g_th->snapValue = v; };
        h.resetCamera = [] { ++g_th->resetCameraCalls; };
        h.touchDown = [](f32 x, f32 y, i32 p) {
        g_th->touches.push_back("down " + std::to_string((int)x) + "," +
                                std::to_string((int)y) + " " +
                                std::to_string(p));
        };
        h.touchMove = [](f32 x, f32 y, i32 p) {
        g_th->touches.push_back("move " + std::to_string((int)x) + "," +
                                std::to_string((int)y) + " " +
                                std::to_string(p));
        };
        h.touchUp = [](f32 x, f32 y, i32 p) {
        g_th->touches.push_back("up " + std::to_string((int)x) + "," +
                                std::to_string((int)y) + " " +
                                std::to_string(p));
        };
        h.touchCancel = [](f32 x, f32 y, i32 p) {
        g_th->touches.push_back("cancel " + std::to_string((int)x) + "," +
                                std::to_string((int)y) + " " +
                                std::to_string(p));
        };
        return h;
}

u64 rawOf(Handle h) { return (static_cast<u64>(h.generation) << 32) | h.index; }

bool sendCmd(const char* json) {
    return bridge::enqueueCommand(json, std::strlen(json));
}

// frameTick até o snapshot refletir (o throttle publica no 1.º tick sujo)
std::string tickForSnapshot(TestHost& th, const char* json) {
    EXPECT(sendCmd(json));
    bridge::frameTick(0.016f);
    return bridge::snapshotCopy();
}

Json fsReply(TestHost& th, const std::string& cmd, int id) {
    const auto snapshot = tickForSnapshot(th, cmd.c_str());
    Json root;
    if (Json::parse(snapshot.c_str(), snapshot.size(), root)) {
        if (const auto* results = root.find("fsResults")) {
            for (const Json& r : results->items) {
                const auto* req = r.find("reqId");
                if (req && req->number == id) return r;
            }
        }
    }
    EXPECT_MSG(false, "sem fsResult para reqId=%d", id);
    return {};
}

} // namespace

// a instalação + o ping + o protocolo
TEST(bridge_instala_ping_protocolo) {
    bridge::shutdown();
    EXPECT(!bridge::installed());
    TestHost th;
    bridge::install(th.host());
    EXPECT(bridge::installed());
    const std::string p = bridge::ping();
    // 1.1.0: o protocolo é a CONSTANTE (o pin aferra ping==kProtocol — o
    // bump 1→2 do Stage 1.1 não parte o pin; a INTENÇÃO original segue:
    // o ping anuncia EXATAMENTE o contrato que a bridge fala)
    EXPECT(p.find("ok ") == 0);
    EXPECT(p.find(std::string("ok ") + std::to_string(bridge::kProtocol)
                 + " ") == 0);
    EXPECT(p.find("ProjetoTeste") != std::string::npos);
    bridge::shutdown();
}

// sem frameTick NADA executa — a fila é assíncrona por contrato
TEST(bridge_fila_so_executa_no_frame_tick) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    const u32 antes = th.scene.count();
    EXPECT(sendCmd("{\"op\":\"createTic\",\"preset\":\"Mesh\"}"));
    EXPECT(th.scene.count() == antes);   // AINDA NÃO — a fila é assíncrona
    bridge::frameTick(0.016f);
    EXPECT(th.scene.count() == antes + 1);   // executou NO tick
    bridge::shutdown();
}

// o snapshot publica e a CÓPIA não muda por baixo
TEST(bridge_snapshot_publica_e_copia_estavel) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Cubo");
    th.scene.components().add<Transform3D>(h);
    bridge::install(th.host());
    const std::string s1 = tickForSnapshot(th, "{\"op\":\"ping\"}");
    EXPECT(!s1.empty());
    Json j;
    EXPECT(Json::parse(s1.c_str(), s1.size(), j));
    EXPECT(j.type == Json::Type::Object);
    // protocolo (a constante — o ping e o snapshot anunciam o MESMO)
    EXPECT(j.members[0].first == "protocol");
    EXPECT((float)j.members[0].second.number == (float)bridge::kProtocol);
    // o projeto chega pelo Host
    EXPECT(s1.find("ProjetoTeste") != std::string::npos);
    EXPECT(s1.find("main") != std::string::npos);
    // a CÓPIA fica estável depois de a cena MUDAR (não é um ponteiro vivo)
    th.scene.create("Outro");
    const std::string s2 = bridge::snapshotCopy();
    EXPECT(s1 == s2);   // sem novo tick, o snapshot é o MESMO
    bridge::shutdown();
}

// select + inspector: a seleção via bridge reflete no snapshot com o
// transform REAL (toEuler/fromEuler do Inspector — os MESMOS graus YXZ)
TEST(bridge_select_e_inspector_transform) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Hero");
    Transform3D* tr = th.scene.components().add<Transform3D>(h);
    tr->pos = Vec3{1.5f, -2.0f, 3.25f};
    tr->rot = Quat::fromEuler(0.5235988f, 0.0f, 0.0f);   // 30° X
    tr->scale = Vec3{2.0f, 2.0f, 2.0f};
    TransformSystem::composeWorld(*tr, nullptr);
    bridge::install(th.host());
    char cmd[128];
    std::snprintf(cmd, sizeof(cmd), "{\"op\":\"select\",\"handle\":%llu}",
                  static_cast<unsigned long long>(rawOf(h)));
    const std::string s = tickForSnapshot(th, cmd);
    EXPECT(s.find("\"Hero\"") != std::string::npos);
    // os valores do transform viajam no JSON (a UI desenha ESTES)
    EXPECT(s.find("1.5") != std::string::npos);
    EXPECT(s.find("3.25") != std::string::npos);
    // 30 graus no eixo X
    EXPECT(s.find("30") != std::string::npos);
    EXPECT(th.selected == h);   // a seleção ESCREVEU no estado da engine
    bridge::shutdown();
}

// setTransform: escreve pelo bridge, o componente MUDA de verdade (e o
// world recompõe — o mesmo contrato de feedback imediato do Inspector)
TEST(bridge_set_transform_escreve_no_componente) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Caixa");
    Transform3D* tr = th.scene.components().add<Transform3D>(h);
    bridge::install(th.host());
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTransform\",\"handle\":%llu,"
                  "\"field\":\"py\",\"value\":-4.5}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(tr->pos.y, -4.5f));
    // rotação em GRAUS (a convenção do Inspector: 90 no eixo Y)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTransform\",\"handle\":%llu,"
                  "\"field\":\"ry\",\"value\":90}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    f32 ex = 0, ey = 0, ez = 0;
    Quat::toEuler(tr->rot, ex, ey, ez);
    EXPECT(test::nearEqF(ey, 1.5707964f, 1e-3f));   // 90° em radianos
    // campo desconhecido → E/ honesto, NADA muda
    const f32 antes = tr->pos.x;
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTransform\",\"handle\":%llu,"
                  "\"field\":\"pxx\",\"value\":9}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(tr->pos.x, antes));
    bridge::shutdown();
}

// rename + visibilidade + create + delete (os botões da Hierarchy Compose)
TEST(bridge_rename_visivel_create_delete) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("VelhoNome");
    bridge::install(th.host());
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"renameTic\",\"handle\":%llu,\"name\":\"NovoNome\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    const std::string s = tickForSnapshot(th, cmd);
    EXPECT(s.find("NovoNome") != std::string::npos);
    EXPECT(th.scene.get(h)->name == "NovoNome");
    // visibilidade
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTicVisible\",\"handle\":%llu,\"visible\":false}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(!th.scene.get(h)->visible);
    // create (o preset chega ao Host — o mesmo caminho do menu "+")
    const u32 antes = th.scene.count();
    tickForSnapshot(th, "{\"op\":\"createTic\",\"preset\":\"Mesh\"}");
    EXPECT(th.scene.count() == antes + 1);
    // delete
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"deleteTic\",\"handle\":%llu}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(th.scene.get(h) == nullptr);
    bridge::shutdown();
}

// play/pause/stop — os callbacks do Host (os MESMOS do editor C++)
TEST(bridge_play_pause_stop_chamam_o_host) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    tickForSnapshot(th, "{\"op\":\"play\"}");
    EXPECT(th.enterPlayCalls == 1);
    tickForSnapshot(th, "{\"op\":\"pause\"}");
    EXPECT(th.pauseCalls == 1);
    tickForSnapshot(th, "{\"op\":\"stop\"}");
    EXPECT(th.leavePlayCalls == 1);
    bridge::shutdown();
}

// gizmo + câmara
TEST(bridge_gizmo_e_camera) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":2}");
    EXPECT(th.gizmoModeSet == 2);
    tickForSnapshot(th, "{\"op\":\"resetCamera\"}");
    EXPECT(th.resetCameraCalls == 1);
    bridge::shutdown();
}

// 1.2.10 (FASE 3.2) — o SELECIONAR (modo 3: o gizmo desliga; o toque é só
// pick) + AS CAMADAS DO VIEWPORT (a grelha/gizmos da toolbar do dono; o
// snapshot publica o estado — a UI lê a engine, nunca hardcoda)
TEST(bridge_gizmo_selecionar_e_camadas_do_viewport) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    // o modo SELECIONAR é ACEITE e viaja no snapshot (o eco)
    std::string s = tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":3}");
    EXPECT(th.gizmoModeSet == 3);
    EXPECT(s.find("\"gizmoMode\":3") != std::string::npos);
    // os modos de DESENHO continuam a valer (0..2)
    s = tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":1}");
    EXPECT(th.gizmoModeSet == 1);
    // as camadas: a grelha DESLIGA e o snapshot reflete (a fonte única)
    s = tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"grid\",\"on\":false}");
    EXPECT(th.layerSetCalls == 1 && !th.layerGrid);
    EXPECT(s.find("\"viewportLayers\":{\"grid\":false,\"gizmos\":true,\"colliders\":true,\"icons\":true}") != std::string::npos);
    // liga de volta; e a camada desconhecida é RECUSADA honesta (sem crash)
    s = tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"grid\",\"on\":true}");
    EXPECT(th.layerGrid);
    EXPECT(s.find("\"viewportLayers\":{\"grid\":true,\"gizmos\":true,\"colliders\":true,\"icons\":true}") != std::string::npos);
    // 1.3.0 — a camada «icons» (o glifo do Som + o losango dos campos)
    s = tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"icons\",\"on\":false}");
    EXPECT(!th.layerIcons);
    EXPECT(s.find("\"icons\":false") != std::string::npos);
    s = tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"icons\",\"on\":true}");
    EXPECT(th.layerIcons);
    EXPECT(s.find("\"icons\":true") != std::string::npos);
    tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"cenario\",\"on\":true}");
    EXPECT(th.lastLayer != "cenario");   // a desconhecida NÃO passou
    // o comando sem host instalado não crasha (o recuso honesto da bridge)
    bridge::shutdown();
    bridge::install(bridge::Host{});
    tickForSnapshot(th, "{\"op\":\"setViewportLayer\",\"layer\":\"grid\",\"on\":false}");
    bridge::shutdown();
}

// touch — os toques da zona do viewport chegam ao Host (que os injeta no
// InputState no device)
TEST(bridge_touch_forward) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    tickForSnapshot(th, "{\"op\":\"touchDown\",\"x\":100,\"y\":200,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchMove\",\"x\":140,\"y\":230,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchUp\",\"x\":142,\"y\":234,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchCancel\",\"x\":167,\"y\":251,\"pointerId\":1}");
    tickForSnapshot(th, "{\"op\":\"touchDown\",\"x\":100,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchDown\",\"x\":100,\"y\":200,\"pointerId\":0.5}");
    EXPECT(th.touches.size() == 4);
    EXPECT(th.touches[0] == "down 100,200 0");
    EXPECT(th.touches[2] == "up 142,234 0");
    EXPECT(th.touches[3] == "cancel 167,251 1");
    bridge::shutdown();
}

TEST(bridge_viewport_fast_touch_keeps_orbit_and_release_coordinates) {
    using Action = ViewportTouchStream::Action;
    ViewportTouchStream stream;
    Camera cam;
    editor::OrbitState orbit;
    editor::EditorState editorState;
    const UiRect view{404, 190, 720, 486};
    const f32 yaw = cam.yaw, pitch = cam.pitch;
    auto frame = [&] {
        stream.advanceFrame();
        editor::updateCameraOrbit(cam, orbit, stream.input(), view, 0, false);
        return editor::viewportTapClearsSelection(editorState, stream.input(), view, 0);
    };
    // An entire drag arrived in one JNI/frameTick drain (no MOVE sent).
    stream.enqueue(Action::Down, 0, 600, 360);
    stream.enqueue(Action::Up, 0, 700, 405);
    EXPECT(!frame());
    EXPECT(stream.input().pressed(0) && stream.input().down(0));
    EXPECT(cam.yaw == yaw && cam.pitch == pitch);
    EXPECT(!frame());
    EXPECT(cam.yaw != yaw && cam.pitch != pitch);
    EXPECT(!frame());
    EXPECT(stream.input().released(0) && !stream.input().down(0));
    f32 x, y;
    stream.input().pos(0, x, y);
    EXPECT(x == 700 && y == 405);

    // A fast tap is still a tap. A per-slot cancellation clears the arm
    // and cannot click, even if another gesture immediately reuses slot 0.
    stream.enqueue(Action::Down, 0, 700, 405);
    stream.enqueue(Action::Up, 0, 700, 405);
    EXPECT(!frame());
    EXPECT(frame());
    stream.enqueue(Action::Down, 0, 800, 405);
    EXPECT(!frame());
    EXPECT(editorState.deselectArm);
    stream.enqueue(Action::Cancel, 0, 800, 405);
    stream.enqueue(Action::Down, 0, 830, 405);
    stream.enqueue(Action::Up, 0, 830, 405);
    EXPECT(!frame());
    EXPECT(!editorState.deselectArm && !stream.input().released(0));
    EXPECT(!frame());
    EXPECT(frame());
}

TEST(bridge_viewport_batched_two_finger_pan_and_pinch_do_not_pick) {
    using Action = ViewportTouchStream::Action;
    ViewportTouchStream stream;
    Camera cam;
    editor::OrbitState orbit;
    editor::EditorState editorState;
    const UiRect view{404, 190, 720, 486};
    const f32 dist = cam.dist;
    const Vec3 target = cam.target;
    stream.enqueue(Action::Down, 0, 600, 300);
    stream.enqueue(Action::Down, 1, 700, 300);
    stream.enqueue(Action::Move, 0, 570, 320);
    stream.enqueue(Action::Move, 1, 750, 320);
    stream.enqueue(Action::Up, 1, 750, 320);
    stream.enqueue(Action::Up, 0, 570, 320);
    for (int i = 0; i < 4; ++i) {
        stream.advanceFrame();
        editor::updateCameraOrbit(cam, orbit, stream.input(), view, 0, false);
        EXPECT(!editor::viewportTapClearsSelection(editorState, stream.input(), view, 0));
    }
    EXPECT(cam.dist < dist);
    EXPECT(cam.target.x != target.x || cam.target.y != target.y ||
           cam.target.z != target.z);
    EXPECT(stream.input().activePointers() == 0);
}

// fs: o ciclo COMPLETO do asset browser no FakeStorage — lista, mkdir,
// write, copy, rename/move, delete; tudo assíncrono por reqId e uma
// operação que falhou devolve ok=false com a CAUSA
TEST(bridge_fs_ciclo_completo) {
    bridge::shutdown();
    TestHost th;
    th.storage.makeDirs("meshes");
    th.storage.writeBytes("meshes/casa.gmesh", "GMESH", 5);
    bridge::install(th.host());
    // lista meshes/ → o snapshot traz o fsResults com as entradas
    const std::string s = tickForSnapshot(
        th, "{\"op\":\"fsList\",\"dir\":\"meshes\",\"reqId\":7}");
    EXPECT(s.find("\"reqId\":7") != std::string::npos);
    EXPECT(s.find("casa.gmesh") != std::string::npos);
    EXPECT(s.find("\"kind\":\"mesh\"") != std::string::npos);
    // mkdir
    tickForSnapshot(th, "{\"op\":\"fsMkdir\",\"dir\":\"cenas\",\"reqId\":8}");
    EXPECT(th.storage.dirs.count("cenas") != 0);
    // writeText
    tickForSnapshot(
        th, "{\"op\":\"fsWriteText\",\"rel\":\"cenas/a.goni\",\"text\":\"{}\","
            "\"reqId\":9}");
    EXPECT(th.storage.files.count("cenas/a.goni") != 0);
    // copy
    tickForSnapshot(
        th, "{\"op\":\"fsCopy\",\"from\":\"cenas/a.goni\","
            "\"to\":\"cenas/b.goni\",\"reqId\":10}");
    EXPECT(th.storage.files.count("cenas/b.goni") != 0);
    // rename/move
    tickForSnapshot(
        th, "{\"op\":\"fsMove\",\"from\":\"cenas/b.goni\","
            "\"to\":\"meshes/b.goni\",\"reqId\":11}");
    EXPECT(th.storage.files.count("meshes/b.goni") != 0);
    EXPECT(th.storage.files.count("cenas/b.goni") == 0);
    // delete
    tickForSnapshot(
        th, "{\"op\":\"fsDelete\",\"rel\":\"meshes/b.goni\",\"reqId\":12}");
    EXPECT(th.storage.files.count("meshes/b.goni") == 0);
    // caminho INVÁLIDO → ok=false com a causa (nunca sucesso fingido)
    const std::string sErr = tickForSnapshot(
        th, "{\"op\":\"fsDelete\",\"rel\":\"../fuga\",\"reqId\":13}");
    EXPECT(sErr.find("\"reqId\":13") != std::string::npos);
    EXPECT(sErr.find("\"ok\":false") != std::string::npos);
    EXPECT(sErr.find("caminho invalido") != std::string::npos);
    // file-op chamou o refreshCatalog do Host (o catálogo segue os bytes)
    EXPECT(th.refreshCatalogCalls >= 4);
    bridge::shutdown();
}

namespace {

void checkProjectRoot(ProjectStorage& storage) {
    bridge::shutdown();
    TestHost th;
    th.overrideStorage = &storage;
    bridge::install(th.host());
    {
        const auto r = fsReply(th, R"({"op":"fsList","dir":"","source":"Assets","reqId":100})", 100);
        const auto* data = r.find("data");
        ASSERT(data);
        ASSERT(data->find("dir") && data->find("dir")->string.empty());
        const auto* entries = data->find("entries");
        ASSERT(entries && entries->items.size() == 2);
        const auto& folder = entries->items[0];
        ASSERT(folder.find("rel") && folder.find("dir"));
        EXPECT(folder.find("rel")->string == "custom" && folder.find("dir")->boolean);
        const auto& file = entries->items[1];
        ASSERT(file.find("rel") && file.find("dir"));
        EXPECT(file.find("rel")->string == "project.goni" && !file.find("dir")->boolean);
    }
    {
        const auto r = fsReply(th, R"({"op":"fsList","dir":"custom","source":"V.ONI","reqId":101})", 101);
        const auto* data = r.find("data");
        ASSERT(data);
        const auto* entries = data->find("entries");
        ASSERT(entries && entries->items.size() == 2);
        const auto* subdir = entries->items[0].find("rel");
        const auto* picked = entries->items[1].find("rel");
        const auto* kind = entries->items[1].find("kind");
        ASSERT(subdir && picked && kind);
        EXPECT(subdir->string == "custom/nested");
        EXPECT(picked->string == "custom/hop.voni" && kind->string == "script");

        // Picker: use the listed relative path with the RC15 script bridge,
        // not a second file-only script read API.
        Json open = Json::makeObject();
        open.addMember("op", Json::makeString("scriptOpen"));
        open.addMember("rel", *picked);
        open.addMember("reqId", Json::makeNumber(110));
        const auto opened = fsReply(th, open.dump(), 110);
        const auto* script = opened.find("data");
        ASSERT(script && script->find("rel") && script->find("text"));
        EXPECT(script->find("rel")->string == picked->string);
        EXPECT(script->find("text")->string == editor::scriptwin::kSkeleton);
    }
    {
        const auto r = fsReply(th, R"({"op":"fsList","dir":"custom/nested","reqId":102})", 102);
        const auto* data = r.find("data");
        ASSERT(data && data->find("entries"));
        EXPECT(data->find("entries")->items.empty());  // pasta vazia ≠ erro
    }
    int id = 103;
    for (const std::string path : {R"("/")", R"("..")", R"("custom/../")", R"("custom\\nested")",
                                  R"("pro\u0000ject")", R"("missing")", R"("escape")", "null"}) {
        const auto r = fsReply(th, "{\"op\":\"fsList\",\"dir\":" + path
                                  + ",\"reqId\":" + std::to_string(id) + "}", id);
        EXPECT(r.find("ok") && !r.find("ok")->boolean && r.find("err") && !r.find("data"));
        ++id;
    }
    const auto missing = fsReply(th, R"({"op":"fsList","reqId":111})", 111);
    EXPECT(missing.find("ok") && !missing.find("ok")->boolean && missing.find("err"));
    bridge::shutdown();
}

} // namespace

TEST(bridge_fs_list_raiz_real_posix_e_saf) {
    char temp[] = "/tmp/illusion-bridge-project-XXXXXX";
    const char* parent = ::mkdtemp(temp);
    ASSERT(parent);
    const std::string base(parent);
    FsStorage fs(base + "/project");
    FsStorage other(base + "/outside");
    EXPECT(other.writeText("not-in-project.voni", "fora"));
    EXPECT(fs.makeDirs("custom/nested"));
    std::error_code error;
    std::filesystem::create_directory_symlink("../outside", fs.root() + "/escape", error);
    EXPECT(!error);
    FakeSafIo io;
    SafStorage saf(&io, "content://tree/projeto");
    for (ProjectStorage* st : {static_cast<ProjectStorage*>(&fs), static_cast<ProjectStorage*>(&saf)}) {
        EXPECT(st->makeDirs("custom/nested"));
        EXPECT(st->writeText("project.goni", "{}"));
        EXPECT(st->writeText("custom/hop.voni", editor::scriptwin::kSkeleton));
        if (st == &saf) io.flushWrites();
        checkProjectRoot(*st);
    }
    std::filesystem::remove_all(base);
}

TEST(bridge_fs_import_recusa_do_host_vira_erro) {
    bridge::shutdown();
    TestHost th;
    th.importAccepted = false;
    bridge::install(th.host());
    const auto failed = fsReply(th, R"({"op":"fsImport","src":"/tmp/staging/foo.obj","name":"foo.obj","reqId":1})", 1);
    EXPECT(failed.find("ok") && !failed.find("ok")->boolean && failed.find("err") && !failed.find("data"));
    th.importAccepted = true;
    const auto ok = fsReply(th, R"({"op":"fsImport","src":"/tmp/staging/foo.obj","name":"foo.obj","reqId":2})", 2);
    EXPECT(ok.find("ok") && ok.find("ok")->boolean);
    EXPECT(ok.find("data") && ok.find("data")->boolean);
    const auto invalidPath = fsReply(th, R"({"op":"fsImport","src":"foo.obj","name":"foo.obj","reqId":3})", 3);
    EXPECT(invalidPath.find("ok") && !invalidPath.find("ok")->boolean);
    const auto invalidName = fsReply(th, R"({"op":"fsImport","src":"/tmp/staging/foo.obj","name":"../foo.obj","reqId":4})", 4);
    EXPECT(invalidName.find("ok") && !invalidName.find("ok")->boolean);
    EXPECT(th.importCalls == 2);
    bridge::shutdown();
}

// overlay: liga/desliga — o fallback do editor C++ (coexistência)
TEST(bridge_overlay_liga_desliga) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    EXPECT(!bridge::composeOverlayActive());
    const std::string on = tickForSnapshot(th, "{\"op\":\"setOverlay\",\"on\":true}");
    EXPECT(bridge::composeOverlayActive());
    EXPECT(on.find("\"overlay\":true") != std::string::npos);
    tickForSnapshot(th, "{\"op\":\"setOverlay\",\"on\":false}");
    EXPECT(!bridge::composeOverlayActive());
    bridge::shutdown();
}

// defesas: comando desconhecido → erro assíncrono; JSON podre → E/ e
// segue; blob ausente → false honesto
TEST(bridge_defesas) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    const std::string s = tickForSnapshot(
        th, "{\"op\":\"abracadabra\",\"reqId\":99}");
    EXPECT(s.find("\"reqId\":99") != std::string::npos);
    EXPECT(s.find("comando desconhecido") != std::string::npos);
    // JSON podre não derruba NADA
    EXPECT(sendCmd("{isto nao e json"));
    bridge::frameTick(0.016f);
    EXPECT(!bridge::snapshotCopy().empty());
    // blob ausente → false (a UI pede de novo — o orçamento por frame)
    std::vector<u8> out;
    EXPECT(!bridge::blobCopy("thumb:meshes/casa.gmesh", out));
    bridge::shutdown();
}

// a fila tem teto: 512 comandos — a UI doente não afoga a engine
TEST(bridge_fila_teto_512) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    int aceites = 0;
    for (int i = 0; i < 600; ++i) {
        if (sendCmd("{\"op\":\"ping\"}")) {
            ++aceites;
        }
    }
    EXPECT(aceites == 512);
    bridge::frameTick(0.016f);   // drena tudo — a engine segue
    EXPECT(sendCmd("{\"op\":\"ping\"}"));   // e a fila volta a aceitar
    bridge::shutdown();
}

// shutdown: depois de encerrar, a bridge recusa (instalada=false)
TEST(bridge_shutdown_recusa) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    EXPECT(bridge::enqueueCommand("{\"op\":\"ping\"}", 14));
    bridge::shutdown();
    EXPECT(!bridge::enqueueCommand("{\"op\":\"ping\"}", 14));
    EXPECT(bridge::snapshotCopy().empty());
    EXPECT(bridge::ping() == "nok");
    bridge::shutdown();
}

// ===========================================================================
// 1.1.0 (STAGE 1.1) — OS PINS DO REDESIGN: a descoberta real (o catálogo),
// a edição por componente, o attach/detach com as regras, o undo/redo/save
// e o dirty. A INTENÇÃO de cada pin: a UI NUNCA hardcodifica listas — a
// ENGINE é a fonte única (PresetKind + ComponentRegistry).
// ===========================================================================

// um helper de navegação JSON (o snapshot é um objeto de objetos)
namespace {
const Json* jFind(const Json& o, const char* k) {
    if (o.type != Json::Type::Object) return nullptr;
    for (const auto& m : o.members) {
        if (m.first == k) return &m.second;
    }
    return nullptr;
}
const Json* jFindStr(const Json& o, const char* k, const char* v) {
    if (o.type != Json::Type::Array) return nullptr;
    for (const Json& e : o.items) {
        const Json* kk = jFind(e, k);
        if (kk && kk->type == Json::Type::String && kk->string == v) {
            return &e;
        }
    }
    return nullptr;
}

bridge::Host realPresetHost(TestHost& th) {
    bridge::Host h = th.host();
    h.createTicPreset = [](const char* preset) {
        Scene& scene = g_th->scene;
        if (std::strcmp(preset, "Camera") == 0) {
            const Handle created = scene.create("Camera");
            Tic* t = scene.get(created);
            t->addComponent<Transform3D>();
            t->addComponent<CameraComp>();
            setOnlyActiveCamera(scene, created);
            return created;
        }
        for (u32 k = 0; k < static_cast<u32>(PresetKind::Count); ++k) {
            const auto kind = static_cast<PresetKind>(k);
            if (std::strcmp(preset, presetName(kind)) == 0) {
                return createTicFromPreset(scene, kind, nullptr, nullptr);
            }
        }
        return Handle::invalid();
    };
    h.duplicateTic = [](Handle source) {
        return editor::duplicateWithChildren(g_th->scene, source);
    };
    return h;
}

std::string handleLiteral(Handle h) {
    return "\"" + std::to_string(rawOf(h)) + "\"";
}

void collectHierarchyKeys(const Json& rows, std::set<std::string>& keys) {
    ASSERT(rows.type == Json::Type::Array);
    for (const Json& row : rows.items) {
        const Json* h = row.find("h");
        ASSERT(h && h->type == Json::Type::String);
        EXPECT_MSG(keys.insert(h->string).second, "chave TIC repetida: %s",
                   h->string.c_str());
        const Json* children = row.find("c");
        ASSERT(children);
        collectHierarchyKeys(*children, keys);
    }
}

std::set<std::string> expectSnapshotKeys(const Scene& scene,
                                         const std::string& snapshot) {
    std::set<std::string> actual;
    Json root;
    if (!Json::parse(snapshot.c_str(), snapshot.size(), root)) {
        EXPECT(false);
        return actual;
    }
    const Json* hierarchy = root.find("hierarchy");
    if (!hierarchy) {
        EXPECT(false);
        return actual;
    }
    collectHierarchyKeys(*hierarchy, actual);
    std::set<std::string> expected;
    scene.forEachActive([&](const Tic& t) {
        EXPECT(expected.insert(std::to_string(rawOf(t.handle))).second);
    });
    EXPECT(actual == expected);
    return actual;
}
} // namespace

TEST(bridge_snapshot_rc3_repro_chave_4294967300) {
    TestHost th;
    th.scene.create("Seed A");
    th.scene.create("Seed B");
    th.scene.create("Seed C");
    bridge::install(realPresetHost(th));
    tickForSnapshot(th, "{\"op\":\"createTic\",\"preset\":\"PlayerBody3D\"}");
    const Handle player = th.selected;
    const std::string snapshot = tickForSnapshot(th,
        "{\"op\":\"createTic\",\"preset\":\"StaticBody3D\"}");
    const Handle staticBody = th.selected;
    bridge::shutdown();
    EXPECT(rawOf(player) == 4294967299ull);
    EXPECT(rawOf(staticBody) == 4294967300ull);

    Json root;
    ASSERT(Json::parse(snapshot.c_str(), snapshot.size(), root));
    const Json* hierarchy = root.find("hierarchy");
    ASSERT(hierarchy && hierarchy->items.size() == 5);
    const Json* playerKey = hierarchy->items[3].find("h");
    const Json* staticKey = hierarchy->items[4].find("h");
    ASSERT(playerKey && staticKey);
    // Inclui as duas linhas EXACTAS do snapshot na falha em RC3; ambas as
    // descrições previamente saíam com h=4.2949673e+09.
    const size_t start = snapshot.find("\"hierarchy\":");
    ASSERT(start != std::string::npos);
    const size_t end = snapshot.find(",\"inspector\":", start);
    EXPECT_MSG(playerKey->type == Json::Type::String &&
               playerKey->string == "4294967299" &&
               staticKey->type == Json::Type::String &&
               staticKey->string == "4294967300",
               "snapshot RC3: %s", snapshot.substr(start, end - start).c_str());
    expectSnapshotKeys(th.scene, snapshot);
}

TEST(bridge_snapshot_chaves_unicas_todos_presets_duplicar_apagar) {
    TestHost th;
    bridge::install(realPresetHost(th));
    std::vector<Handle> original, copy;
    for (u32 k = 0; k <= static_cast<u32>(PresetKind::Count); ++k) {
        const char* preset = k == static_cast<u32>(PresetKind::Count)
            ? "Camera" : presetName(static_cast<PresetKind>(k));
        const std::string create =
            std::string("{\"op\":\"createTic\",\"preset\":\"") + preset + "\"}";
        for (int i = 0; i < 3; ++i) {
            const u32 before = th.scene.count();
            const std::string s = tickForSnapshot(th, create.c_str());
            EXPECT(th.scene.count() == before + 1);
            expectSnapshotKeys(th.scene, s);
            if (i == 0) original.push_back(th.selected);
        }
    }

    // Duplica TODOS os tipos e, entre estes, uma subárvore real de dois TICs;
    // a unicidade tem de valer no conjunto da LazyColumn, não só por pai.
    const std::string reparent = "{\"op\":\"reparentTic\",\"handle\":" +
        handleLiteral(original[1]) + ",\"parent\":" +
        handleLiteral(original[0]) + "}";
    expectSnapshotKeys(th.scene, tickForSnapshot(th, reparent.c_str()));
    for (Handle source : original) {
        const u32 before = th.scene.count();
        const std::string duplicate = "{\"op\":\"duplicateTic\",\"handle\":" +
            handleLiteral(source) + "}";
        expectSnapshotKeys(th.scene, tickForSnapshot(th, duplicate.c_str()));
        EXPECT(th.scene.count() == before + (source == original[0] ? 2 : 1));
        EXPECT(th.selected != source && th.scene.alive(th.selected));
        copy.push_back(th.selected);
    }

    // O deleteTic da ponte apaga um slot: remove o filho clonado antes do
    // pai clonado, exercitando tanto folhas na raiz como folhas aninhadas.
    Handle clonedChild;
    th.scene.forEachActive([&](const Tic& t) {
        if (t.parent == static_cast<i32>(copy[0].index)) clonedChild = t.handle;
    });
    EXPECT(clonedChild.valid());
    auto erase = [&](Handle target) {
        const std::string del = "{\"op\":\"deleteTic\",\"handle\":" +
            handleLiteral(target) + "}";
        const auto keys = expectSnapshotKeys(th.scene,
            tickForSnapshot(th, del.c_str()));
        EXPECT(!th.scene.alive(target));
        EXPECT(keys.count(std::to_string(rawOf(target))) == 0);
    };
    if (clonedChild.valid()) erase(clonedChild);
    for (Handle target : copy) erase(target);
    const Handle old = copy.back(); // o próximo create reutiliza este slot
    const auto keys = expectSnapshotKeys(th.scene, tickForSnapshot(th,
        "{\"op\":\"createTic\",\"preset\":\"StaticBody3D\"}"));
    EXPECT(th.selected.index == old.index);
    EXPECT(th.selected.generation == old.generation + 1);
    EXPECT(keys.count(std::to_string(rawOf(old))) == 0);
    bridge::shutdown();
}

TEST(bridge_snapshot_handle_u64_e_comandos_decimais) {
    TestHost th;
    const Handle safe = th.scene.create("Safe");
    // Simula um slot de geração alta sem pagar bilhões de create/destroy.
    Tic* t = th.scene.get(th.scene.create("U64"));
    ASSERT(t);
    t->handle.generation = 0xffffffffu;
    const Handle high = t->handle;
    const std::string exact = std::to_string(rawOf(high));
    const std::string select = "{\"op\":\"select\",\"handle\":" +
        handleLiteral(high) + "}";
    bridge::install(realPresetHost(th));
    const std::string snapshot = tickForSnapshot(th, select.c_str());
    EXPECT(th.selected == high);
    expectSnapshotKeys(th.scene, snapshot);
    Json root;
    ASSERT(Json::parse(snapshot.c_str(), snapshot.size(), root));
    const Json* emitted = root.find("selection");
    const Json* inspector = root.find("inspector");
    ASSERT(emitted && inspector);
    EXPECT(emitted->type == Json::Type::String && emitted->string == exact);
    const Json* h = inspector->find("h");
    EXPECT(h && h->type == Json::Type::String && h->string == exact);

    const std::string parent = "{\"op\":\"reparentTic\",\"handle\":" +
        handleLiteral(safe) + ",\"parent\":" + handleLiteral(high) + "}";
    expectSnapshotKeys(th.scene, tickForSnapshot(th, parent.c_str()));
    EXPECT(th.scene.get(safe)->parent == static_cast<i32>(high.index));
    const auto calls = th.reparentCalls;

    // Inputs inválidos não são tratados como a sentinela válida "0".
    for (const char* bad : {"\"18446744073709551616\"", "\"-1\"", "\"4294967296x\"",
                            "\"\"", "-1", "1.5", "9007199254740992", "null"}) {
        const std::string selectBad = std::string("{\"op\":\"select\",\"handle\":") +
            bad + "}";
        tickForSnapshot(th, selectBad.c_str());
        EXPECT(th.selected == high);
        const std::string parentBad = "{\"op\":\"reparentTic\",\"handle\":" +
            handleLiteral(safe) + ",\"parent\":" + bad + "}";
        tickForSnapshot(th, parentBad.c_str());
        EXPECT(th.reparentCalls == calls);
    }

    const std::string unparent = "{\"op\":\"reparentTic\",\"handle\":" +
        handleLiteral(safe) + ",\"parent\":\"0\"}";
    expectSnapshotKeys(th.scene, tickForSnapshot(th, unparent.c_str()));
    EXPECT(th.reparentCalls == calls + 1);
    EXPECT(th.scene.get(safe)->parent == -1);

    const std::string legacy = "{\"op\":\"select\",\"handle\":" +
        std::to_string(rawOf(safe)) + "}";
    tickForSnapshot(th, legacy.c_str());
    EXPECT(th.selected == safe);
    const std::string cleared = tickForSnapshot(th, "{\"op\":\"select\",\"handle\":\"0\"}");
    EXPECT(!th.selected.valid());
    ASSERT(Json::parse(cleared.c_str(), cleared.size(), root));
    emitted = root.find("selection");
    EXPECT(emitted && emitted->type == Json::Type::String && emitted->string == "0");
    bridge::shutdown();
}

// O CATÁLOGO: os presets são os PresetKind MENOS os ESTACIONADOS (a
// 1.2.28/R-086 tira Rope/Water/Vegetation do «Criar TIC») + o especial
// Camera; os componentes são EXATAMENTE o ComponentRegistry (NENHUMA
// contagem escrita à mão — o pin lê o registo REAL e compara)
TEST(bridge_catalogo_descoberta_real) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Cena");
    th.scene.components().add<Transform3D>(h);
    bridge::install(th.host());
    const std::string s = tickForSnapshot(th, "{\"op\":\"ping\"}");
    Json j;
    EXPECT(Json::parse(s.c_str(), s.size(), j));
    const Json* cat = jFind(j, "catalog");
    EXPECT(cat != nullptr);
    // presets: Count + 1 (o especial Camera) MENOS os estacionados da
    // 1.2.28 (R-086: Rope/Water/Vegetation fora do «Criar TIC»)
    const Json* presets = jFind(*cat, "presets");
    EXPECT(presets != nullptr && presets->type == Json::Type::Array);
    const size_t estacionados =
        (parked::kCorda ? 1u : 0u) + (parked::kAgua ? 1u : 0u) +
        (parked::kVegetacao ? 1u : 0u);
    EXPECT(presets->items.size() ==
           static_cast<size_t>(PresetKind::Count) + 1 - estacionados);
    // CADA PresetKind NÃO estacionado está lá PELO NOME (a 1.0.0 escondia
    // os 3 corpos); os estacionados NÃO estão (o menu não os lista — a
    // ordem do dono no hotfix 1.2.28)
    for (u32 k = 0; k < static_cast<u32>(PresetKind::Count); ++k) {
        const PresetKind kind = static_cast<PresetKind>(k);
        const bool estac =
            (kind == PresetKind::Rope && parked::kCorda) ||
            (kind == PresetKind::Agua && parked::kAgua) ||
            (kind == PresetKind::Vegetacao && parked::kVegetacao);
        const Json* e = jFindStr(*presets, "name", presetName(kind));
        if (estac) {
            EXPECT(e == nullptr);   // o estacionado SAIU do catálogo
        } else {
            EXPECT(e != nullptr);   // o preset k do engine está no catálogo
        }
    }
    // o especial Camera (o bug da 1.0.0: mandavam «Camera» a um preset
    // inexistente; agora o catálogo anuncia e o Host cria)
    const Json* cam = jFindStr(*presets, "name", "Camera");
    EXPECT(cam != nullptr);
    const Json* special = jFind(*cam, "special");
    EXPECT(special != nullptr && special->type == Json::Type::Bool
           && special->boolean);
    // componentes: EXATAMENTE o registo (nem a mais nem a menos)
    const Json* comps = jFind(*cat, "components");
    EXPECT(comps != nullptr && comps->type == Json::Type::Array);
    EXPECT(comps->items.size() ==
           th.scene.components().registry().count());
    // as REGRAS: o TouchControls exige InputMap; o UiCanvas NÃO é
    // attachable (deprecado); o Skeleton NÃO é attachable (import)
    const Json* tc = jFindStr(*comps, "name", "TouchControls");
    EXPECT(tc != nullptr);
    const Json* req = jFind(*tc, "requires");
    EXPECT(req != nullptr && req->string == "InputMap");
    const Json* uc = jFindStr(*comps, "name", "UiCanvas");
    EXPECT(uc != nullptr);
    const Json* at = jFind(*uc, "attachable");
    EXPECT(at != nullptr && at->type == Json::Type::Bool && !at->boolean);
    const Json* sk = jFindStr(*comps, "name", "Skeleton");
    EXPECT(sk != nullptr);
    at = jFind(*sk, "attachable");
    EXPECT(at != nullptr && at->type == Json::Type::Bool && !at->boolean);
    const Json* reason = jFind(*sk, "reason");
    EXPECT(reason != nullptr && !reason->string.empty());
    // os attachable têm label + desc + cat (a UI desenha o diálogo com ISTO)
    for (const Json& e : comps->items) {
        const Json* nm = jFind(e, "name");
        const Json* lbl = jFind(e, "label");
        const Json* c = jFind(e, "cat");
        EXPECT(nm != nullptr && lbl != nullptr && c != nullptr);
    }
    bridge::shutdown();
}

// ATTACH/DETACH: o ciclo pela FACTORY do registo (o mesmo caminho do
// serializer .goni), a unicidade RECUSADA, o Transform3D intocável
TEST(bridge_attach_detach_ciclo) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Alvo");
    th.scene.components().add<Transform3D>(h);
    bridge::install(th.host());
    char cmd[160];
    // attach AudioPlayer → o inspector lista
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"attachComponent\",\"handle\":%llu,"
                  "\"component\":\"AudioPlayer\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    std::string s = tickForSnapshot(th, cmd);
    EXPECT(s.find("AudioPlayer") != std::string::npos);
    EXPECT(th.scene.components().audioPlayers().find(h) != nullptr);
    // attach DUPLICADO → recusado (a unicidade é do storage)
    tickForSnapshot(th, cmd);
    // (continua exatamente UM — a factory recusa o duplicado; a contagem
    // de UM storage por tipo é a unicidade do ComponentStorage)
    EXPECT(th.scene.components().audioPlayers().find(h) != nullptr);
    // attach de NÃO-attachable → recusado (o UiCanvas deprecado)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"attachComponent\",\"handle\":%llu,"
                  "\"component\":\"UiCanvas\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(th.scene.components().uiCanvases().find(h) == nullptr);
    // detach → sai
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"detachComponent\",\"handle\":%llu,"
                  "\"component\":\"AudioPlayer\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    s = tickForSnapshot(th, cmd);
    EXPECT(th.scene.components().audioPlayers().find(h) == nullptr);
    // detach do Transform3D → RECUSADO (o corpo do TIC)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"detachComponent\",\"handle\":%llu,"
                  "\"component\":\"Transform3D\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(th.scene.components().transforms().find(h) != nullptr);
    bridge::shutdown();
}

// A DEPENDÊNCIA REAL: TouchControls sem InputMap é RECUSADO; com ele, passa
TEST(bridge_attach_dependencia_touchcontrols) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Player");
    th.scene.components().add<Transform3D>(h);
    bridge::install(th.host());
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"attachComponent\",\"handle\":%llu,"
                  "\"component\":\"TouchControls\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(th.scene.components().touchControls().find(h) == nullptr);
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"attachComponent\",\"handle\":%llu,"
                  "\"component\":\"InputMap\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"attachComponent\",\"handle\":%llu,"
                  "\"component\":\"TouchControls\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(th.scene.components().touchControls().find(h) != nullptr);
    bridge::shutdown();
}

namespace {
std::string attachCmd(const std::string& req, const std::string& h, const std::string& comp) {
    return "{\"op\":\"attachComponent\",\"attachReqId\":\"" + req +
           "\",\"handle\":\"" + h + "\",\"component\":\"" + comp + "\"}";
}
std::string attachCmd(const std::string& req, Handle h, const std::string& comp) {
    return attachCmd(req, std::to_string(rawOf(h)), comp);
}
bool readBridgeSnapshot(Json& root) {
    const std::string snapshot = bridge::snapshotCopy();
    return Json::parse(snapshot.c_str(), snapshot.size(), root);
}
const Json* findAttachEcho(const Json& root, const std::string& req) {
    const Json* list = root.find("attachResults");
    return list ? jFindStr(*list, "reqId", req.c_str()) : nullptr;
}
void expectAttachEcho(const Json& root, const std::string& req, const std::string& handle,
                      const std::string& name, const std::string& error = {}) {
    const Json* echo = findAttachEcho(root, req);
    ASSERT(echo);
    const Json* h = echo->find("handle");
    const Json* c = echo->find("component");
    const Json* ok = echo->find("ok");
    const Json* err = echo->find("err");
    EXPECT(h && h->type == Json::Type::String && h->string == handle);
    EXPECT(c && c->type == Json::Type::String && c->string == name);
    EXPECT(ok && ok->type == Json::Type::Bool && ok->boolean == error.empty());
    EXPECT(error.empty() ? err == nullptr : err && err->string == error);
}
} // namespace

TEST(bridge_light_catalog_creates_each_kind_and_publishes_inspector) {
    TestHost th;
    bridge::install(realPresetHost(th));
    struct Shutdown { ~Shutdown() { bridge::shutdown(); } } guard;
    const struct {
        const char* preset;
        Light::Kind kind;
        const char* wireKind;
    } cases[] = {
        {"DirectionalLight", Light::Kind::Directional, "directional"},
        {"PointLight", Light::Kind::Point, "point"},
        {"SpotLight", Light::Kind::Spot, "spot"},
    };
    for (const auto& c : cases) {
        const std::string cmd = std::string(R"({"op":"createTic","preset":")") + c.preset + "\"}";
        tickForSnapshot(th, cmd.c_str());
        ASSERT(th.scene.get(th.selected));
        const Light* light = th.scene.components().lights().find(th.selected);
        ASSERT(light && th.scene.components().transforms().find(th.selected));
        EXPECT(light->kind == c.kind);
        EXPECT(th.scene.get(th.selected)->name == c.preset);

        Json root;
        ASSERT(readBridgeSnapshot(root));
        const Json* cat = root.find("catalog");
        ASSERT(cat && cat->find("presets"));
        const Json* preset = jFindStr(*cat->find("presets"), "name", c.preset);
        ASSERT(preset && preset->find("icon") && preset->find("cat"));
        EXPECT(preset->find("icon")->string == "light");
        EXPECT(preset->find("cat")->string == "iluminação");

        const Json* insp = root.find("inspector");
        ASSERT(insp && insp->find("components"));
        const Json* comp = jFindStr(*insp->find("components"), "name", "Light");
        ASSERT(comp && comp->find("props"));
        const Json& props = *comp->find("props");
        const Json* kind = jFindStr(props, "id", "kind");
        ASSERT(kind && kind->find("choices") && kind->find("v"));
        EXPECT(kind->find("v")->string == c.wireKind);
        EXPECT(kind->find("choices")->items.size() == 3);
        std::set<std::string> keys;
        for (const Json& p : props.items) {
            ASSERT(p.find("id") && p.find("w"));
            EXPECT(p.find("w")->boolean && keys.insert(p.find("id")->string).second);
        }
        EXPECT(keys.count("enabled") && keys.count("color") && keys.count("intensity"));
        EXPECT((keys.count("range") != 0) == (c.kind != Light::Kind::Directional));
        EXPECT((keys.count("innerAngleDeg") != 0) == (c.kind == Light::Kind::Spot));
        EXPECT((keys.count("outerAngleDeg") != 0) == (c.kind == Light::Kind::Spot));
    }
}

TEST(bridge_light_set_props_strict_types_and_validated_values) {
    TestHost th;
    bridge::install(realPresetHost(th));
    struct Shutdown { ~Shutdown() { bridge::shutdown(); } } guard;
    tickForSnapshot(th, R"({"op":"createTic","preset":"PointLight"})");
    const Handle h = th.selected;
    const Light* light = th.scene.components().lights().find(h);
    ASSERT(light);
    auto set = [&](const char* prop, const char* literal) {
        const std::string cmd = R"({"op":"setComponentProp","component":"Light","handle":)" +
            handleLiteral(h) + ",\"prop\":\"" + prop + "\",\"value\":" + literal + "}";
        return tickForSnapshot(th, cmd.c_str());
    };
    set("enabled", "false");
    set("color", "[0.25,0.5,0.75]");
    set("intensity", "2.5");
    set("range", "16.5");
    set("kind", "\"spot\"");
    set("outerAngleDeg", "35");
    const auto edited = set("innerAngleDeg", "20");
    EXPECT(edited.find(R"("dirty":true)") != std::string::npos);
    EXPECT(light->kind == Light::Kind::Spot && !light->enabled);
    EXPECT(light->intensity == 2.5f && light->range == 16.5f);
    EXPECT(light->color[0] == 0.25f && light->color[1] == 0.5f && light->color[2] == 0.75f);
    EXPECT(light->innerAngleDeg == 20.0f && light->outerAngleDeg == 35.0f);

    tickForSnapshot(th, R"({"op":"saveScene","reqId":1})");
    set("enabled", "\"true\"");
    set("color", "[1,\"0.5\",0]");
    set("color", "[1,0,0,0]");
    set("color", "[1,1e999,0]");
    set("intensity", "null");
    set("range", "1e999");
    const auto rejected = set("kind", "\"not-a-kind\"");
    EXPECT(rejected.find(R"("dirty":false)") != std::string::npos);
    EXPECT(light->kind == Light::Kind::Spot && !light->enabled);
    EXPECT(light->intensity == 2.5f && light->range == 16.5f);
    EXPECT(light->color[0] == 0.25f && light->color[1] == 0.5f && light->color[2] == 0.75f);

    set("innerAngleDeg", "45");
    EXPECT(light->innerAngleDeg <= light->outerAngleDeg);
    const std::string detach = R"({"op":"detachComponent","component":"Light","handle":)" +
        handleLiteral(h) + "}";
    tickForSnapshot(th, detach.c_str());
    EXPECT(!th.scene.components().lights().find(h));
    ASSERT(sendCmd(attachCmd("light-again", h, "Light").c_str()));
    bridge::frameTick(0.016f);
    Json root;
    ASSERT(readBridgeSnapshot(root));
    expectAttachEcho(root, "light-again", std::to_string(rawOf(h)), "Light");
    EXPECT(th.scene.components().lights().find(h) != nullptr);
}

TEST(bridge_attach_catalogo_completo_com_eco_e_inspector) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    bridge::frameTick(0.0f);
    Json catalogue;
    ASSERT(readBridgeSnapshot(catalogue));
    const Json* cat = catalogue.find("catalog");
    const Json* list = cat ? cat->find("components") : nullptr;
    ASSERT(list && !list->items.empty());
    EXPECT(list->items.size() == th.scene.components().registry().count());
    std::set<std::string> names;
    size_t added = 0;
    size_t blocked = 0;
    for (const Json& entry : list->items) {
        const Json* comp = entry.find("name");
        const Json* allowed = entry.find("attachable");
        ASSERT(comp && !comp->string.empty() && allowed && allowed->type == Json::Type::Bool);
        EXPECT(names.insert(comp->string).second);
        th.selected = th.scene.create("Attach " + comp->string);
        const std::string wireHandle = std::to_string(rawOf(th.selected));

        // TICs normais já têm Transform; um TIC nu permite verificar a factory.
        if (comp->string != "Transform3D") th.scene.components().add<Transform3D>(th.selected);
        if (const Json* dep = entry.find("requires")) {
            ASSERT(sendCmd(attachCmd("dep-" + comp->string, th.selected, dep->string).c_str()));
        }
        const std::string req = "entry-" + comp->string;
        ASSERT(sendCmd(attachCmd(req, th.selected, comp->string).c_str()));
        bridge::frameTick(0.0f);  // tanto o sucesso como a recusa sujam o snapshot
        Json after;
        ASSERT(readBridgeSnapshot(after));
        const Json* inspector = after.find("inspector");
        const Json* components = inspector ? inspector->find("components") : nullptr;
        ASSERT(components);
        // Transform vive na seção própria do Inspector, não na lista genérica.
        const Json* transform = inspector->find("t");
        const bool shown = comp->string == "Transform3D"
            ? th.scene.components().transforms().find(th.selected) && transform && transform->find("px")
            : jFindStr(*components, "name", comp->string.c_str()) != nullptr;
        EXPECT_MSG(shown == allowed->boolean,
                   "O Inspector não reflete a regra para %s", comp->string.c_str());
        if (comp->string == "BodyComp" || comp->string == "InputMap") {
            const Json* section = jFindStr(*components, "name", comp->string.c_str());
            const Json* props = section ? section->find("props") : nullptr;
            ASSERT(props);
            const auto checkField = [&](const char* id, const char* label, const char* type,
                                        bool writable) {
                const Json* field = jFindStr(*props, "id", id);
                ASSERT(field);
                const Json* caption = field->find("k");
                const Json* kind = field->find("t");
                const Json* write = field->find("w");
                EXPECT(caption && caption->string == label);
                EXPECT(kind && kind->string == type);
                EXPECT(write && write->type == Json::Type::Bool && write->boolean == writable);
            };
            if (comp->string == "BodyComp") {
                // 1.2.13 (a fase de paridade): o shape/tipo/perfil são
                // ESCOLHAS ('e' — o enum da tabela de reflexão; os ids
                // canónicos continuam os MESMOS do .goni)
                checkField("shape", "forma", "e", true);
                checkField("velx", "vel x", "n", false);
                checkField("vely", "vel y", "n", false);
                checkField("grounded", "no chão", "b", false);
            } else {
                checkField("source", "fonte", "s", false);
            }
        }
        const Json* reason = entry.find("reason");
        if (allowed->boolean) {
            ++added;
            expectAttachEcho(after, req, wireHandle, comp->string);
        } else {
            ++blocked;
            ASSERT(reason && !reason->string.empty());
            expectAttachEcho(after, req, wireHandle, comp->string, reason->string);
        }
        std::printf("  attach host %-19s %s\n", comp->string.c_str(),
                    allowed->boolean ? "anexado (eco + Inspector)" : "bloqueado pelo catálogo");
    }
    std::printf("  attach host total: %zu entradas, %zu anexadas, %zu bloqueadas\n",
                list->items.size(), added, blocked);
    bridge::shutdown();
}

TEST(bridge_attach_ecos_correlacionados_refusas_e_reinicio) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Player");
    const Handle other = th.scene.create("Outro");
    const Handle stale = th.scene.create("Antigo");
    EXPECT(th.scene.destroy(stale));
    const Handle replacement = th.scene.create("Novo");
    EXPECT(stale.index == replacement.index && stale.generation != replacement.generation);
    th.selected = h;
    th.scene.components().add<Transform3D>(h);
    th.scene.components().add<InputMap>(other);   // não satisfaz a dependência noutro TIC
    bridge::install(th.host());
    bridge::frameTick(0.0f);
    Json snap;
    const std::string wireHandle = std::to_string(rawOf(h));

    ASSERT(sendCmd(attachCmd("needs-input", h, "TouchControls").c_str()));
    ASSERT(readBridgeSnapshot(snap));
    EXPECT(!findAttachEcho(snap, "needs-input"));   // aceite na fila, ainda não aplicado
    bridge::frameTick(0.0f);
    ASSERT(readBridgeSnapshot(snap));
    expectAttachEcho(snap, "needs-input", wireHandle, "TouchControls",
                     "Requer Input neste mesmo TIC. Adicione-o primeiro.");
    EXPECT(th.scene.components().touchControls().find(h) == nullptr);
    const Json* dirty = snap.find("dirty");
    EXPECT(dirty && !dirty->boolean);

    ASSERT(sendCmd(attachCmd("input", h, "InputMap").c_str()));
    ASSERT(sendCmd(attachCmd("touch", h, "TouchControls").c_str()));
    ASSERT(sendCmd(attachCmd("duplicate", h, "TouchControls").c_str()));
    ASSERT(sendCmd(attachCmd("transform", h, "Transform3D").c_str()));
    ASSERT(sendCmd(attachCmd("stale", stale, "AudioPlayer").c_str()));
    ASSERT(sendCmd(attachCmd("malformed", "4294967296.0", "AudioPlayer").c_str()));
    ASSERT(sendCmd(attachCmd("unknown", h, "ComponentNeverRegistered").c_str()));
    bridge::frameTick(0.0f);
    ASSERT(readBridgeSnapshot(snap));
    expectAttachEcho(snap, "input", wireHandle, "InputMap");
    expectAttachEcho(snap, "touch", wireHandle, "TouchControls");
    expectAttachEcho(snap, "duplicate", wireHandle, "TouchControls", "O TIC já tem este componente.");
    expectAttachEcho(snap, "transform", wireHandle, "Transform3D", "O TIC já tem este componente.");
    expectAttachEcho(snap, "stale", std::to_string(rawOf(stale)), "AudioPlayer",
                     "O TIC já não existe na cena.");
    expectAttachEcho(snap, "malformed", "0", "AudioPlayer", "Identificador do TIC inválido.");
    expectAttachEcho(snap, "unknown", wireHandle, "ComponentNeverRegistered",
                     "O componente não faz parte do registo da engine.");
    EXPECT(th.scene.components().touchControls().find(h) != nullptr);
    EXPECT(th.scene.components().audioPlayers().find(replacement) == nullptr);
    dirty = snap.find("dirty");
    EXPECT(dirty && dirty->boolean);

    bridge::Host noScene = th.host();
    noScene.scene = nullptr;
    bridge::install(noScene);    // não volta a publicar pedidos da instalação anterior
    ASSERT(sendCmd(attachCmd("no-scene", h, "AudioPlayer").c_str()));
    bridge::frameTick(0.0f);
    ASSERT(readBridgeSnapshot(snap));
    EXPECT(!findAttachEcho(snap, "input"));
    expectAttachEcho(snap, "no-scene", wireHandle, "AudioPlayer", "Não há uma cena ativa.");
    bridge::shutdown();
    EXPECT(!sendCmd(attachCmd("no-bridge", h, "AudioPlayer").c_str()));
}

// SETCOMPONENTPROP: a escrita REAL com as MESMAS clamps do Inspector C++
// (fov 1..170, volume 0..1, direção do vento NORMALIZADA) + o clima
// RE-APLICANDO ao emissor do MESMO TIC (a FONTE ÚNICA)
TEST(bridge_set_component_prop) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Cam");
    th.scene.components().add<Transform3D>(h);
    th.scene.components().add<CameraComp>(h);
    AudioPlayer* ap = th.scene.components().add<AudioPlayer>(h);
    WindTIC* w = th.scene.components().add<WindTIC>(h);
    ParticleEmitter* pe = th.scene.components().add<ParticleEmitter>(h);
    AmbientEnvironment* ae = th.scene.components().add<AmbientEnvironment>(h);
    bridge::install(th.host());
    char cmd[200];
    // fov → escrita + clamp ao teto
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"Camera\",\"prop\":\"fov\",\"value\":95}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(th.scene.components().cameras().find(h)->fovY, 95.0f));
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"Camera\",\"prop\":\"fov\",\"value\":500}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(th.scene.components().cameras().find(h)->fovY,
                         CameraComp::kMaxFov));
    // volume → clamp a [0,1]
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"AudioPlayer\",\"prop\":\"volume\","
                  "\"value\":3}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(ap->volume, 1.0f));
    // vento → a direção NORMALIZA (a clampFields da casa)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"WindTIC\",\"prop\":\"dir\","
                  "\"value\":[2,0,0]}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(w->windDirection[0], 1.0f, 1e-4f));
    EXPECT(test::nearEqF(w->windDirection[1], 0.0f, 1e-4f));
    // clima chuva → o PE do MESMO TIC MUDA (applyWeatherToTarget — a FONTE
    // ÚNICA; o count do dono 1500)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"AmbientEnvironment\",\"prop\":\"weather\","
                  "\"value\":\"chuva\"}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(ae->weatherType == AmbientEnvironment::kWeatherRain);
    // o count do preset ESCALA pela intensidade (kRainCount × 0.5 default)
    EXPECT(pe->maxParticles == static_cast<i32>(
        static_cast<f32>(AmbientEnvironment::kRainCount) * ae->intensity));
    EXPECT(test::nearEqF(pe->velocity[1], -18.0f));   // a chuva CAI
    // prop FORA da lista branca → recusa honesta (nada muda)
    const f32 lodAntes =
        th.scene.components().meshRenderers().find(h) ? 1.0f : 0.0f;
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setComponentProp\",\"handle\":%llu,"
                  "\"component\":\"Camera\",\"prop\":\"fovY\",\"value\":10}",
                  static_cast<unsigned long long>(rawOf(h)));
    tickForSnapshot(th, cmd);
    EXPECT(test::nearEqF(th.scene.components().cameras().find(h)->fovY,
                         CameraComp::kMaxFov));   // inalterado (a última escrita)
    (void)lodAntes;
    bridge::shutdown();
}

// os metadados das props: o inspector traz id/tipo/editável — a UI distingue
// o editável do «só leitura» SEM adivinhar
TEST(bridge_inspector_props_metadados) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Cam");
    th.scene.components().add<Transform3D>(h);
    th.scene.components().add<CameraComp>(h);
    bridge::install(th.host());
    char cmd[128];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"select\",\"handle\":%llu}",
                  static_cast<unsigned long long>(rawOf(h)));
    const std::string s = tickForSnapshot(th, cmd);
    Json j;
    EXPECT(Json::parse(s.c_str(), s.size(), j));
    const Json* insp = jFind(j, "inspector");
    EXPECT(insp != nullptr);
    const Json* comps = jFind(*insp, "components");
    EXPECT(comps != nullptr);
    const Json* cam = jFindStr(*comps, "name", "Camera");
    EXPECT(cam != nullptr);
    const Json* props = jFind(*cam, "props");
    EXPECT(props != nullptr);
    // o fov é editável (w=1, tipo n, com limites); a direção do vento… o
    // mesmo padrão por propriedade
    const Json* fov = jFindStr(*props, "id", "fov");
    EXPECT(fov != nullptr);
    const Json* w = jFind(*fov, "w");
    EXPECT(w != nullptr && w->type == Json::Type::Bool && w->boolean);
    const Json* mn = jFind(*fov, "min");
    const Json* mx = jFind(*fov, "max");
    EXPECT(mn != nullptr && mx != nullptr);
    EXPECT(test::nearEqF(static_cast<f32>(mn->number), CameraComp::kMinFov));
    EXPECT(test::nearEqF(static_cast<f32>(mx->number), CameraComp::kMaxFov));
    bridge::shutdown();
}

// UNDO/REDO/DUPLICATE/SAVE/REPARENT/SNAP — os comandos chegam ao Host (os
// MESMOS caminhos dos botões C++)
TEST(bridge_undo_redo_duplicate_save_reparent_snap) {
    bridge::shutdown();
    TestHost th;
    const Handle a = th.scene.create("Pai");
    th.scene.components().add<Transform3D>(a);
    const Handle b = th.scene.create("Filho");
    th.scene.components().add<Transform3D>(b);
    th.canUndo = true;
    th.undoRet = a;
    th.redoRet = b;
    bridge::install(th.host());
    tickForSnapshot(th, "{\"op\":\"undo\"}");
    EXPECT(th.undoCalls == 1);
    tickForSnapshot(th, "{\"op\":\"redo\"}");
    EXPECT(th.redoCalls == 1);
    // duplicate
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"duplicateTic\",\"handle\":%llu}",
                  static_cast<unsigned long long>(rawOf(a)));
    const std::string s = tickForSnapshot(th, cmd);
    EXPECT(th.duplicateCalls == 1);
    EXPECT(s.find("Pai.001") != std::string::npos);
    // save (o resultado ok volta no anel fs)
    const std::string s2 = tickForSnapshot(th, "{\"op\":\"saveScene\",\"reqId\":7}");
    EXPECT(th.saveCalls == 1);
    EXPECT(s2.find("guardado") != std::string::npos);
    // reparent (o filho PARA o pai; 0 = raiz)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"reparentTic\",\"handle\":%llu,\"parent\":%llu}",
                  static_cast<unsigned long long>(rawOf(b)),
                  static_cast<unsigned long long>(rawOf(a)));
    tickForSnapshot(th, cmd);
    EXPECT(th.reparentCalls == 1);
    EXPECT(th.scene.get(b)->parent == static_cast<i32>(a.index));
    // o snap
    tickForSnapshot(th, "{\"op\":\"setSnap\",\"value\":0}");
    EXPECT(test::nearEqF(th.snapValue, 0.0f));
    // o snapshot publica o estado do editor (canUndo/canRedo/snap)
    Json j;
    EXPECT(Json::parse(s2.c_str(), s2.size(), j));
    const Json* ed = jFind(j, "editor");
    EXPECT(ed != nullptr);
    const Json* cu = jFind(*ed, "canUndo");
    EXPECT(cu != nullptr && cu->boolean);
    const Json* sn = jFind(*ed, "snap");
    EXPECT(sn != nullptr && test::nearEqF(static_cast<f32>(sn->number), 0.5f));
    bridge::shutdown();
}

// O DIRTY: a mutação acende, o save ok APAGA (o contrato do título «*»)
TEST(bridge_dirty_apaga_ao_gravar) {
    bridge::shutdown();
    TestHost th;
    const Handle h = th.scene.create("Alvo");
    Transform3D* tr = th.scene.components().add<Transform3D>(h);
    th.saveRet = true;
    bridge::install(th.host());
    // boot limpo
    std::string s = tickForSnapshot(th, "{\"op\":\"ping\"}");
    EXPECT(s.find("\"dirty\":false") != std::string::npos);
    // mutação → sujo
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTransform\",\"handle\":%llu,"
                  "\"field\":\"px\",\"value\":5}",
                  static_cast<unsigned long long>(rawOf(h)));
    s = tickForSnapshot(th, cmd);
    EXPECT(s.find("\"dirty\":true") != std::string::npos);
    EXPECT(test::nearEqF(tr->pos.x, 5.0f));
    // save ok → limpo
    s = tickForSnapshot(th, "{\"op\":\"saveScene\",\"reqId\":9}");
    EXPECT(s.find("\"dirty\":false") != std::string::npos);
    // save FALHADO → continua sujo
    th.saveRet = false;
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"setTransform\",\"handle\":%llu,"
                  "\"field\":\"px\",\"value\":6}",
                  static_cast<unsigned long long>(rawOf(h)));
    s = tickForSnapshot(th, cmd);
    EXPECT(s.find("\"dirty\":true") != std::string::npos);
    s = tickForSnapshot(th, "{\"op\":\"saveScene\",\"reqId\":10}");
    EXPECT(s.find("\"dirty\":true") != std::string::npos);
    bridge::shutdown();
}

// ===========================================================================
// ILLUSION 1.2.0 (STAGE 1.2) — O RECT DO VIEWPORT COMPOSE
// ===========================================================================
// O modelo de medida AUTORITÁTIVO do espaço de trabalho: a UI Compose
// publica o rect do BURACO do viewport (px, coords da superfície) e a
// engine recorta o pass 3D/o aspect/o gizmo/o orbit/o pick por ELE. A
// 1.1.0 desenhava o 3D no rect LEGADO do editor C++ — a cena RECORTADA
// atrás dos painéis no landscape do C33 (a regressão que abriu a 1.2.0).
// O protocolo SEGUE 2 (o campo é ADITIVO no snapshot; o decode 1.1.0
// ignora-o sem mentir) — aferrado AQUI para não subir por descuido.

// o comando ACEITA o rect, o eco volta no snapshot e o accessor entrega
// os 4 números EXATOS que a UI publicou (o par comando→eco do contrato)
TEST(bridge_viewport_rect_comando_e_eco) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    // antes de publicar: SEM rect (a engine segue o fallback panelsRect)
    f32 vr[4] = {1, 2, 3, 4};
    EXPECT(!bridge::composeViewportRect(vr));
    std::string s = tickForSnapshot(
        th, "{\"op\":\"viewportRect\",\"x\":548.0,\"y\":92.0,"
            "\"w\":432.0,\"h\":536.0}");
    // o eco: ok=true com os 4 números (a UI CONFIRMA a aceitação)
    EXPECT(s.find("\"viewport\"") != std::string::npos);
    EXPECT(s.find("\"ok\":true") != std::string::npos);
    EXPECT(s.find("\"x\":548") != std::string::npos);
    EXPECT(s.find("\"y\":92") != std::string::npos);
    EXPECT(s.find("\"w\":432") != std::string::npos);
    EXPECT(s.find("\"h\":536") != std::string::npos);
    // o accessor: os números EXATOS (o main.cpp recorta o 3D por aqui)
    EXPECT(bridge::composeViewportRect(vr));
    EXPECT(test::nearEqF(vr[0], 548.0f));
    EXPECT(test::nearEqF(vr[1], 92.0f));
    EXPECT(test::nearEqF(vr[2], 432.0f));
    EXPECT(test::nearEqF(vr[3], 536.0f));
    // o rect NÃO sobrevive a um re-install (o layout recomeça limpo)
    bridge::install(th.host());
    EXPECT(!bridge::composeViewportRect(vr));
    bridge::shutdown();
}

// o lixo é RECUSADO (w/h < 1px ou NaN — um layout a meio da rotação não
// pode mandar a engine desenhar num rect impossível) e o eco diz ok:false
TEST(bridge_viewport_rect_recusa_lixo) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    std::string s = tickForSnapshot(
        th, "{\"op\":\"viewportRect\",\"x\":10.0,\"y\":10.0,"
            "\"w\":0.0,\"h\":100.0}");
    EXPECT(s.find("\"viewport\"") != std::string::npos);
    EXPECT(s.find("\"ok\":false") != std::string::npos);
    f32 vr[4];
    EXPECT(!bridge::composeViewportRect(vr));
    bridge::shutdown();
}

// o CLAMP PURO (a engine não confia em números de fora): interseção com
// o content-rect; resultado menor que o piso = invalid; o bom passa EXATO
TEST(bridge_viewport_rect_clamp_puro) {
    f32 o[4];
    // o rect saudável DENTRO do content: passa intocado
    EXPECT(bridge::clampViewportToContent(100, 50, 400, 300, 800, 360, o));
    EXPECT(test::nearEqF(o[0], 100.0f));
    EXPECT(test::nearEqF(o[1], 50.0f));
    EXPECT(test::nearEqF(o[2], 400.0f));
    EXPECT(test::nearEqF(o[3], 300.0f));
    // o rect que SANGRA pelo bordo (a rotação por um frame): CLAMPADO ao
    // content — nunca desenha fora da superfície
    EXPECT(bridge::clampViewportToContent(-40, -20, 500, 300, 800, 360, o));
    EXPECT(test::nearEqF(o[0], 0.0f));
    EXPECT(test::nearEqF(o[1], 0.0f));
    EXPECT(test::nearEqF(o[2], 460.0f));
    EXPECT(test::nearEqF(o[3], 280.0f));
    EXPECT(bridge::clampViewportToContent(700, 0, 400, 360, 800, 360, o));
    EXPECT(test::nearEqF(o[0], 700.0f));
    EXPECT(test::nearEqF(o[2], 100.0f));
    // o rect FORA do content (colapsado/ruído): invalid honesto
    EXPECT(!bridge::clampViewportToContent(900, 0, 100, 100, 800, 360, o));
    // o micro-rect (abaixo do piso de 8px): invalid honesto
    EXPECT(!bridge::clampViewportToContent(0, 0, 4, 200, 800, 360, o));
    // o content IMPOSSÍVEL: invalid honesto
    EXPECT(!bridge::clampViewportToContent(0, 0, 100, 100, 0, 0, o));
}

namespace {
Json execScriptCommand(const char* op, int req, Handle h = Handle::invalid(),
                       const char* rel = nullptr, const std::string* text = nullptr,
                       const char* name = nullptr, Json value = {}) {
    Json cmd = Json::makeObject();
    cmd.addMember("op", Json::makeString(op));
    cmd.addMember("reqId", Json::makeNumber(req));
    if (h.valid()) cmd.addMember("handle", Json::makeString(std::to_string(rawOf(h))));
    if (rel) cmd.addMember("rel", Json::makeString(rel));
    if (text) cmd.addMember("text", Json::makeString(*text));
    if (name) {
        cmd.addMember("name", Json::makeString(name));
        cmd.addMember("value", std::move(value));
    }
    EXPECT(sendCmd(cmd.dump().c_str()));
    bridge::frameTick(0.016f);
    Json snap;
    const auto raw = bridge::snapshotCopy();
    EXPECT(Json::parse(raw.data(), raw.size(), snap));
    const auto* results = snap.find("fsResults");
    if (results) {
        for (const auto& result : results->items) {
            const auto* id = result.find("reqId");
            if (id && id->number == req) return result;
        }
    }
    EXPECT(false);
    return {};
}

bool scriptOK(const Json& result) {
    const auto* ok = result.find("ok");
    return ok && ok->boolean;
}

Json scriptInspector() {
    Json snap;
    const auto raw = bridge::snapshotCopy();
    EXPECT(Json::parse(raw.data(), raw.size(), snap));
    if (const auto* insp = snap.find("inspector")) {
        if (const auto* components = insp->find("components")) {
            for (const auto& c : components->items) {
                if (c.find("name") && c.find("name")->string == "Script") return c;
            }
        }
    }
    EXPECT(false);
    return {};
}

std::string scriptResultText(const Json& result) {
    const auto* data = result.find("data");
    const auto* text = data ? data->find("text") : nullptr;
    EXPECT(text != nullptr);
    return text ? text->string : "";
}

void expectDiagnostic(const Json& result, int line) {
    EXPECT(scriptOK(result));
    const auto* data = result.find("data");
    const auto* lineJson = data ? data->find("line") : nullptr;
    const auto* message = data ? data->find("message") : nullptr;
    EXPECT(lineJson && lineJson->number == line);
    EXPECT(message && (line == 0 ? message->string.empty() : !message->string.empty()));
}
} // namespace

TEST(bridge_script_saf_file_and_association_roundtrip) {
    bridge::shutdown();
    TestHost th;
    FakeSafIo provider;
    SafStorage storage(&provider, "content://tree/test");
    th.overrideStorage = &storage;
    const Handle first = th.scene.create("Primeiro");
    const Handle second = th.scene.create("Segundo");
    auto* sc1 = th.scene.components().add<ScriptComp>(first);
    th.scene.components().add<ScriptComp>(second);
    th.selected = first;
    bridge::install(th.host());

    const std::string skeleton = editor::scriptwin::kSkeleton;
    constexpr const char* rel = "scripts/jogador.voni";
    auto result = execScriptCommand("scriptOpen", 101, first);
    EXPECT(scriptOK(result) && scriptResultText(result) == skeleton);
    const Json before = scriptInspector();
    EXPECT(before.find("hasSource") && !before.find("hasSource")->boolean);
    result = execScriptCommand("scriptCreate", 102, first, rel);
    EXPECT(scriptOK(result) && scriptResultText(result) == skeleton);
    // Reacquire storage-of pointers after adding components.
    sc1 = th.scene.components().scripts().find(first);
    EXPECT(sc1 && sc1->sourceFile == rel);
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 103, {}, rel)));
    EXPECT(scriptOK(execScriptCommand("scriptAttach", 104, second, rel)));

    const std::string src = "v#@+nome:Txt=\"ação\"\n" + skeleton;
    expectDiagnostic(execScriptCommand("scriptSave", 105, {}, rel, &src), 0);
    EXPECT(sc1 && sc1->source == src);
    EXPECT(th.scene.components().scripts().find(second)->source == src);
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 107, {}, rel)));
    EXPECT(th.refreshCatalogCalls == 1);
    std::string stored;
    // New SAF storage instance exercises the actual provider path and on-disk names.
    SafStorage reopenedStorage(&provider, "content://tree/test");
    EXPECT(reopenedStorage.readText(rel, stored) && stored == src);
    EXPECT(scriptResultText(execScriptCommand("scriptOpen", 106, first)) == src);
    const Json script = scriptInspector();
    EXPECT(script.find("file") && script.find("file")->string == rel);
    EXPECT(script.find("hasSource") && script.find("hasSource")->boolean);
    EXPECT(script.find("exports") && script.find("exports")->items.empty()); // Save did not Run.

    Scene reopened;
    EXPECT(SceneSerializer::loadText(reopened, SceneSerializer::dump(th.scene), {}));
    const ScriptComp* sc = reopened.components().scripts().find(reopened.find("Primeiro"));
    EXPECT(sc && sc->sourceFile == rel && sc->source == src && sc->sourceSaved);
    bridge::shutdown();
}

TEST(bridge_script_compiler_run_and_export_guards) {
    bridge::shutdown();
    TestHost th;
    const Handle tic = th.scene.create("Programa");
    th.selected = tic;
    auto* sc = th.scene.components().add<ScriptComp>(tic);
    bridge::install(th.host());
    const std::string bad = "v++x=1\nv#y:Float=1.0\n";
    expectDiagnostic(execScriptCommand("scriptCheck", 201, {}, nullptr, &bad), 2);
    EXPECT(sc && sc->source.empty());
    // Invalid source is still user data: Save and diagnostics are orthogonal.
    expectDiagnostic(execScriptCommand("scriptSave", 202, tic, "", &bad), 2);
    EXPECT(scriptResultText(execScriptCommand("scriptOpen", 203, tic)) == bad);
    expectDiagnostic(execScriptCommand("scriptRun", 204, tic), 2);

    const std::string good = R"VONI(v++@+vida=100
v++privada=2
central main { on moment { } allmoments { vida+=1 } }
)VONI";
    expectDiagnostic(execScriptCommand("scriptSave", 205, tic, "", &good), 0);
    expectDiagnostic(execScriptCommand("scriptRun", 206, tic), 0);
    EXPECT(th.voni.editorRunning(tic));
    EXPECT(!scriptOK(execScriptCommand("scriptSetExport", 207, tic, nullptr, nullptr,
                                      "privada", Json::makeNumber(42))));
    EXPECT(!scriptOK(execScriptCommand("scriptSetExport", 208, tic, nullptr, nullptr,
                                      "vida", Json::makeNumber(4.5))));
    EXPECT(scriptOK(execScriptCommand("scriptSetExport", 209, tic, nullptr, nullptr,
                                     "vida", Json::makeNumber(42))));
    // SetExport changes the existing VM; the real frame consumes the new value.
    th.voni.tick(th.scene, 0.016f);
    auto vars = th.voni.exported(th.scene, tic);
    EXPECT(vars.size() == 1 && vars[0].value.i == 43);
    const Json inspector = scriptInspector();
    auto* exports = inspector.find("exports");
    EXPECT(exports && exports->items.size() == 1);
    if (exports && exports->items.size() == 1) {
        const auto& var = exports->items.front();
        EXPECT(var.find("value") && var.find("value")->number == 42);
        EXPECT(var.find("writable") && var.find("writable")->boolean);
    }
    // Saving new source must not rerun or overwrite the active VM.
    const std::string empty;
    expectDiagnostic(execScriptCommand("scriptSave", 210, tic, "", &empty), 0);
    EXPECT(th.voni.editorRunning(tic));
    EXPECT(scriptResultText(execScriptCommand("scriptOpen", 211, tic)).empty());
    EXPECT(scriptOK(execScriptCommand("scriptStop", 212, tic)));
    EXPECT(!th.voni.editorRunning(tic));
    EXPECT(!scriptOK(execScriptCommand("scriptSetExport", 213, tic, nullptr, nullptr,
                                      "vida", Json::makeNumber(42))));
    bridge::shutdown();
}

TEST(bridge_script_refuses_unsafe_paths_storage_failure_and_stale_handles) {
    bridge::shutdown();
    TestHost th;
    const Handle tic = th.scene.create("Programa");
    const Handle noScript = th.scene.create("SemScript");
    auto* sc = th.scene.components().add<ScriptComp>(tic);
    bridge::install(th.host());
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 301, tic, "../fora.voni")));
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 302, tic, "/fora.voni")));
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 303, tic, "project.goni")));
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 304, noScript, "x.voni")));
    th.storage.failProbe = true;
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 305, tic, "x.voni")));
    th.storage.failProbe = false;
    th.storage.failWrites = true;
    EXPECT(!scriptOK(execScriptCommand("scriptCreate", 306, tic, "x.voni")));
    EXPECT(sc && sc->source.empty() && sc->sourceFile.empty());
    EXPECT(th.storage.files.empty());
    EXPECT(th.scene.destroy(tic));
    EXPECT(!scriptOK(execScriptCommand("scriptOpen", 307, tic)));
    th.storage.files["long.voni"] = std::string(128 * 1024 + 1, ' ');
    EXPECT(!scriptOK(execScriptCommand("scriptOpen", 308, {}, "long.voni")));
    th.storage.files["binary.voni"] = std::string("a\0b", 3);
    EXPECT(!scriptOK(execScriptCommand("scriptOpen", 309, {}, "binary.voni")));
    bridge::shutdown();
}

// ---------------------------------------------------------------------------
// 1.3.0 (AUDITORIA-TPS §6/§0) — AS CENAS + O DIÁLOGO DO AUTO-SAVE NA BRIDGE
// Os 5 ops chegam ao Host (os MESMOS motores dos menus C++ no device), a
// LISTA publica no snapshot com os nomes de EXIBIÇÃO (basename sem
// extensão), o ask do auto-save acorda o campo aditivo e as 2 escolhas
// chamam o Host; os índices/nomes inválidos são RECUSADOS honestos.
// ---------------------------------------------------------------------------
TEST(bridge_cenas_os_5_ops_a_lista_e_o_autosave) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    bridge::frameTick(0.0f);

    // --- os 5 OPS chegam ao Host com os argumentos CERTOS ---------------
    Json r = fsReply(th, R"({"op":"sceneCreate","name":"nivel2","reqId":201})", 201);
    EXPECT(th.sceneCreateCalls == 1 && th.sceneCreateName == "nivel2");
    EXPECT(r.find("ok") && r.find("ok")->boolean);   // o eco positivo do anel fs
    r = fsReply(th, R"({"op":"sceneRename","idx":1,"name":"boss","reqId":202})", 202);
    EXPECT(th.sceneRenameCalls == 1 && th.sceneRenameIdx == 1 &&
           th.sceneRenameName == "boss");
    r = fsReply(th, R"({"op":"sceneDuplicate","idx":0,"reqId":203})", 203);
    EXPECT(th.sceneDuplicateCalls == 1 && th.sceneDuplicateIdx == 0);
    r = fsReply(th, R"({"op":"sceneSwitch","idx":2,"reqId":204})", 204);
    EXPECT(th.sceneSwitchCalls == 1 && th.sceneSwitchIdx == 2);
    r = fsReply(th, R"({"op":"sceneDelete","idx":3,"reqId":205})", 205);
    EXPECT(th.sceneDeleteCalls == 1 && th.sceneDeleteIdx == 3);

    // a RECUSA da engine (a cena ATIVA não se apaga etc.) viaja no eco
    th.sceneDeleteRet = false;
    r = fsReply(th, R"({"op":"sceneDelete","idx":0,"reqId":206})", 206);
    EXPECT(r.find("ok") && !r.find("ok")->boolean);
    EXPECT(r.find("err") &&
           r.find("err")->string.find("recusou") != std::string::npos);
    th.sceneDeleteRet = true;

    // --- as VALIDAÇÕES da própria bridge (antes de acordar o Host) ------
    const int calls =
        th.sceneCreateCalls + th.sceneRenameCalls + th.sceneDuplicateCalls +
        th.sceneDeleteCalls + th.sceneSwitchCalls;
    r = fsReply(th, R"({"op":"sceneCreate","name":"","reqId":207})", 207);
    EXPECT(r.find("ok") && !r.find("ok")->boolean);
    r = fsReply(th, R"({"op":"sceneRename","idx":-1,"name":"x","reqId":208})", 208);
    EXPECT(r.find("ok") && !r.find("ok")->boolean);
    r = fsReply(th, R"({"op":"sceneSwitch","idx":2.5,"reqId":209})", 209);
    EXPECT(r.find("ok") && !r.find("ok")->boolean);
    EXPECT(th.sceneCreateCalls + th.sceneRenameCalls + th.sceneSwitchCalls +
           th.sceneDuplicateCalls + th.sceneDeleteCalls == calls);   // nada passou

    // --- a LISTA no snapshot (nomes de EXIBIÇÃO: basename sem extensão) --
    th.scenesList = {"scenes/main.goni", "scenes/boss.001.goni",
                     "scenes/fim.goni"};
    th.activeSceneIdx = 1;
    const std::string s =
        tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s.find("\"scenes\"") != std::string::npos);
    EXPECT(s.find("\"active\":1") != std::string::npos);
    // a lista NA ORDEM do manifesto, com os nomes de exibição
    EXPECT(s.find("\"list\":[\"main\",\"boss.001\",\"fim\"]") != std::string::npos);
    // sem cenas no host (a bridge velha): o campo fica VAZIO e honesto
    th.scenesList.clear();
    const std::string s2 =
        tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s2.find("\"scenes\"") == std::string::npos || s2.find("\"list\":[]") != std::string::npos);

    // --- o AUTO-SAVE: o ask acorda o campo; as escolhas chamam o Host ---
    const std::string s3 =
        tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s3.find("\"autosave\"") == std::string::npos);   // sem pedido: sem campo
    th.autosaveAskState = true;
    const std::string s4 =
        tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s4.find("\"autosave\"") != std::string::npos);
    EXPECT(s4.find("\"ask\":true") != std::string::npos);
    r = fsReply(th, R"({"op":"autosaveRecover","reqId":210})", 210);
    EXPECT(th.autosaveRecoverCalls == 1);
    EXPECT(r.find("data") && r.find("data")->string == "recuperado");
    th.autosaveRecoverRet = false;   // o ficheiro corrompido: eco honesto
    r = fsReply(th, R"({"op":"autosaveRecover","reqId":211})", 211);
    EXPECT(r.find("err") &&
           r.find("err")->string.find("corrompido") != std::string::npos);
    th.autosaveRecoverRet = true;
    r = fsReply(th, R"({"op":"autosaveDiscard","reqId":212})", 212);
    EXPECT(th.autosaveDiscardCalls == 1);
    EXPECT(r.find("data") && r.find("data")->string == "descartado");

    // o comando sem host instalado não crasha (o recuso honesto da bridge)
    bridge::shutdown();
    bridge::install(bridge::Host{});
    tickForSnapshot(th, R"({"op":"sceneCreate","name":"x","reqId":213})");
    tickForSnapshot(th, R"({"op":"sceneSwitch","idx":0,"reqId":214})");
    tickForSnapshot(th, R"({"op":"autosaveRecover","reqId":215})");
    tickForSnapshot(th, R"({"op":"autosaveDiscard","reqId":216})");
    bridge::shutdown();
}

// 1.3.2 (AUDITORIA-TPS §0/§4 · a PARTE C da linha TPS) — A PARIDADE DO
// EDITOR C++ QUE FALTAVA: o PAN de 1 dedo (a mãozinha), o alinhar-câmara
// à vista, o colar do clipboard e o import do HDRI — os 4 pelos MESMOS
// caminhos dos menus C++ (o Host é o GRAVADOR; o envelope valida ANTES).
TEST(bridge_132_a_paridade_pan_align_paste_e_hdri) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    bridge::frameTick(0.0f);

    // --- o PAN: o interruptor + o eco «editor.panMode» no snapshot ------
    std::string s = tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s.find("\"panMode\":false") != std::string::npos);   // parte desligado
    s = tickForSnapshot(th, "{\"op\":\"setPanMode\",\"on\":true}");
    EXPECT(th.setPanModeCalls == 1 && th.lastPanMode);
    EXPECT(s.find("\"panMode\":true") != std::string::npos);    // o eco acorda
    s = tickForSnapshot(th, "{\"op\":\"setPanMode\",\"on\":false}");
    EXPECT(th.setPanModeCalls == 2 && !th.lastPanMode);
    EXPECT(s.find("\"panMode\":false") != std::string::npos);
    // o valor AUSENTE recusa SEM acordar o host (a validação da bridge)
    tickForSnapshot(th, "{\"op\":\"setPanMode\"}");
    tickForSnapshot(th, "{\"op\":\"setPanMode\",\"on\":\"sim\"}");
    EXPECT(th.setPanModeCalls == 2);   // nada passou

    // --- o ALIGN: o host é chamado; o DIRTY acorda (o save vê) ----------
    s = tickForSnapshot(th, "{\"op\":\"alignCamToView\"}");
    EXPECT(th.alignCamCalls == 1);
    EXPECT(s.find("\"dirty\":true") != std::string::npos);
    th.alignCamRet = false;   // sem TIC selecionado: o host recusa honesto
    s = tickForSnapshot(th, "{\"op\":\"alignCamToView\"}");
    EXPECT(th.alignCamCalls == 2);   // o host foi MESMO chamado (o toast é dele)

    // --- o PASTE: o eco «editor.clip» + a chamada ------------------------
    s = tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s.find("\"clip\":false") != std::string::npos);      // vazio de fábrica
    th.clipState = true;   // o duplicateTic ARMOU o clipboard
    s = tickForSnapshot(th, "{\"op\":\"setGizmoMode\",\"mode\":0}");
    EXPECT(s.find("\"clip\":true") != std::string::npos);
    th.pasteRet = th.scene.create("Colado");
    s = tickForSnapshot(th, "{\"op\":\"pasteTic\"}");
    EXPECT(th.pasteCalls == 1);
    EXPECT(s.find("\"dirty\":true") != std::string::npos);
    th.pasteRet = Handle::invalid();   // nada no clipboard: o host recusa
    s = tickForSnapshot(th, "{\"op\":\"pasteTic\"}");
    EXPECT(th.pasteCalls == 2);   // o host foi MESMO chamado (o toast é dele)

    // --- o HDRI: o envelope validado ANTES de acordar o Host -------------
    const Handle hWe = th.scene.create("WE");
    th.envHdriMsg = "HDRI aplicado: textures/hdri_ceu.png";
    th.envHdriRet = true;
    char cmd[192];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"envHdri\",\"handle\":%llu,\"src\":\"/data/staged/ceu.png\",\"reqId\":300}",
                  static_cast<unsigned long long>(rawOf(hWe)));
    Json r = fsReply(th, cmd, 300);
    EXPECT(th.envHdriCalls == 1);
    EXPECT(th.envHdriSrc == "/data/staged/ceu.png");
    EXPECT(th.envHdriTic == hWe);
    EXPECT(r.find("ok") && r.find("ok")->boolean);
    EXPECT(r.find("data") && r.find("data")->find("msg") &&
           r.find("data")->find("msg")->string.find("ceu.png") !=
               std::string::npos);
    EXPECT(r.find("err") == nullptr);
    // as recusas do envelope (a bridge SEM acordar o host de novo)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"envHdri\",\"handle\":%llu,\"src\":\"relativa.png\",\"reqId\":301}",
                  static_cast<unsigned long long>(rawOf(hWe)));
    r = fsReply(th, cmd, 301);
    EXPECT(r.find("ok") && !r.find("ok")->boolean);
    EXPECT(r.find("err") &&
           r.find("err")->string.find("inv") != std::string::npos);
    r = fsReply(th, R"({"op":"envHdri","src":"/data/sem.png","reqId":302})", 302);
    EXPECT(!r.find("ok")->boolean);
    // a recusa HONESTA do host (sem TIC WorldEnvironment) viaja no eco
    th.envHdriRet = false;
    th.envHdriMsg = "seleciona um TIC WorldEnvironment";
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"envHdri\",\"handle\":%llu,\"src\":\"/data/hdr.hdr\",\"reqId\":303}",
                  static_cast<unsigned long long>(rawOf(hWe)));
    r = fsReply(th, cmd, 303);
    EXPECT(!r.find("ok")->boolean);
    EXPECT(r.find("err") &&
           r.find("err")->string.find("WorldEnvironment") != std::string::npos);

    // o comando sem host instalado não crasha (o recuso honesto da bridge)
    bridge::shutdown();
    bridge::install(bridge::Host{});
    tickForSnapshot(th, "{\"op\":\"setPanMode\",\"on\":true}");
    tickForSnapshot(th, "{\"op\":\"alignCamToView\"}");
    tickForSnapshot(th, "{\"op\":\"pasteTic\"}");
    tickForSnapshot(th, "{\"op\":\"envHdri\",\"handle\":1,\"src\":\"/x.png\",\"reqId\":304}");
    bridge::shutdown();
}
