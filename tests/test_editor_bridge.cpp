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
    EXPECT(p.find("ok 1 ") == 0);            // protocolo 1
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
    // protocolo
    EXPECT(j.members[0].first == "protocol");
    EXPECT((float)j.members[0].second.number == 1.0f);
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
