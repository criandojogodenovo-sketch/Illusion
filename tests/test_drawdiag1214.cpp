// tests/test_drawdiag1214.cpp — 1.2.14 (a fase de paridade do dono ·
// Bloco B): O DIAGNÓSTICO DO «PORQUÊ NÃO DESENHA».
//
// O print do dono (C33 1.2.9): «Água, Vegetação e Corda: aparecem na
// Hierarquia, NADA se vê» — e a Consola calava. Os pins da fase:
//   · O EDGE-TRIGGERED (render/DrawDiag): o motivo nasce 1×, muda 1×,
//     recupera 1× — e CALA quando nada muda (o spam por frame morre; o
//     teto de 64 entradas é o alocador estático da casa);
//   · A LINHA CHEGA À CONSOLA: o report escreve no engine.log — o tail
//     que a Consola do editor lê (o caminho que JÁ existia);
//   · A CORDA NO EDITOR (a CAUSA PROVADA no código): a física só avança
//     em Play (main.cpp: g_physics.enabled = playMode) — o (re)nascimento
//     da corda vivia DENTRO do tick, logo o editor ficava SEM corda até
//     ao 1.º Play. A birthPose (a FONTE ÚNICA em RopeComp.h) nasce AGORA
//     como função partilhada: o editor desenha a pose esticada do prego
//     desde o 1.º frame E o tick da física usa A MESMA fórmula (a prova:
//     duas cordas — uma nascida pelo tick, outra pela birthPose — são
//     IDÊNTICAS ponto a ponto).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.14.md):
//   M-Da — o report perde o edge-trigger (loga SEMPRE) → o pin 1
//          vermelho (o spam por frame ressuscita).
//   M-Db — a birthPose da física volta a duplicar a fórmula COM um
//          sinal trocado → o pin 3 vermelho (as poses divergem).
#include "TestFramework.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "components/RopeComp.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "physics/PhysicsSystem.h"
#include "platform/EngineLog.h"
#include "render/DrawDiag.h"

using namespace vv;

namespace {
bool nearEqF(f32 a, f32 b, f32 eps = 1e-4f) {
    return (a - b < eps) && (b - a < eps);
}
u64 rawOf(Handle h) {
    return (static_cast<u64>(h.generation) << 32) | h.index;
}
// o rmrf local (o molde do test_logs_crash — o helper não é partilhado)
void rmrfLocal(const char* dir) {
    std::string cmd = "rm -rf '";
    cmd += dir;
    cmd += "'";
    if (std::system(cmd.c_str()) != 0) {
        // best-effort (o dir pode não existir — é o pretendido)
    }
}
} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — o EDGE-TRIGGERED: nasce 1×, muda 1×, recupera 1×, cala
// ---------------------------------------------------------------------------
TEST(drawdiag_edge_triggered_um_report_por_mudanca) {
    drawdiag::resetForTest();
    const u64 k1 = 0x1111'0000'0001ULL;
    const u64 k2 = 0x2222'0000'0002ULL;

    // o NASCER do motivo (a 1.ª chamada com razão cria o estado)
    drawdiag::report(k1, "Lago", "Água", "a pegada (escala XZ do TIC) é ZERO");
    EXPECT(drawdiag::lastReasonOf(k1) != nullptr);
    EXPECT(std::strcmp(drawdiag::lastReasonOf(k1),
                       "a pegada (escala XZ do TIC) é ZERO") == 0);
    // A MESMA razão de novo: SILÊNCIO (o estado não mudou — o contrato
    // anti-spam; a afervel é o lastReason ESTÁVEL, 1 entrada no mapa E o
    // CONTADOR de linhas do log IMÓVEL — o spam por frame morre aqui)
    const unsigned long long linhasAteAqui = elog::lineCount();
    drawdiag::report(k1, "Lago", "Água", "a pegada (escala XZ do TIC) é ZERO");
    drawdiag::report(k1, "Lago", "Água", "a pegada (escala XZ do TIC) é ZERO");
    EXPECT(drawdiag::entryCountForTest() == 1);
    EXPECT(elog::lineCount() == linhasAteAqui);   // NENHUMA linha nova
    // a MUDANÇA de motivo (novo estado → nova linha)
    drawdiag::report(k1, "Lago", "Água", "o componente está inativo");
    EXPECT(std::strcmp(drawdiag::lastReasonOf(k1),
                       "o componente está inativo") == 0);
    EXPECT(drawdiag::entryCountForTest() == 1);
    // a RECUPERAÇÃO (nullptr limpa; a re-reportagem de nullptr cala)
    drawdiag::report(k1, "Lago", "Água", nullptr);
    EXPECT(drawdiag::lastReasonOf(k1) == nullptr);
    drawdiag::report(k1, "Lago", "Água", nullptr);
    EXPECT(drawdiag::entryCountForTest() == 1);
    // a SEGUNDA chave vive independente (o mapa é por TIC)
    drawdiag::report(k2, "Mato", "Vegetação", "densidade×raio dá 0 plantas");
    EXPECT(drawdiag::lastReasonOf(k2) != nullptr);
    EXPECT(drawdiag::lastReasonOf(k1) == nullptr);
    EXPECT(drawdiag::entryCountForTest() == 2);
    drawdiag::resetForTest();
}

// ---------------------------------------------------------------------------
// PIN 2 — o TETO de 64 entradas (o alocador estático nunca cresce)
// ---------------------------------------------------------------------------
TEST(drawdiag_teto_de_64_o_alocador_estatico) {
    drawdiag::resetForTest();
    for (u64 k = 1; k <= 70; ++k) {
        drawdiag::report(k, "T", "Água", "motivo");
    }
    EXPECT(drawdiag::entryCountForTest() == 64);   // o teto da casa
    // as 64 PRIMEIRAS vivem; a 70.ª não derruba nada
    EXPECT(drawdiag::lastReasonOf(1) != nullptr);
    EXPECT(drawdiag::lastReasonOf(64) != nullptr);
    EXPECT(drawdiag::lastReasonOf(70) == nullptr);
    drawdiag::resetForTest();
    EXPECT(drawdiag::entryCountForTest() == 0);
}

// ---------------------------------------------------------------------------
// PIN 3 — A LINHA CHEGA À CONSOLA: o report escreve no engine.log (o
// tail que a Consola lê — o caminho do snapshot "console")
// ---------------------------------------------------------------------------
TEST(drawdiag_a_linha_chega_ao_engine_log) {
    drawdiag::resetForTest();
    // o elog ATIVO (o molde do test_logs_crash — a Consola lê o ficheiro
    // vivo; sem init não há tail)
    rmrfLocal("test-drawdiag-logs");
    EXPECT(vv::elog::init("test-drawdiag-logs"));
    EXPECT(vv::elog::active());
    const unsigned long long antes = elog::lineCount();
    drawdiag::report(0xAABB'0000'0003ULL, "Lagoa", "Água",
                     "motivo de teste 1.2.14");
    const unsigned long long depois = elog::lineCount();
    EXPECT(depois > antes);   // a linha NASCEU no engine.log
    // o TAIL contém a linha com o nome do TIC e o motivo (o formato que a
    // Consola mostra ao dono)
    std::vector<std::string> tail;
    elog::readTail(tail, 40, nullptr);
    bool achou = false;
    for (const std::string& l : tail) {
        if (l.find("Lagoa") != std::string::npos &&
            l.find("motivo de teste 1.2.14") != std::string::npos &&
            l.find("NÃO desenha") != std::string::npos) {
            achou = true;
        }
    }
    EXPECT_MSG(achou, "a linha do diagnóstico não chegou ao tail do "
                      "engine.log (a Consola não a mostraria)");
    // a RECUPERAÇÃO também viaja (a linha «voltou a desenhar»)
    drawdiag::report(0xAABB'0000'0003ULL, "Lagoa", "Água", nullptr);
    elog::readTail(tail, 8, nullptr);
    bool achouR = false;
    for (const std::string& l : tail) {
        if (l.find("voltou a desenhar") != std::string::npos) {
            achouR = true;
        }
    }
    EXPECT_MSG(achouR, "a linha de recuperação não chegou ao tail");
    drawdiag::resetForTest();
}

// ---------------------------------------------------------------------------
// PIN 4 — A birthPose É A FONTE ÚNICA: o tick da física e a chamada
// direta nascem a MESMA corda (a causa do print «Corda: nada se vê» era
// o nascimento viver SÓ no tick — e a física só avançar em Play)
// ---------------------------------------------------------------------------
TEST(corda_birth_pose_a_fonte_unica_do_nascimento) {
    Scene s;
    // duas cordas GÉMEAS (mesmos parâmetros, mesmos pregos)
    const Handle hA = s.create("PeloTick");
    const Handle hB = s.create("PelaFuncao");
    for (const Handle h : {hA, hB}) {
        Transform3D* tr = s.get(h)->addComponent<Transform3D>();
        tr->pos = Vec3{1.0f, 5.0f, 2.0f};
        tr->updateWorld();
        RopeComp* rc = s.get(h)->addComponent<RopeComp>();
        rc->segments = 7;
        rc->length = 3.5f;
    }
    // A: nasce PELO TICK da física (o caminho de sempre) — dt ÍNFIMO
    // (1e-9 s: o passo verlet a·dt² ~ 1e-17 é NULO em float e a corda
    // nasce EM REPOUSO — o estado pós-tick é A POSE DE NASCIMENTO pura,
    // a comparável com a birthPose; o dt=0 sairia cedo no guarda do tick)
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, 1e-9f);
    // B: nasce PELA FUNÇÃO (o caminho NOVO do editor — sem física)
    s.get(hB)->getComponent<RopeComp>()->birthPose(Vec3{1.0f, 5.0f, 2.0f});
    const RopeComp* a = s.get(hA)->getComponent<RopeComp>();
    const RopeComp* b = s.get(hB)->getComponent<RopeComp>();
    // AS DUAS SÃO IDÊNTICAS ponto a ponto (a FONTE ÚNICA prova-se)
    EXPECT(a->init && b->init);
    EXPECT(a->pts.size() == 8 && b->pts.size() == 8);   // segments+1
    for (size_t i = 0; i < a->pts.size(); ++i) {
        EXPECT_MSG(nearEqF(a->pts[i].x, b->pts[i].x) &&
                       nearEqF(a->pts[i].y, b->pts[i].y) &&
                       nearEqF(a->pts[i].z, b->pts[i].z),
                   "o ponto %zu divergiu entre o tick e a birthPose", i);
    }
    // a GEOMETRIA da pose: o prego na origem, esticada PARA BAIXO pelo
    // comprimento total (a pose honesta que o editor passa a mostrar)
    EXPECT(nearEqF(b->pts[0].y, 5.0f));
    EXPECT(nearEqF(b->pts.back().y, 5.0f - 3.5f, 1e-3f));
    EXPECT(nearEqF(b->pts.back().x, 1.0f) && nearEqF(b->pts.back().z, 2.0f));
    // o resetRuntime mata a pose (a edição re-nasce — o contrato de
    // sempre) e a birthPose devolve-a
    s.get(hB)->getComponent<RopeComp>()->resetRuntime();
    EXPECT(!b->init && b->pts.empty());
    s.get(hB)->getComponent<RopeComp>()->birthPose(Vec3{1.0f, 5.0f, 2.0f});
    EXPECT(b->init && b->pts.size() == 8);
}

// ---------------------------------------------------------------------------
// PIN 5 — o EDITOR sem física TEM corda: a birthPose chamada pelo draw
// (o contrato do Bloco B — a prova do caminho REAL é a FASE 1.2.14 do
// c33_virtual, que corre o drawTics do main.cpp; AQUI afervel-se o
// contrato puro: !init + birthPose = geometria desenhável)
// ---------------------------------------------------------------------------
TEST(corda_no_editor_a_geometria_existe_sem_fisica) {
    Scene s;
    const Handle h = s.create("Varal");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{0.0f, 2.0f, 0.0f};
    tr->updateWorld();
    RopeComp* rc = s.get(h)->addComponent<RopeComp>();
    rc->segments = 4;
    rc->length = 2.0f;
    // ANTES do Bloco B: o editor via !init → pts VAZIO → nada desenhava
    // (a física desligada fora do Play nunca chamava o nascimento)
    EXPECT(!rc->init && rc->pts.size() < 2);
    // O CAMINHO DO EDITOR (o mesmo código que o drawTics chama): a pose
    // nasce NA HORA, sem física — a corda PASSA a existir no editor
    rc->birthPose(Vec3{tr->world.m[12], tr->world.m[13], tr->world.m[14]});
    EXPECT(rc->init);
    EXPECT(rc->pts.size() >= 2);   // o mínimo do RopeRender.draw
    EXPECT(rc->pts.size() == 5);   // 4 elos + o prego
    (void)tr;
}

// ---------------------------------------------------------------------------
// 1.2.20 (Bloco A): A LINHA POSITIVA — o reportDrawn loga O QUE O PASSE
// FEZ (draws/vértices/pos/escala) 1× por nascimento; um motivo NOVO apaga
// a positiva e a RECUPERAÇÃO volta a logá-la (o par honesto na Consola)
// ---------------------------------------------------------------------------
TEST(drawdiag_1220_a_linha_positiva_edge_triggered) {
    drawdiag::resetForTest();
    const u64 k = 0x3333'0000'0003ULL;
    const f32 pos[3] = {7.25f, 0.0f, -3.5f};
    const f32 scl[3] = {4.0f, 1.0f, 4.0f};

    // o 1.º draw loga a linha POSITIVA (1 linha)
    const unsigned long long antes = elog::lineCount();
    drawdiag::reportDrawn(k, "Lago", "Água", 1u, 384u, pos, scl);
    EXPECT(elog::lineCount() == antes + 1u);
    // o MESMO draw no frame seguinte: SILÊNCIO (o anti-spam da casa)
    drawdiag::reportDrawn(k, "Lago", "Água", 1u, 384u, pos, scl);
    drawdiag::reportDrawn(k, "Lago", "Água", 1u, 384u, pos, scl);
    EXPECT(elog::lineCount() == antes + 1u);
    EXPECT(drawdiag::lastReasonOf(k) == nullptr);   // desenhando (limpo)

    // o MOTIVO novo (a água deixa de desenhar): 1 linha do motivo E a
    // positiva APAGA (a recuperação volta a logá-la)
    drawdiag::report(k, "Lago", "Água", "a camada da geometria está desligada");
    EXPECT(drawdiag::lastReasonOf(k) != nullptr);
    const unsigned long long depois = elog::lineCount();

    // a RECUPERAÇÃO: o report(nullptr) loga 1× E o reportDrawn SEGUINTE
    // volta a logar a positiva (o par honesto: «voltou a desenhar» + o
    // que o passe fez)
    drawdiag::report(k, "Lago", "Água", nullptr);
    const unsigned long long posRec = elog::lineCount();
    EXPECT(posRec == depois + 1u);
    drawdiag::reportDrawn(k, "Lago", "Água", 1u, 384u, pos, scl);
    EXPECT(elog::lineCount() == posRec + 1u);   // a positiva RE-LOGOU
    // e o silêncio volta (o estado estável não loga nada)
    drawdiag::reportDrawn(k, "Lago", "Água", 1u, 384u, pos, scl);
    EXPECT(elog::lineCount() == posRec + 1u);
    drawdiag::resetForTest();
}

TEST(drawdiag_1220_a_positiva_chega_ao_engine_log) {
    drawdiag::resetForTest();
    rmrfLocal("test-drawdiag-logs");
    EXPECT(vv::elog::init("test-drawdiag-logs"));
    const f32 pos[3] = {1.0f, 2.0f, 3.0f};
    const f32 scl[3] = {4.0f, 1.0f, 4.0f};
    drawdiag::reportDrawn(0x4444'0000'0004ULL, "Lago", "Água", 1u, 384u,
                          pos, scl);
    // a linha POSITIVA está no ficheiro que a Consola lê (o tail) — com o
    // nome do TIC, os draws e a posição (o dono VÊ o que desenhou)
    std::vector<std::string> tail;
    elog::readTail(tail, 16, nullptr);
    bool achou = false;
    for (const std::string& l : tail) {
        if (l.find("Lago") != std::string::npos &&
            l.find("desenha") != std::string::npos &&
            l.find("1 draw") != std::string::npos &&
            l.find("1.0, 2.0, 3.0") != std::string::npos) {
            achou = true;   // pos formatada com o %.1f da casa
        }
    }
    EXPECT_MSG(achou, "a linha POSITIVA não chegou ao tail do engine.log "
                      "(a Consola não a mostraria)");
    drawdiag::resetForTest();
}
