// tests/test_dialogos_npc1212.cpp — 1.2.12 (ADR-008 · FASE 5 do dono):
// OS DIÁLOGOS E OS NPCs.
//
// Os pins da fase (os critérios de aceitação do briefing + do ADR-008):
//   · o SERIALIZER: as falas no "dlg" (só não-defaults; o round-trip
//     byte a byte) e o NPC no "wp"/"spd"/"loop"/"dlg" (o projeto ANTIGO
//     sem as chaves abre IGUAL — a compat da casa);
//   · A MÁQUINA do painel (ui/DialogRuntime): abrir por nome, avançar
//     por toque na fala sem opções, ESCOLHER a opção (os comandos V.ONI
//     correm; o salto anda; -1 fecha; além do fim fecha — nunca índice
//     fantasma), a CONDIÇÃO falsa/escondida esconde a opção e a última
//     fala fecha;
//   · O DEDO (o critério do ADR-008 «a UI não rouba o dedo do joystick»):
//     a GEOMETRIA dp (os botões ≥40dp no C33 1600×720@2.0; o painel ≤
//     metade do ecrã) e o FEED (press FORA não é reclamado — o joystick
//     segue livre; press DENTRO arma e o release escolhe/avança);
//   · O NPC: o percurso DETERMINÍSTICO por waypoints (N voltas IGUAIS no
//     percurso fechado — o critério P1 do ADR; o aberto TERMINA; o nome
//     podre SALTA; o snap exato na chegada) e a DETEÇÃO pelos eventos de
//     TRIGGER da física (o anel novo do lado do DONO — o entered/exited
//     da V.ONI fica byte a byte): entra → PAUSA + abre o diálogo ligado
//     1× POR ENTRADA, sai → retoma e RE-ARMA;
//   · A V.ONI: dialog(nome)/dialogClose()/dialogoAtivo() (o host ligado
//     conta as chamadas; o host VELHO morre com o erro claro — nunca
//     crash) e o evalExpr/runCmds do VoniSystem (a CONDIÇÃO compila como
//     `v++vvCond = (expr)`; os COMANDOS correm com o host do TIC — o
//     playSound lá dentro fica AGARRADO às vozes do chamador);
//   · A BRIDGE: dlgSetFalas/npcSetWaypoints (o conteúdo inteiro + o eco
//     no snapshot; os tetos cortam) + o setComponentProp spd/loop (o
//     caminho R-078 completo) + o attach por nome cria os componentes.
//
// MUTAÇÕES (coladas no RELATORIO-1.2.12.md):
//   M-Da — o npc::tick ignora os enters/exits (a deteção nunca acorda)
//          → pins 4/5 vermelhos (a sentinela R-083).
//   M-Db — o feed reclama TODOS os dedos (o painel rouba o joystick)
//          → pin 3 vermelho (o critério do ADR-008).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "components/BodyComp.h"
#include "components/Collider.h"
#include "components/DialogComp.h"
#include "components/NpcComp.h"
#include "components/Transform3D.h"
#include "core/ComponentStore.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/VoniSystem.h"
#include "editor-bridge/EditorBridge.h"
#include "physics/PhysicsSystem.h"
#include "ui/DialogRuntime.h"
#include "ui/EditorUi.h"   // editor::EditorState (o host da bridge)
#include "ui/Theme.h"     // setDensity (a geometria dp do painel)
#include "voni/Voni.h"
#include "voni/VoniRegistry.h"   // reg::find (as entradas novas)

using namespace vv;
using voni::Value;   // as assinaturas do Host de teste

namespace {

bool nearEq(f32 a, f32 b, f32 eps = 0.0005f) {
    return std::fabs(a - b) < eps;
}

// as FALAS de teste (a conversa com RAMOS + condições + comandos)
DialogComp dialogoDeTeste() {
    DialogComp dc;
    DialogComp::Fala f1;
    f1.who = "Guarda";
    f1.text = "Olá, viajante! Queres entrar?";
    f1.optA = "[Entrar]";
    f1.nextA = 1;                       // salta para a fala 2
    f1.condA = "temChave";              // a condição da opção A
    f1.optB = "[Recusar]";
    f1.nextB = -1;                      // fecha
    f1.condB = "moedas > 5";            // só com moedas
    dc.falas.push_back(f1);
    DialogComp::Fala f2;
    f2.who = "Guarda";
    f2.text = "Bem-vindo à vila!";
    dc.falas.push_back(f2);
    return dc;
}

// o HOST falso (as ligações à V.ONI contadas — o padrão do teste da
// FUNÇÃO, não do ponteiro, da 1.2.11)
struct FakeDlgHost {
    int condCalls = 0;
    int cmdCalls = 0;
    std::string lastCond;
    std::string lastCmd;
    bool condResult = true;

    dlg::Host host() {
        dlg::Host h;
        h.evalCond = [this](const std::string& e, bool& out,
                            std::string& err) {
            (void)err;
            ++condCalls;
            lastCond = e;
            out = e.empty() ? true : condResult;
            return true;
        };
        h.runCmds = [this](const std::string& c, std::string& err) {
            (void)err;
            ++cmdCalls;
            lastCmd = c;
            return true;
        };
        return h;
    }
};

// uma cena com UM TIC de diálogo (o nome pedido)
Handle makeDialog(Scene& s, const char* nome) {
    const Handle h = s.create(nome);
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->updateWorld();
    DialogComp* dc = s.get(h)->addComponent<DialogComp>();
    *dc = dialogoDeTeste();
    return h;
}

} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — O SERIALIZER: as falas no "dlg" + o NPC no "wp"/"spd"/"loop"/
// "dlg"; o round-trip; o projeto ANTIGO abre igual (byte a byte)
// ---------------------------------------------------------------------------
TEST(dlg1212_o_serializer_grava_e_rele) {
    Scene s;
    const Handle h = makeDialog(s, "guarda");
    NpcComp* nc = s.get(h)->addComponent<NpcComp>();
    nc->waypoints = {"p1", "p2", "p3"};
    nc->speed = 3.5f;
    nc->loop = false;
    nc->dialog = "guarda";

    const std::string dump1 = SceneSerializer::dump(s);
    // as chaves NOVAS viajam (o dlg com as opções; o npc com o percurso)
    EXPECT(dump1.find("\"DialogComp\"") != std::string::npos);
    EXPECT(dump1.find("\"dlg\"") != std::string::npos);
    EXPECT(dump1.find("optA") != std::string::npos);
    EXPECT(dump1.find("condB") != std::string::npos);
    EXPECT(dump1.find("\"NpcComp\"") != std::string::npos);
    EXPECT(dump1.find("\"wp\"") != std::string::npos);
    EXPECT(dump1.find("\"spd\"") != std::string::npos);
    EXPECT(dump1.find("\"loop\"") != std::string::npos);

    // o ROUND-TRIP: dump → load → dump IGUAL (byte a byte)
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, dump1, ctx));
    const std::string dump2 = SceneSerializer::dump(s2);
    EXPECT(dump1 == dump2);

    // o CONTEÚDO volta certo (as falas com os ramos; o NPC com o link)
    const DialogComp* dc2 = s2.components().dialogs().find(
        s2.find("guarda"));
    ASSERT(dc2 != nullptr);
    EXPECT(dc2->falas.size() == 2);
    EXPECT(dc2->falas[0].optA == "[Entrar]");
    EXPECT(dc2->falas[0].nextA == 1);
    EXPECT(dc2->falas[0].condB == "moedas > 5");
    const NpcComp* nc2 = s2.components().npcs().find(s2.find("guarda"));
    ASSERT(nc2 != nullptr);
    EXPECT(nc2->waypoints.size() == 3);
    EXPECT(nc2->waypoints[0] == "p1");
    EXPECT(nearEq(nc2->speed, 3.5f));
    EXPECT(!nc2->loop);
    EXPECT(nc2->dialog == "guarda");
    // o RUNTIME não viaja (nasce zerado)
    EXPECT(nc2->wpIndex == 0);
    EXPECT(nc2->inside == 0);

    // o DEFAULT não grava (o NPC de fábrica = "type" só)
    Scene s3;
    const Handle h3 = s3.create("npc-limpo");
    s3.get(h3)->addComponent<Transform3D>();
    s3.get(h3)->addComponent<NpcComp>();
    const std::string dump3 = SceneSerializer::dump(s3);
    EXPECT(dump3.find("\"NpcComp\"") != std::string::npos);
    EXPECT(dump3.find("\"wp\"") == std::string::npos);
    EXPECT(dump3.find("\"spd\"") == std::string::npos);

    // o projeto ANTIGO (sem as chaves) abre IGUAL (a compat da casa): o
    // dump de uma cena sem diálogo/NPC NÃO tem as chaves — e o .goni
    // velho re-dumpado é byte a byte
    Scene s4;
    const Handle h4 = s4.create("cubo");
    Transform3D* t4 = s4.get(h4)->addComponent<Transform3D>();
    t4->pos = Vec3{1.0f, 2.0f, 3.0f};
    t4->updateWorld();
    const std::string d4a = SceneSerializer::dump(s4);
    Scene s5;
    EXPECT(SceneSerializer::loadText(s5, d4a, ctx));
    EXPECT(SceneSerializer::dump(s5) == d4a);

    // a CLAMP corta os podres (o texto gigante trunca; o salto negativo
    // fora do -1 vira fechar; a velocidade NaN volta ao default)
    DialogComp dcPodre;
    DialogComp::Fala fp;
    fp.text.assign(400, 'x');
    fp.nextA = -7;
    dcPodre.falas.push_back(fp);
    dcPodre.clampFields();
    EXPECT(dcPodre.falas[0].text.size() == DialogComp::kMaxTexto);
    EXPECT(dcPodre.falas[0].nextA == -1);
    NpcComp ncPodre;
    ncPodre.speed = std::nanf("");
    for (int i = 0; i < 32; ++i) {
        ncPodre.waypoints.push_back("w" + std::to_string(i));
    }
    ncPodre.clampFields();
    EXPECT(nearEq(ncPodre.speed, NpcComp::kSpeedDefault));
    EXPECT(ncPodre.waypoints.size() == NpcComp::kMaxWp);

    (void)h;
}

// ---------------------------------------------------------------------------
// PIN 2 — A MÁQUINA DE ESTADOS do painel (abrir/avançar/escolher/fechar
// com o host FALSO; as condições; os comandos da escolha)
// ---------------------------------------------------------------------------
TEST(dlg1212_a_maquina_de_estados) {
    Scene s;
    const Handle h = makeDialog(s, "guarda");
    FakeDlgHost fh;
    dlg::Host host = fh.host();
    dlg::State st;
    std::string err;

    // (a) ABRIR por nome: a linha 0 + as condições avaliadas
    EXPECT(dlg::open(s, "guarda", st, host, err));
    EXPECT(st.valid());
    EXPECT(st.line == 0);
    EXPECT(st.owner == h);
    // a opção A visível (sem condição); a B visível (a condição deu true)
    EXPECT(st.aVis);
    EXPECT(st.bVis);
    EXPECT(fh.condCalls >= 1);

    // (b) ESCOLHER A: os comandos correm + o SALTO para a linha 1
    {
        DialogComp* dc = s.components().dialogs().find(h);
        dc->falas[0].cmdA = "playSound(\"audio/porta.gi\")";
        fh.cmdCalls = 0;
        dlg::choose(s, st, 0, host, err);
        EXPECT(fh.cmdCalls == 1);
        EXPECT(fh.lastCmd == "playSound(\"audio/porta.gi\")");
        EXPECT(st.line == 1);   // o salto nextA=1
    }
    // a linha 1 NÃO tem opções → o toque avança (e é a última: FECHA)
    dlg::advance(s, st, host);
    EXPECT(!st.valid());

    // (c) A CONDIÇÃO FALSA esconde a opção: escolher a opção ESCONDIDA é
    // recusado em silêncio (não havia botão); a fala com AMBAS escondidas
    // avança por toque (o contrato do pin)
    EXPECT(dlg::open(s, "guarda", st, host, err));
    fh.condResult = false;
    dlg::refreshConds(s, st, host);
    EXPECT(!st.aVis);
    EXPECT(!st.bVis);
    dlg::choose(s, st, 1, host, err);   // a B está escondida — NADA
    EXPECT(st.valid() && st.line == 0);
    dlg::advance(s, st, host);   // sem opções visíveis: AVANÇA (linha 1)
    EXPECT(st.line == 1);

    // (d) o SALTO além do fim FECHA (nunca índice fantasma): o nextA=99
    // (a condição volta a TRUE — a opção A tem de estar VISÍVEL)
    {
        fh.condResult = true;
        DialogComp* dc = s.components().dialogs().find(h);
        dc->falas[0].nextA = 99;
        dc->clampFields();   // o piso fica; o TETO resolve o runtime
        EXPECT(dlg::open(s, "guarda", st, host, err));
        dlg::choose(s, st, 0, host, err);
        EXPECT(!st.valid());   // além do fim = acabou
    }

    // (e) os erros honestos: TIC sem diálogo / sem falas / nome inexistente
    {
        const Handle hx = s.create("vazio");
        s.get(hx)->addComponent<Transform3D>();
        s.get(hx)->addComponent<DialogComp>();
        EXPECT(!dlg::open(s, "vazio", st, host, err));
        EXPECT(err.find("não tem falas") != std::string::npos);
        EXPECT(!dlg::open(s, "nao-existe", st, host, err));
        EXPECT(err.find("não existe") != std::string::npos);
    }

    // (f) activeName: o nome do aberto ("" fechado)
    EXPECT(dlg::open(s, "guarda", st, host, err));
    EXPECT(dlg::activeName(s, st) == "guarda");
    dlg::close(st);
    EXPECT(dlg::activeName(s, st).empty());
}

// ---------------------------------------------------------------------------
// PIN 3 — O DEDO E A GEOMETRIA (o critério do ADR-008: a UI não rouba o
// dedo do joystick; os alvos ≥40dp no C33)
// ---------------------------------------------------------------------------
TEST(dlg1212_o_painel_nao_rouba_o_dedo) {
    // (a) A GEOMETRIA no C33 (1600×720 @ densidade 2.0): os botões ≥80px
    // (=40dp) e o painel ≤ metade do ecrã; o dp escala (a lei R-018)
    theme::setDensity(2.0f);
    {
        const safe::Insets ins{};
        const dlg::PanelLayout L2 = dlg::panelLayout(1600.0f, 720.0f, ins, true);
        EXPECT(L2.btnH >= 80.0f);            // ≥40dp no C33
        EXPECT(L2.h <= 360.0f);              // ≤ metade do ecrã
        EXPECT(L2.btnW >= 320.0f);           // largos (2 lado a lado)
        EXPECT(L2.x >= 0.0f && L2.y >= 0.0f);
        EXPECT(L2.y + L2.h <= 720.0f + 0.01f);
        // sem opções o painel é MAIS BAIXO (o mesmo vidro, menos uma fila)
        const dlg::PanelLayout L1 = dlg::panelLayout(1600.0f, 720.0f, ins, false);
        EXPECT(L1.h < L2.h);
        theme::setDensity(1.0f);   // os testes de sempre
        // a 1.0 os botões continuam ≥40dp reais (dp×1)
        const dlg::PanelLayout Ld1 = dlg::panelLayout(1600.0f, 720.0f, ins, true);
        EXPECT(Ld1.btnH >= 40.0f);
        theme::setDensity(2.0f);
    }
    theme::setDensity(1.0f);

    // (b) O FEED: o press FORA do painel NÃO é reclamado (a máscara 0 —
    // o joystick segue livre; o critério do ADR-008)
    Scene s;
    const Handle h = makeDialog(s, "guarda");
    FakeDlgHost fh;
    dlg::Host host = fh.host();
    dlg::State st;
    std::string err;
    EXPECT(dlg::open(s, "guarda", st, host, err));

    InputState in;
    const f32 kSW = 1600.0f, kSH = 720.0f;
    const safe::Insets ins{};
    // a geometria VIVA da linha corrente (a linha 0 TEM opções)
    dlg::PanelLayout L = dlg::panelLayout(kSW, kSH, ins, true);

    // o press FORA (no canto do joystick, em cima): NÃO reclamado
    in.injectDown(0, 200.0f, 100.0f);
    EXPECT(dlg::feed(s, st, in, host, kSW, kSH, ins, err) == 0u);
    in.injectUp(0);
    in.clearEdges();

    // o press DENTRO do painel ARMA (o slot reclamado; o dedo não desce
    // ao joystick por trás do diálogo)
    in.injectDown(1, L.x + L.w * 0.5f, L.y + L.h * 0.3f);
    EXPECT(dlg::feed(s, st, in, host, kSW, kSH, ins, err) == (1u << 1));
    // o dedo ANDA para FORA e larga lá: NADA acontece (não escolheu)
    in.injectMove(1, 200.0f, 100.0f);
    in.injectUp(1);
    EXPECT(dlg::feed(s, st, in, host, kSW, kSH, ins, err) != 0u);
    in.clearEdges();
    EXPECT(st.valid() && st.line == 0);   // nada andou

    // o ciclo COMPLETO da escolha A: press no botão A + release dentro
    in.injectDown(2, L.btnAx + L.btnW * 0.5f, L.btnY + L.btnH * 0.5f);
    EXPECT(dlg::feed(s, st, in, host, kSW, kSH, ins, err) == (1u << 2));
    in.injectUp(2);
    dlg::feed(s, st, in, host, kSW, kSH, ins, err);
    in.clearEdges();
    EXPECT(st.line == 1);   // a escolha A saltou (nextA=1)

    // a fala SEM opções: o toque no CORPO avança (e a última FECHA) — o
    // ponto usa a geometria NOVA (o painel sem botões é MAIS BAIXO)
    L = dlg::panelLayout(kSW, kSH, ins, false);
    in.injectDown(3, L.x + L.w * 0.5f, L.y + L.h * 0.5f);
    dlg::feed(s, st, in, host, kSW, kSH, ins, err);
    in.injectUp(3);
    dlg::feed(s, st, in, host, kSW, kSH, ins, err);
    in.clearEdges();
    EXPECT(!st.valid());   // era a última fala — a conversa acabou

    // sem diálogo aberto o feed NUNCA reclama (o jogo segue)
    EXPECT(dlg::feed(s, st, in, host, kSW, kSH, ins, err) == 0u);
    (void)h;
}

// ---------------------------------------------------------------------------
// PIN 4 — O NPC: o percurso DETERMINÍSTICO (N voltas iguais no percurso
// fechado — o critério P1 do ADR-008; o aberto TERMINA; o podre SALTA)
// ---------------------------------------------------------------------------
TEST(dlg1212_npc_o_percurso_deterministico) {
    // (a) a MATEMÁTICA PURA: o passo anda a distância CERTA e o snap
    {
        f32 x = 0.0f, z = 0.0f;
        EXPECT(!npc::stepTowards(x, z, 10.0f, 0.0f, 2.0f, 0.5f));
        EXPECT(nearEq(x, 1.0f) && nearEq(z, 0.0f));   // 2 u/s × 0.5 s
        // chega NESTE passo (o snap exato)
        EXPECT(npc::stepTowards(x, z, 1.5f, 0.0f, 2.0f, 1.0f));
        EXPECT(nearEq(x, 1.5f) && nearEq(z, 0.0f));
        // JÁ está (o limiar de chegada)
        EXPECT(npc::stepTowards(x, z, 1.5f, 0.0f, 2.0f, 1.0f));
    }

    // (b) O PERCURSO fechado: 3 waypoints em triângulo + 3 VOLTAS — cada
    // volta passa EXATAMENTE pelos mesmos sítios (o determinismo do ADR)
    Scene s;
    const char* wps[3] = {"p1", "p2", "p3"};
    const f32 px[3] = {4.0f, 0.0f, 0.0f};
    const f32 pz[3] = {0.0f, 4.0f, 0.0f};
    for (int i = 0; i < 3; ++i) {
        const Handle hw = s.create(wps[i]);
        Transform3D* tw = s.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{px[i], 0.0f, pz[i]};
        tw->updateWorld();
    }
    const Handle hn = s.create("npc");
    Transform3D* tn = s.get(hn)->addComponent<Transform3D>();
    tn->pos = Vec3{0.0f, 0.0f, 0.0f};
    tn->updateWorld();
    NpcComp* nc = s.get(hn)->addComponent<NpcComp>();
    nc->waypoints = {wps[0], wps[1], wps[2]};
    nc->speed = 4.0f;

    // o NPC começa FORA dos waypoints (o (0,0) É o p3 — a posição inicial
    // nunca coincide com um alvo, senão a 1.ª "chegada" seria falsa)
    tn->pos = Vec3{1.0f, 0.0f, 0.5f};
    tn->updateWorld();

    // as CHEGADAS contadas pelos SALTOS do wpIndex (o tick só avança o
    // alvo quando CHEGA — o snap exato; a sequência 0→1→2→3→0→1… as
    // chegadas são os saltos +1, as voltas são as passagens ao 3→0)
    const npc::Step nada;   // sem deteção — anda livre
    const f32 dt = 1.0f / 60.0f;
    u32 lastIdx = nc->wpIndex;
    f32 ax[16], az[16];
    int nArr = 0;
    for (int step = 0; step < 60 * 120 && nArr < 9; ++step) {   // ≤120 s
        npc::tick(s, *s.get(hn), *nc, dt, nada, nullptr, nullptr, nullptr);
        const u32 cur = nc->wpIndex;
        if (cur == lastIdx + 1u) {   // CHEGOU ao alvo antigo (snap + avança)
            if (nArr < 16) {
                ax[nArr] = tn->pos.x;
                az[nArr] = tn->pos.z;
            }
            ++nArr;
        }
        lastIdx = cur;
    }
    // 3 VOLTAS completas (9 chegadas) — cada uma NO waypoint da sua ordem
    // (o snap exato: a chegada k está EM CIMA do waypoints[k % 3])
    EXPECT(nArr >= 9);
    for (int k = 0; k < nArr && k < 9; ++k) {
        const int w = k % 3;
        EXPECT_MSG(nearEq(ax[k], px[w], 0.02f),
                   "dlg1212: a chegada %d caiu em (%.2f,%.2f) — o percurso "
                   "não é determinístico",
                   k, (double)ax[k], (double)az[k]);
        EXPECT(nearEq(az[k], pz[w], 0.02f));
    }

    // (c) o percurso ABERTO termina (done) e o NPC FICA no último ponto
    Scene s2;
    const Handle w1 = s2.create("a1");
    Transform3D* t1 = s2.get(w1)->addComponent<Transform3D>();
    t1->pos = Vec3{1.0f, 0.0f, 0.0f};
    t1->updateWorld();
    const Handle hn2 = s2.create("npc2");
    Transform3D* tn2 = s2.get(hn2)->addComponent<Transform3D>();
    tn2->updateWorld();
    NpcComp* nc2 = s2.get(hn2)->addComponent<NpcComp>();
    nc2->waypoints = {"a1"};
    nc2->loop = false;
    for (int i = 0; i < 600; ++i) {
        npc::tick(s2, *s2.get(hn2), *nc2, dt, nada, nullptr, nullptr, nullptr);
    }
    EXPECT(nc2->done);
    EXPECT(nearEq(tn2->pos.x, 1.0f, 0.05f));
    // done: NUNCA mais anda (o tick é um no-op)
    const f32 frozenX = tn2->pos.x;
    for (int i = 0; i < 60; ++i) {
        npc::tick(s2, *s2.get(hn2), *nc2, dt, nada, nullptr, nullptr, nullptr);
    }
    EXPECT(nearEq(tn2->pos.x, frozenX));

    // (d) o NOME PODRE salta (o percurso segue; nunca trava)
    Scene s3;
    const Handle wOk = s3.create("b2");
    Transform3D* tOk = s3.get(wOk)->addComponent<Transform3D>();
    tOk->pos = Vec3{2.0f, 0.0f, 0.0f};
    tOk->updateWorld();
    const Handle hn3 = s3.create("npc3");
    Transform3D* tn3 = s3.get(hn3)->addComponent<Transform3D>();
    tn3->updateWorld();
    NpcComp* nc3 = s3.get(hn3)->addComponent<NpcComp>();
    nc3->waypoints = {"podre", "b2"};
    nc3->loop = false;
    for (int i = 0; i < 600; ++i) {
        npc::tick(s3, *s3.get(hn3), *nc3, dt, nada, nullptr, nullptr, nullptr);
    }
    EXPECT(nearEq(tn3->pos.x, 2.0f, 0.05f));   // chegou ao BOM (o podre saltou)
    EXPECT(nc3->done);
}

// ---------------------------------------------------------------------------
// PIN 5 — A DETEÇÃO pelo TRIGGER da física (o anel do lado do DONO): o
// jogador entra → PAUSA + o diálogo ligado abre 1× POR ENTRADA; sai →
// retoma e RE-ARMA (o contrato 1× do hit())
// ---------------------------------------------------------------------------
TEST(dlg1212_npc_a_deteccao_pelo_trigger) {
    Scene s;
    // o NPC com a área de deteção (o preset: esfera trigger r=3)
    const Handle hn = s.create("npc");
    Transform3D* tn = s.get(hn)->addComponent<Transform3D>();
    tn->pos = Vec3{0.0f, 0.5f, 0.0f};
    tn->updateWorld();
    NpcComp* nc = s.get(hn)->addComponent<NpcComp>();
    nc->waypoints = {"longe1", "longe2"};
    nc->speed = 4.0f;
    ColliderComp* col = s.get(hn)->addComponent<ColliderComp>();
    {
        ColliderComp::Shape area;
        area.form = ColliderComp::Form::Sphere;
        area.radius = 3.0f;
        area.trigger = true;
        col->shapes.push_back(area);
    }
    // os waypoints LONGE da área (o NPC anda até detetar)
    for (int i = 0; i < 2; ++i) {
        const Handle hw = s.create(i == 0 ? "longe1" : "longe2");
        Transform3D* tw = s.get(hw)->addComponent<Transform3D>();
        tw->pos = Vec3{20.0f + i * 10.0f, 0.5f, 0.0f};
        tw->updateWorld();
    }
    // o JOGADOR: um corpo RIGID (mover) longe da área
    const Handle hj = s.create("jogador");
    Transform3D* tj = s.get(hj)->addComponent<Transform3D>();
    tj->pos = Vec3{-20.0f, 0.5f, 0.0f};
    tj->updateWorld();
    BodyComp* bj = s.get(hj)->addComponent<BodyComp>();
    bj->type = BodyType::Rigid;
    bj->shape = phys::Sphere{Vec3{0, 0, 0}, 0.3f};

    // o diálogo ligado (o contador de aberturas)
    const Handle hd = makeDialog(s, "fala-do-npc");
    nc->dialog = "fala-do-npc";
    int aberturas = 0;
    auto abrir = [](void* user, const char* nome) -> bool {
        (void)nome;
        ++*static_cast<int*>(user);
        return true;
    };

    phys::PhysicsSystem ps;
    ps.enabled = true;
    ps.gravity = 0.0f;   // flutua: o teste é a DETEÇÃO, não a queda
    const f32 dt = 1.0f / 60.0f;

    // (a) ANTES: nada detetado (o jogador longe)
    for (int i = 0; i < 10; ++i) {
        ps.tick(s, dt);
        npc::Step st;
        for (const auto& ev : ps.lastTriggerEvents()) {
            if (ev.triggerOwner != hn) continue;
            if (ev.enter) ++st.enters; else ++st.exits;
        }
        npc::tick(s, *s.get(hn), *nc, dt, st, &aberturas, abrir, nullptr);
    }
    EXPECT(nc->inside == 0);
    EXPECT(aberturas == 0);
    const f32 andouAte = tn->pos.x;
    EXPECT(andouAte > 0.1f);   // estava a ANDAR para o 1.º waypoint

    // (b) o jogador ENTRA na área (teleporta para DENTRO da esfera r=3)
    {
        Tic* jt = s.get(hj);
        Transform3D* jtr = jt->getComponent<Transform3D>();
        jtr->pos = Vec3{1.0f, 0.5f, 0.0f};   // dentro (dist 1 < 3)
        jtr->worldDirty = true;
        bj->enterPending = false;
        ps.tick(s, dt);
        // o ANEL do lado do DONO registou o par (trigger=npc, mover=jogador)
        bool achou = false;
        for (const auto& ev : ps.lastTriggerEvents()) {
            if (ev.triggerOwner == hn && ev.mover == hj && ev.enter) {
                achou = true;
            }
        }
        EXPECT(achou);
        // o caminho da V.ONI (o lado do MOVER) também registou — byte a
        // byte: o enteredPending + o NOME do trigger
        EXPECT(bj->enterPending);
        EXPECT(bj->lastEnterName == "npc");
        // o NPC: PAUSA + abre o diálogo 1×
        npc::Step st;
        for (const auto& ev : ps.lastTriggerEvents()) {
            if (ev.triggerOwner != hn) continue;
            if (ev.enter) ++st.enters; else ++st.exits;
        }
        EXPECT(st.enters == 1);
        npc::tick(s, *s.get(hn), *nc, dt, st, &aberturas, abrir, nullptr);
        EXPECT(nc->inside == 1);
        EXPECT(aberturas == 1);
        // PAUSADO: não anda enquanto o jogador está dentro
        const f32 pausadoX = tn->pos.x;
        for (int i = 0; i < 30; ++i) {
            ps.tick(s, dt);
            npc::Step st2;
            for (const auto& ev : ps.lastTriggerEvents()) {
                if (ev.triggerOwner != hn) continue;
                if (ev.enter) ++st2.enters; else ++st2.exits;
            }
            npc::tick(s, *s.get(hn), *nc, dt, st2, &aberturas, abrir,
                      nullptr);
        }
        EXPECT(nearEq(tn->pos.x, pausadoX));
        EXPECT(aberturas == 1);   // 1× POR ENTRADA (não re-abre por tick)
    }

    // (c) o jogador SAI: o NPC retoma + o RE-ARMO (a próxima entrada
    // volta a abrir)
    {
        Tic* jt = s.get(hj);
        Transform3D* jtr = jt->getComponent<Transform3D>();
        jtr->pos = Vec3{-20.0f, 0.5f, 0.0f};
        jtr->worldDirty = true;
        bj->exitPending = false;
        ps.tick(s, dt);
        npc::Step st;
        for (const auto& ev : ps.lastTriggerEvents()) {
            if (ev.triggerOwner != hn) continue;
            if (ev.enter) ++st.enters; else ++st.exits;
        }
        EXPECT(st.exits == 1);
        npc::tick(s, *s.get(hn), *nc, dt, st, &aberturas, abrir, nullptr);
        EXPECT(nc->inside == 0);
        // RETOMOU: anda de novo (o próximo tick mexe)
        const f32 retomouX = tn->pos.x;
        for (int i = 0; i < 30; ++i) {
            ps.tick(s, dt);
            npc::Step st2;
            for (const auto& ev : ps.lastTriggerEvents()) {
                if (ev.triggerOwner != hn) continue;
                if (ev.enter) ++st2.enters; else ++st2.exits;
            }
            npc::tick(s, *s.get(hn), *nc, dt, st2, &aberturas, abrir,
                      nullptr);
        }
        EXPECT(tn->pos.x > retomouX + 0.1f);

        // o RE-ARMO: entra de NOVO → abre de NOVO
        Tic* jt2 = s.get(hj);
        jt2->getComponent<Transform3D>()->pos = Vec3{0.5f, 0.5f, 0.0f};
        ps.tick(s, dt);
        npc::Step st3;
        for (const auto& ev : ps.lastTriggerEvents()) {
            if (ev.triggerOwner != hn) continue;
            if (ev.enter) ++st3.enters; else ++st3.exits;
        }
        npc::tick(s, *s.get(hn), *nc, dt, st3, &aberturas, abrir, nullptr);
        EXPECT(aberturas == 2);   // RE-ARMOU
    }
    (void)hd;
}

// ---------------------------------------------------------------------------
// PIN 6 — A V.ONI: dialog(nome)/dialogClose()/dialogoAtivo() (o host
// ligado conta; o host VELHO morre com o erro claro — nunca crash)
// ---------------------------------------------------------------------------
namespace {
struct DialogHostDeTeste : public voni::Host {
    int opens = 0;
    int closes = 0;
    int actives = 0;
    std::string lastOpen;
    bool active = false;
    std::string activeName_;

    void log(const char* line) override { (void)line; }
    // as ABSTRATAS da base: no-ops (o teste é dos DIÁLOGOS)
    bool getProp(const std::string&, const std::vector<std::string>&,
                 Value&, std::string&) override { return false; }
    bool setProp(const std::string&, const std::vector<std::string>&,
                 const Value&, std::string&) override { return false; }
    bool ticExists(const std::string&) override { return true; }
    void moveTic(f32, f32, f32) override {}
    void explodeTic(bool) override {}
    bool importAnim(const std::string&, std::string&) override {
        return false;
    }
    bool transitionTo(const std::string&, const std::string&,
                      std::string&) override { return false; }
    std::string currentSceneName() override { return "main"; }
    bool search(const std::string&, const std::vector<std::string>&,
                Value&, std::string&) override { return false; }
    f64 frameDt() override { return 1.0 / 60.0; }
    bool openDialog(const std::string& nome, std::string& err) override {
        (void)err;
        ++opens;
        lastOpen = nome;
        active = true;
        activeName_ = nome;
        return true;
    }
    bool closeDialog(std::string& err) override {
        (void)err;
        ++closes;
        active = false;
        activeName_.clear();
        return true;
    }
    bool dialogActive(std::string& outName) override {
        ++actives;
        outName = activeName_;
        return active;
    }
};

// o HOST VELHO: as abstratas implementadas + os DIÁLOGOS POR HERANÇA (os
// defaults da base — o «indisponível» honesto; é o host de uma engine
// ANTIGA que nunca ouviu falar de diálogos)
struct OldHostDeTeste : public voni::Host {
    void log(const char* line) override { (void)line; }
    bool getProp(const std::string&, const std::vector<std::string>&,
                 Value&, std::string&) override { return false; }
    bool setProp(const std::string&, const std::vector<std::string>&,
                 const Value&, std::string&) override { return false; }
    bool ticExists(const std::string&) override { return true; }
    void moveTic(f32, f32, f32) override {}
    void explodeTic(bool) override {}
    bool importAnim(const std::string&, std::string&) override {
        return false;
    }
    bool transitionTo(const std::string&, const std::string&,
                      std::string&) override { return false; }
    std::string currentSceneName() override { return "main"; }
    bool search(const std::string&, const std::vector<std::string>&,
                Value&, std::string&) override { return false; }
    f64 frameDt() override { return 1.0 / 60.0; }
};
} // namespace

TEST(dlg1212_voni_dialog_comandos) {
    // (a) o script com dialog()/dialogClose()/dialogoAtivo(): os três
    // chegam ao HOST (a vtable NO FIM — a lição ABI)
    {
        DialogHostDeTeste host;
        voni::Error err;
        // a estrutura da CASA: os momentos vivem no central main (§3); a
        // leitura DEPOIS de abrir é por ATRIBUIÇÃO (a declaração é
        // top-level só — o bloco atribui à var já declarada)
        const char* src =
            "v++@+abri = dialogoAtivo()\n"
            "v++@+agora = false\n"
            "central main {\n"
            "  on moment {\n"
            "    dialog(\"guarda\")\n"
            "    agora = dialogoAtivo()\n"
            "    dialogClose()\n"
            "  }\n"
            "}\n";
        voni::Script sc = voni::Script::compile(src, err);
        ASSERT(err.ok);
        EXPECT(sc.runStart(host, err));
        EXPECT(host.opens == 1);
        EXPECT(host.lastOpen == "guarda");
        EXPECT(host.closes == 1);
        EXPECT(host.actives == 2);   // as DUAS leituras do dialogoAtivo
        // as vars exportadas: a 1.ª false (antes de abrir), a 2.ª true
        bool achou1 = false, achou2 = false;
        for (const auto& v : sc.exported()) {
            if (v.name == "abri") {
                achou1 = v.value.t == voni::Type::Bool && !v.value.b;
            }
            if (v.name == "agora") {
                achou2 = v.value.t == voni::Type::Bool && v.value.b;
            }
        }
        EXPECT(achou1 && achou2);
        sc.stop();
    }

    // (b) o HOST VELHO (sem os overrides): o erro CLARO que ensina (nunca
    // crash — os defaults da vtable); o dialogClose idempotente é true
    {
        OldHostDeTeste host;   // os DIÁLOGOS ficam pelos DEFAULTS da base
        voni::Error err;
        const char* src =
            "central main {\n"
            "  on moment { dialog(\"guarda\") }\n"
            "}\n";
        voni::Script sc = voni::Script::compile(src, err);
        ASSERT(err.ok);
        EXPECT(!sc.runStart(host, err));   // FALHA com o erro honesto
        EXPECT(!err.ok);
        EXPECT(err.message.find("dialog():") != std::string::npos);
        EXPECT(err.message.find("indispon") != std::string::npos);
        sc.stop();
        // o dialogClose no host velho é o IDEMPOTENTE true (sem diálogo
        // não é erro — o fecho já-fechado é silêncio)
        const char* src2 = "central main { on moment { dialogClose() } }";
        voni::Script sc2 = voni::Script::compile(src2, err);
        ASSERT(err.ok);
        EXPECT(sc2.runStart(host, err));
        sc2.stop();
        // o dialogoAtivo() no host velho: false (o silêncio, NÃO erro)
        const char* src3 = "v++@+x = dialogoAtivo()";
        voni::Script sc3 = voni::Script::compile(src3, err);
        ASSERT(err.ok);
        EXPECT(sc3.runStart(host, err));
        for (const auto& v : sc3.exported()) {
            if (v.name == "x") {
                EXPECT(v.value.t == voni::Type::Bool && !v.value.b);
            }
        }
        sc3.stop();
    }

    // (c) o ARGUMENTO errado ensina (não-Texto → a sintaxe certa)
    {
        DialogHostDeTeste host;
        voni::Error err;
        const char* src = "central main { on moment { dialog(42) } }";
        voni::Script sc = voni::Script::compile(src, err);
        ASSERT(err.ok);
        EXPECT(!sc.runStart(host, err));
        EXPECT(err.message.find("dialog:") != std::string::npos);
        sc.stop();
    }

    // (d) o REGISTO: as 3 entradas com Docs (a bijeção R-013 afere o
    // resto — aqui o essencial: existem e são encontráveis)
    {
        const voni::reg::Entry* e1 = voni::reg::find("dialog");
        const voni::reg::Entry* e2 = voni::reg::find("dialogClose");
        const voni::reg::Entry* e3 = voni::reg::find("dialogoAtivo");
        EXPECT(e1 != nullptr && e1->kind == voni::reg::Kind::Comando);
        EXPECT(e2 != nullptr && e2->kind == voni::reg::Kind::Comando);
        EXPECT(e3 != nullptr && e3->kind == voni::reg::Kind::Funcao);
    }
}

// ---------------------------------------------------------------------------
// PIN 7 — o evalExpr/runCmds do VoniSystem (as CONDIÇÕES e os COMANDOS
// das opções: o mini-script `v++vvCond = (expr)` + os comandos top-level)
// ---------------------------------------------------------------------------
TEST(dlg1212_voni_cond_e_cmds_no_vm) {
    Scene s;
    const Handle h = makeDialog(s, "guarda");
    VoniSystem vs;

    // os hooks de áudio FALSOS (o playSound dos comandos fica AGARRADO)
    std::vector<i32> tocados;
    vs.setAudioFns(
        [&tocados](const std::string& clip, bool, f32, i32& id,
                   std::string& err) {
            (void)clip;
            (void)err;
            id = 100 + static_cast<i32>(tocados.size());
            tocados.push_back(id);
            return true;
        },
        [&tocados](i32 id) {
            auto it = std::find(tocados.begin(), tocados.end(), id);
            if (it != tocados.end()) tocados.erase(it);
            return true;
        });

    // (a) evalExpr: a condição verdadeira/falsa/numérica; a PODRE erra
    // honesto (o erro ENSINA — nunca crash); a VAZIA é sempre true
    bool out = false;
    voni::Error err;
    EXPECT(vs.evalExpr(s, h, "1 > 0", out, err));
    EXPECT(out);
    EXPECT(vs.evalExpr(s, h, "3 > 5", out, err));
    EXPECT(!out);
    EXPECT(vs.evalExpr(s, h, "42", out, err));   // número != 0 = true
    EXPECT(out);
    EXPECT(vs.evalExpr(s, h, "", out, err));
    EXPECT(out);
    // var inexistente: o EngineHost resolve o nome pela CENA — o 'moedas'
    // não é variável, função nem TIC e o erro ENSINA (nunca crash)
    EXPECT(!vs.evalExpr(s, h, "moedas > 5", out, err));
    EXPECT(!err.ok);
    EXPECT(err.message.find("não existe") != std::string::npos);
    EXPECT(err.message.find("moedas") != std::string::npos);
    EXPECT(vs.evalExpr(s, h, "\"texto\"", out, err) == false);
    EXPECT(!err.ok);   // Txt não é Bool — o erro ensina o tipo

    // (b) runCmds: o playSound corre COM O HOST do TIC (a voz fica no
    // vetor do chamador; o fechamento do diálogo mata-a)
    std::vector<i32> vozes;
    EXPECT(vs.runCmds(s, h, "playSound(\"audio/x.gi\")", err, &vozes));
    EXPECT(vozes.size() == 1);
    EXPECT(tocados.size() == 1);
    // o ERRO de compilação sobe (os comandos podres ensinam)
    EXPECT(!vs.runCmds(s, h, "isto não é voni", err, &vozes));
    EXPECT(err.message.find("não compilam") != std::string::npos);
    // o VAZIO é sucesso (a escolha sem comandos é válida)
    EXPECT(vs.runCmds(s, h, "", err, &vozes));

    // (c) o TIC morto: o erro honesto (nunca crash)
    const Handle hMorto = s.create("fantasma");
    s.destroy(hMorto);
    EXPECT(!vs.evalExpr(s, hMorto, "1 > 0", out, err));
    EXPECT(err.message.find("não existe") != std::string::npos);
    (void)h;
}

// ---------------------------------------------------------------------------
// PIN 8 — A BRIDGE: dlgSetFalas/npcSetWaypoints + o eco no snapshot + o
// setComponentProp spd/loop (o caminho R-078) + o attach por nome
// ---------------------------------------------------------------------------
namespace {
struct DlgBridgeHost {
    Scene scene;
    editor::EditorState ed;
    Handle selected = Handle::invalid();
    std::string lastErr;

    bridge::Host host() {
        bridge::Host h;
        h.scene = &scene;
        h.selected = &selected;
        return h;
    }
};
} // namespace

TEST(dlg1212_bridge_dlgSetFalas_e_snapshot) {
    bridge::shutdown();
    DlgBridgeHost th;
    bridge::install(th.host());
    auto run = [](const std::string& cmd) -> std::string {
        EXPECT(bridge::enqueueCommand(cmd.c_str(), cmd.size()));
        bridge::frameTick(0.016f);
        return bridge::snapshotCopy();
    };

    // o TIC de diálogo + o NPC (os handles RAW para os comandos)
    const Handle hd = makeDialog(th.scene, "guarda");
    const Handle hn = th.scene.create("npc1");
    th.scene.get(hn)->addComponent<Transform3D>();
    th.scene.get(hn)->addComponent<NpcComp>();
    const u64 rawD = (static_cast<u64>(hd.generation) << 32) | hd.index;
    const u64 rawN = (static_cast<u64>(hn.generation) << 32) | hn.index;

    // (a) dlgSetFalas: o conteúdo INTEIRO num comando + o ECO no snapshot
    const std::string cmd =
        "{\"op\":\"dlgSetFalas\",\"handle\":" + std::to_string(rawD) +
        ",\"falas\":[{\"quem\":\"A\",\"txt\":\"Bom dia!\",\"optA\":"
        "\"[Sim]\",\"pA\":1,\"condA\":\"\",\"cmdA\":\"playSound(\\\"audio/"
        "x.gi\\\")\"},{\"quem\":\"A\",\"txt\":\"Adeus.\"}]}";
    const std::string snap1 = run(cmd);
    const DialogComp* dc = th.scene.components().dialogs().find(hd);
    ASSERT(dc != nullptr);
    EXPECT(dc->falas.size() == 2);
    EXPECT(dc->falas[0].who == "A");
    EXPECT(dc->falas[0].text == "Bom dia!");
    EXPECT(dc->falas[0].optA == "[Sim]");
    EXPECT(dc->falas[0].nextA == 1);
    EXPECT(dc->falas[0].cmdA == "playSound(\"audio/x.gi\")");
    EXPECT(dc->falas[1].text == "Adeus.");
    // o ECO (a secção dialogs publica as falas do SELECIONADO)
    th.selected = hd;   // seleciona o diálogo
    const std::string snap2 = run(
        "{\"op\":\"select\",\"handle\":" + std::to_string(rawD) + "}");
    EXPECT(snap2.find("\"dialogs\"") != std::string::npos);
    EXPECT(snap2.find("Bom dia!") != std::string::npos);
    EXPECT(snap2.find("[Sim]") != std::string::npos);
    EXPECT(snap2.find("\"guarda\"") != std::string::npos);   // a lista de TICs

    // (b) o TETO: mais de 64 falas corta na clamp (a defesa da casa)
    {
        std::string gigante = "{\"op\":\"dlgSetFalas\",\"handle\":" +
                              std::to_string(rawD) + ",\"falas\":[";
        for (int i = 0; i < 100; ++i) {
            gigante += std::string(i ? "," : "") +
                       "{\"txt\":\"f" + std::to_string(i) + "\"}";
        }
        gigante += "]}";
        run(gigante);
        EXPECT(th.scene.components().dialogs().find(hd)->falas.size() ==
               DialogComp::kMaxFalas);
    }

    // (c) npcSetWaypoints: a lista + o LINK; o eco publica
    const std::string snap3 = run(
        "{\"op\":\"npcSetWaypoints\",\"handle\":" + std::to_string(rawN) +
        ",\"wp\":[\"p1\",\"p2\"],\"dlg\":\"guarda\"}");
    const NpcComp* nc = th.scene.components().npcs().find(hn);
    ASSERT(nc != nullptr);
    EXPECT(nc->waypoints.size() == 2);
    EXPECT(nc->waypoints[1] == "p2");
    EXPECT(nc->dialog == "guarda");
    th.selected = hn;
    const std::string snap4 = run(
        "{\"op\":\"select\",\"handle\":" + std::to_string(rawN) + "}");
    EXPECT(snap4.find("\"npc\"") != std::string::npos);
    EXPECT(snap4.find("\"p1\"") != std::string::npos);
    (void)snap1;
    (void)snap3;

    // (d) o setComponentProp do NPC (o caminho R-078: publish/whitelist/
    // serializer) — spd grava com a CLAMP; loop pelo bool
    auto setProp = [&](const char* prop, const std::string& value) {
        return run(std::string(
            "{\"op\":\"setComponentProp\",\"handle\":") +
            std::to_string(rawN) + ",\"component\":\"NpcComp\",\"prop\":\"" +
            prop + "\",\"value\":" + value + "}");
    };
    setProp("spd", "9.9");   // acima do teto → clampa a 6
    EXPECT(nearEq(th.scene.components().npcs().find(hn)->speed,
                  NpcComp::kSpeedMax));
    setProp("loop", "false");
    EXPECT(!th.scene.components().npcs().find(hn)->loop);
    // o round-trip: o spd/loop gravados viajam no .goni
    const std::string dump = SceneSerializer::dump(th.scene);
    EXPECT(dump.find("\"spd\"") != std::string::npos);
    EXPECT(dump.find("\"loop\"") != std::string::npos);
    Scene s2;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::loadText(s2, dump, ctx));
    const NpcComp* nc2 = s2.components().npcs().find(s2.find("npc1"));
    ASSERT(nc2 != nullptr);
    EXPECT(nearEq(nc2->speed, NpcComp::kSpeedMax));
    EXPECT(!nc2->loop);
    EXPECT(nc2->dialog == "guarda");
    EXPECT(nc2->waypoints.size() == 2);

    // (e) o INSPECTOR mostra as secções (o pin do catálogo da bridge):
    // o attach por NOME cria os componentes (o caminho do «Adicionar»)
    const Handle hx = th.scene.create("novo-tic");
    const u64 rawX = (static_cast<u64>(hx.generation) << 32) | hx.index;
    ComponentStore& store = th.scene.components();
    EXPECT(store.registry().create("DialogComp", store, hx));
    EXPECT(store.registry().create("NpcComp", store, hx));
    EXPECT(th.scene.components().dialogs().find(hx) != nullptr);
    EXPECT(th.scene.components().npcs().find(hx) != nullptr);
    // o snapshot com o novo TIC selecionado publica as DUAS secções
    th.selected = hx;
    const std::string snap5 = run(
        "{\"op\":\"select\",\"handle\":" + std::to_string(rawX) + "}");
    EXPECT(snap5.find("\"DialogComp\"") != std::string::npos);
    EXPECT(snap5.find("\"NpcComp\"") != std::string::npos);
    EXPECT(snap5.find("aba Diálogos") != std::string::npos);   // a dica
}

// ---------------------------------------------------------------------------
// REPRO TEMPORÁRIO (debug do crash do c33): o tick com playEnabled + o
// script dialog() SEM hooks instalados (o estado EXATO do harness)
// ---------------------------------------------------------------------------
TEST(dlg1212_repro_tick_sem_hooks) {
    Scene s;
    const Handle h = s.create("Motor");
    s.get(h)->addComponent<Transform3D>();
    ScriptComp* sc = s.get(h)->addComponent<ScriptComp>();
    sc->source = "central main {\n  on moment { dialog(\"Dialogo\") }\n}\n";
    sc->autoPlay = true;
    VoniSystem vs;
    vs.playEnabled = true;   // SEM hooks (o harness não passa pelo arranque)
    vs.tick(s, 1.0f / 60.0f);
    vs.tick(s, 1.0f / 60.0f);
    const voni::Error err = vs.diagnostic(h);
    EXPECT(!err.ok);
    EXPECT(err.message.find("dialog():") != std::string::npos);
}
