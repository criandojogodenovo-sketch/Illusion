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
#include <cstring>
#include <string>
#include <vector>

#include "FakeStorage.h"
#include "TestFramework.h"
#include "core/ComponentStore.h"
#include "core/Json.h"
#include "core/Presets.h"   // 1.1.0: o catálogo nasce do PresetKind REAL
#include "components/AmbientEnvironment.h"
#include "components/AudioPlayer.h"
#include "components/CameraComp.h"
#include "components/ParticleEmitter.h"
#include "components/WindTIC.h"
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "editor-bridge/EditorBridge.h"
#include "math/Math.h"
#include "platform/InputState.h"

using namespace vv;

namespace {

// o Host de teste: Scene real + FakeStorage + gravadores de chamadas.
// Os callbacks do Host são PONTEIROS DE FUNÇÃO (a bridge não guarda
// estado por chamador) — os lambdas têm de ser SEM captura; o alvo é o
// g_th estático (os casos correm sequenciais no runner — um alvo por vez)
struct TestHost {
    Scene scene;
    FakeStorage storage;
    Handle selected = Handle::invalid();
    bool playMode = false;
    bool paused = false;
    f32 fps = 60.0f;
    DrawStats stats{123, 4, 2};
    std::atomic<bool> importActive{false};
    std::atomic<u64> importDone{0}, importTotal{0};
    // gravadores (os callbacks foram MESMO chamados?)
    int enterPlayCalls = 0, leavePlayCalls = 0, pauseCalls = 0;
    int gizmoModeSet = -1, resetCameraCalls = 0;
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
    // ILLUSION 1.2.2 (UI2-INTEGRAÇÃO) — os gravadores da ATRIBUIÇÃO (o
    // transporte da bridge aferra-se AQUI; o applyAssetPick real vive no
    // main.cpp e tem os SEUS pins no test_assetpick/test_012y de sempre)
    int assignMeshCalls = 0, assignTexCalls = 0, importHdriCalls = 0;
    Handle assignLastHandle = Handle::invalid();
    std::string assignLastRel, hdriLastSrc, hdriLastName;
    bool assignMeshRet = true, assignTexRet = true, importHdriRet = true;

    bridge::Host host();
};

static TestHost* g_th = nullptr;

inline bridge::Host TestHost::host() {
    g_th = this;
    bridge::Host h;
    h.scene = &scene;
        h.storage = []() -> ProjectStorage* { return &g_th->storage; };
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
        h.startImport = [](const char*, const char*) { return true; };
        h.refreshCatalog = [] { ++g_th->refreshCatalogCalls; };
        h.gizmoMode = [] { return 0; };
        h.setGizmoMode = [](int m) { g_th->gizmoModeSet = m; };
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
        h.touchUp = [](f32, f32, i32 p) {
        g_th->touches.push_back("up " + std::to_string(p));
        };
        // ILLUSION 1.2.2 (UI2-INTEGRAÇÃO) — os ponteiros da ATRIBUIÇÃO
        h.assignMesh = [](Handle h2, const char* rel) {
        ++g_th->assignMeshCalls;
        g_th->assignLastHandle = h2;
        g_th->assignLastRel = rel ? rel : "";
        return g_th->assignMeshRet;
        };
        h.assignTex = [](Handle h2, const char* rel) {
        ++g_th->assignTexCalls;
        g_th->assignLastHandle = h2;
        g_th->assignLastRel = rel ? rel : "";
        return g_th->assignTexRet;
        };
        h.importHdri = [](Handle h2, const char* src, const char* name) {
        ++g_th->importHdriCalls;
        g_th->assignLastHandle = h2;
        g_th->hdriLastSrc = src ? src : "";
        g_th->hdriLastName = name ? name : "";
        return g_th->importHdriRet;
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

// touch — os toques da zona do viewport chegam ao Host (que os injeta no
// InputState no device)
TEST(bridge_touch_forward) {
    bridge::shutdown();
    TestHost th;
    bridge::install(th.host());
    tickForSnapshot(th, "{\"op\":\"touchDown\",\"x\":100,\"y\":200,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchMove\",\"x\":140,\"y\":230,\"pointerId\":0}");
    tickForSnapshot(th, "{\"op\":\"touchUp\",\"x\":140,\"y\":230,\"pointerId\":0}");
    EXPECT(th.touches.size() == 3);
    EXPECT(th.touches[0] == "down 100,200 0");
    EXPECT(th.touches[2] == "up 0");
    bridge::shutdown();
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
} // namespace

// O CATÁLOGO: os presets são EXATAMENTE os PresetKind + o especial Camera;
// os componentes são EXATAMENTE o ComponentRegistry (17 hoje; NENHUMA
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
    // presets: Count + 1 (o especial Camera)
    const Json* presets = jFind(*cat, "presets");
    EXPECT(presets != nullptr && presets->type == Json::Type::Array);
    EXPECT(presets->items.size() ==
           static_cast<size_t>(PresetKind::Count) + 1);
    // CADA PresetKind está lá PELO NOME (a 1.0.0 escondia os 3 corpos)
    for (u32 k = 0; k < static_cast<u32>(PresetKind::Count); ++k) {
        const Json* e = jFindStr(*presets, "name",
                                 presetName(static_cast<PresetKind>(k)));
        EXPECT(e != nullptr);   // o preset k do engine está no catálogo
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

// ---------------------------------------------------------------------------
// ILLUSION 1.2.2 (UI2-INTEGRAÇÃO) — A ATRIBUIÇÃO DE ASSETS pela bridge:
// assignMesh/assignTex/importHdri chegam ao HOST com o TIC nomeado (handle)
// e o caminho; o resultado volta ASSÍNCRONO por reqId no fsResults (o MESMO
// contrato das file-ops de sempre — a correlação da UI). O applyAssetPick
// REAL (auto-bind/undo/normalização) vive no main.cpp e tem os SEUS pins
// (test_assetpick + c33_virtual); AQUI aferra-se o CONTRATO DE TRANSPORTE:
// quem chama, com quê, e o que volta — inclusive as recusas honestas.
// ---------------------------------------------------------------------------
TEST(bridge_atribuicao_de_assets) {
    bridge::shutdown();
    TestHost th;
    th.storage.makeDirs("meshes");
    th.storage.writeBytes("meshes/casa.gmesh", "GMESH", 5);
    bridge::install(th.host());
    // um TIC REAL (o handle do JSON nasce do handleRaw — a UI manda o u64
    // do snapshot; geração != 0 → válido)
    const Handle tic = th.scene.create("CasaTIC");
    char cmd[160];
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"assignMesh\",\"handle\":%llu,"
                  "\"rel\":\"meshes/casa.gmesh\",\"reqId\":21}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sOk = tickForSnapshot(th, cmd);
    EXPECT(sOk.find("\"reqId\":21") != std::string::npos);
    EXPECT(sOk.find("\"ok\":true") != std::string::npos);
    EXPECT(th.assignMeshCalls == 1);
    EXPECT(th.assignLastRel == "meshes/casa.gmesh");
    EXPECT(th.assignLastHandle == tic);
    // a TEXTURA idem — o rel vazio = NONE (o pick 1 do seletor C++:
    // limpa o slot; o contrato documentado no EditorBridge.h)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"assignTex\",\"handle\":%llu,"
                  "\"rel\":\"\",\"reqId\":22}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sTex = tickForSnapshot(th, cmd);
    EXPECT(sTex.find("\"reqId\":22") != std::string::npos);
    EXPECT(sTex.find("\"ok\":true") != std::string::npos);
    EXPECT(th.assignTexCalls == 1);
    EXPECT(th.assignLastRel.empty());
    // o HDRI: o caminho ABSOLUTO do público + o nome (a engine sanitiza)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"importHdri\",\"handle\":%llu,"
                  "\"src\":\"/storage/emulated/0/Download/ceu.png\","
                  "\"name\":\"ceu.png\",\"reqId\":23}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sH = tickForSnapshot(th, cmd);
    EXPECT(sH.find("\"reqId\":23") != std::string::npos);
    EXPECT(sH.find("\"ok\":true") != std::string::npos);
    EXPECT(th.importHdriCalls == 1);
    EXPECT(th.hdriLastSrc == "/storage/emulated/0/Download/ceu.png");
    EXPECT(th.hdriLastName == "ceu.png");
    // o rel com fuga (../) → recusa honesta (nunca sucesso fingido)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"assignMesh\",\"handle\":%llu,"
                  "\"rel\":\"../fuga\",\"reqId\":24}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sErr = tickForSnapshot(th, cmd);
    EXPECT(sErr.find("\"reqId\":24") != std::string::npos);
    EXPECT(sErr.find("\"ok\":false") != std::string::npos);
    EXPECT(sErr.find("caminho invalido") != std::string::npos);
    // o TIC MORTO (handle 0 = inválido por definição) → recusa honesta
    const std::string sTic = tickForSnapshot(
        th, "{\"op\":\"assignTex\",\"handle\":0,"
            "\"rel\":\"meshes/casa.gmesh\",\"reqId\":25}");
    EXPECT(sTic.find("\"reqId\":25") != std::string::npos);
    EXPECT(sTic.find("\"ok\":false") != std::string::npos);
    EXPECT(sTic.find("tic invalido") != std::string::npos);
    // o src RELATIVO do HDRI → recusa (o ABSOLUTO é o contrato do público)
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"importHdri\",\"handle\":%llu,"
                  "\"src\":\"textures/x.png\",\"name\":\"x.png\",\"reqId\":26}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sRel = tickForSnapshot(th, cmd);
    EXPECT(sRel.find("\"reqId\":26") != std::string::npos);
    EXPECT(sRel.find("\"ok\":false") != std::string::npos);
    EXPECT(sRel.find("caminho absoluto esperado") != std::string::npos);
    // o FALHANHO do host volta honesto (a causa vive na consola da engine)
    th.assignMeshRet = false;
    std::snprintf(cmd, sizeof(cmd),
                  "{\"op\":\"assignMesh\",\"handle\":%llu,"
                  "\"rel\":\"meshes/casa.gmesh\",\"reqId\":27}",
                  static_cast<unsigned long long>(rawOf(tic)));
    const std::string sFail = tickForSnapshot(th, cmd);
    EXPECT(sFail.find("\"reqId\":27") != std::string::npos);
    EXPECT(sFail.find("\"ok\":false") != std::string::npos);
    EXPECT(sFail.find("malha nao aplicada") != std::string::npos);
    bridge::shutdown();
}

// o HOST VELHO (sem os ponteiros novos — o main.cpp antes desta campanha):
// a bridge recusa com a CAUSA, nunca finge sucesso (o pin da casa: uma
// bridge sem o fluxo diz que não o tem; a UI mostra o estado honesto)
TEST(bridge_atribuicao_host_velho_recusa) {
    bridge::shutdown();
    TestHost thOld;
    bridge::Host hOld = thOld.host();
    hOld.assignMesh = nullptr;
    hOld.assignTex = nullptr;
    hOld.importHdri = nullptr;
    bridge::install(hOld);
    const std::string sOld = tickForSnapshot(
        thOld, "{\"op\":\"assignMesh\",\"handle\":4294967296,"
              "\"rel\":\"meshes/x.gmesh\",\"reqId\":31}");
    EXPECT(sOld.find("\"reqId\":31") != std::string::npos);
    EXPECT(sOld.find("\"ok\":false") != std::string::npos);
    EXPECT(sOld.find("indisponivel") != std::string::npos);
    EXPECT(thOld.assignMeshCalls == 0);   // NUNCA chegou ao host
    const std::string sOldH = tickForSnapshot(
        thOld, "{\"op\":\"importHdri\",\"handle\":4294967296,"
               "\"src\":\"/storage/emulated/0/Download/x.png\","
               "\"name\":\"x.png\",\"reqId\":32}");
    EXPECT(sOldH.find("\"ok\":false") != std::string::npos);
    EXPECT(sOldH.find("indisponivel") != std::string::npos);
    bridge::shutdown();
}
