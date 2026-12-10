// tests/test_playwindow1229.cpp — 1.2.29: os pins da JANELA DE PLAY
// SOBREPOSTA (ui/PlayWindow.h + os ops da bridge).
//
// O PEDIDO DO DONO: tocar no Play abre o jogo NUMA JANELA por cima do
// editor — o jogo corre + a UI de jogo + o toque é do PROJETO dentro da
// janela; o editor por baixo fica PAUSADO; o Stop repõe TUDO. A
// proporção da janela vem das DEFINIÇÕES DO PROJECTO.
//
// O que se aferra AQUI (o contrato, caso a caso):
//   · a TABELA das proporções (auto|4:3|16:9|18:9|1:1 — o id w*100+h é o
//     formato ESTÁVEL do settings.goni; round-trip label→id→label);
//   · sane/clamp: o rect publicado é finito, >=1px e fica DENTRO do
//     content (o MESMO contrato do clampViewportToContent do editor);
//   · toLocal: o toque de SUPERFÍCIE vira coords DA JANELA; fora da
//     janela devolve false (não é do jogo — o chrome Compose fica com
//     ele);
//   · fit: a proporção CABE na área útil (o ESPELHO do playWindowFit do
//     Kotlin — o pin do EditorHeightBudgetTest usa os MESMOS números:
//     os DOIS lados têm de bater certo);
//   · os ops da bridge: playWindowRect (o canal PRÓPRIO — nunca o
//     viewportRect do editor; o eco no snapshot "play.window"), o
//     "play"/"stop" LIMPAR a janela (um rect VELHO nunca atravessa uma
//     sessão de Play nova) e o setPlayAspect (valida pela tabela,
//     persiste pelo Host, o snapshot publica o valor REAL da engine).
#include <cmath>
#include <limits>
#include <cstring>
#include <string>

#include "TestFramework.h"
#include "editor-bridge/EditorBridge.h"
#include "ui/PlayWindow.h"

using namespace vv;

// ---- a tabela das proporções ----------------------------------------------
TEST(playwindow_aspect_table_roundtrip) {
    // o id É o formato do settings.goni (w*100+h — inteiro estável)
    EXPECT(playwin::aspectId("auto") == 0);
    EXPECT(playwin::aspectId("4:3") == 403);
    EXPECT(playwin::aspectId("16:9") == 1609);
    EXPECT(playwin::aspectId("18:9") == 1809);
    EXPECT(playwin::aspectId("1:1") == 101);
    EXPECT(playwin::aspectId("21:9") == 0);   // fora da tabela = auto
    EXPECT(playwin::aspectId(nullptr) == 0);
    EXPECT(playwin::aspectId("") == 0);
    // o round-trip label→id→label
    for (const char* lbl : {"auto", "4:3", "16:9", "18:9", "1:1"}) {
        EXPECT(std::strcmp(playwin::aspectLabel(playwin::aspectId(lbl)),
                           lbl) == 0);
    }
    // os valores exatos
    EXPECT(std::fabs(playwin::aspectValue(403) - 4.0f / 3.0f) < 1e-6f);
    EXPECT(std::fabs(playwin::aspectValue(1609) - 16.0f / 9.0f) < 1e-6f);
    EXPECT(std::fabs(playwin::aspectValue(1809) - 2.0f) < 1e-6f);
    EXPECT(std::fabs(playwin::aspectValue(101) - 1.0f) < 1e-6f);
    EXPECT(playwin::aspectValue(0) == 0.0f);        // auto
    EXPECT(playwin::aspectValue(9999) == 0.0f);     // desconhecido = auto
}

// ---- sane + clamp ao content ----------------------------------------------
TEST(playwindow_clamp) {
    EXPECT(playwin::sane(10, 10, 100, 100));
    EXPECT(!playwin::sane(10, 10, 0, 100));        // w < 1px
    EXPECT(!playwin::sane(std::nan(""), 10, 100, 100));
    EXPECT(!playwin::sane(10, 10, std::numeric_limits<float>::infinity(), 100));
    f32 out[4];
    // dentro: passa intacto
    EXPECT(playwin::clampToContent(100, 50, 200, 100, 800, 360, out));
    EXPECT(out[0] == 100 && out[1] == 50 && out[2] == 200 && out[3] == 100);
    // fora à esquerda/topo: encosta (nunca sai do ecrã)
    EXPECT(playwin::clampToContent(-50, -20, 200, 100, 800, 360, out));
    EXPECT(out[0] == 0 && out[1] == 0 && out[2] == 150 && out[3] == 80);
    // passa do fundo/direita: corta ao content
    EXPECT(playwin::clampToContent(700, 300, 200, 100, 800, 360, out));
    EXPECT(out[0] == 700 && out[1] == 300 && out[2] == 100 && out[3] == 60);
    // degenerado depois do clamp: RECUSA (a engine segue no Play clássico)
    EXPECT(!playwin::clampToContent(799, 359, 50, 50, 800, 360, out));
    // content degenerado: RECUSA sempre
    EXPECT(!playwin::clampToContent(0, 0, 100, 100, 1, 360, out));
    EXPECT(!playwin::clampToContent(0, 0, 100, 100, 800, 1, out));
}

// ---- o toque: superfície → LOCAL da janela --------------------------------
TEST(playwindow_touch_local) {
    f32 lx = -1, ly = -1;
    // dentro: as coords DA JANELA
    EXPECT(playwin::toLocal(100, 50, 400, 200, 150, 80, lx, ly));
    EXPECT(lx == 50 && ly == 30);
    // as bordas: x∈[0,w) y∈[0,h)
    EXPECT(playwin::toLocal(100, 50, 400, 200, 100, 50, lx, ly));
    EXPECT(lx == 0 && ly == 0);
    EXPECT(!playwin::toLocal(100, 50, 400, 200, 99, 50, lx, ly));   // x<0
    EXPECT(!playwin::toLocal(100, 50, 400, 200, 500, 50, lx, ly));  // x>=w
    EXPECT(!playwin::toLocal(100, 50, 400, 200, 100, 250, lx, ly)); // y>=h
    EXPECT(!playwin::toLocal(100, 50, 400, 200, 100, 49, lx, ly));  // y<0
    // o RETORNO false nunca mexe nos outs (o chamador decide)
    EXPECT(lx == 0 && ly == 0);
}

// ---- o fit (o ESPELHO do playWindowFit do Kotlin — os MESMOS números) -----
TEST(playwindow_fit_mirror) {
    f32 w = 0, h = 0;
    // auto: a área útil inteira
    playwin::fit(0.0f, 768, 260, w, h);
    EXPECT(w == 768 && h == 260);
    playwin::fit(-1.0f, 100, 50, w, h);
    EXPECT(w == 100 && h == 50);
    // 16:9 paisagem: a ALTURA manda — os MESMOS números do pin Kotlin
    playwin::fit(16.0f / 9.0f, 768, 260, w, h);
    EXPECT(std::fabs(h - 260) < 0.01f);
    EXPECT(std::fabs(w - 260.0f * 16.0f / 9.0f) < 0.01f);
    EXPECT(std::fabs(w / h - 16.0f / 9.0f) < 0.001f);
    // 1:1 retrato: a LARGURA manda (260×260 — o MESMO número do Kotlin)
    playwin::fit(1.0f, 260, 768, w, h);
    EXPECT(std::fabs(w - 260) < 0.01f && std::fabs(h - 260) < 0.01f);
    // 18:9 paisagem: 520×260 (o MESMO número do Kotlin)
    playwin::fit(2.0f, 768, 260, w, h);
    EXPECT(std::fabs(w - 520) < 0.01f && std::fabs(h - 260) < 0.01f);
    // 4:3 paisagem: a ALTURA manda também (768/(4/3)=576 > 260)
    playwin::fit(4.0f / 3.0f, 768, 260, w, h);
    EXPECT(std::fabs(h - 260) < 0.01f);
    EXPECT(std::fabs(w - 260.0f * 4.0f / 3.0f) < 0.01f);
    // degenerados: a área útil (coerce a zero)
    playwin::fit(16.0f / 9.0f, 0, 0, w, h);
    EXPECT(w == 0 && h == 0);
    playwin::fit(std::nan(""), 100, 50, w, h);
    EXPECT(w == 100 && h == 50);
    // o invariante em QUALQUER par (o WYSIWYG do palco do Canva)
    for (int aw = 40; aw <= 1000; aw += 40) {
        for (int ah = 40; ah <= 500; ah += 20) {
            for (const f32 aspect : {4.0f / 3.0f, 16.0f / 9.0f, 2.0f, 1.0f}) {
                playwin::fit(aspect, static_cast<f32>(aw),
                             static_cast<f32>(ah), w, h);
                EXPECT(w <= aw + 0.01f && h <= ah + 0.01f);
                if (w > 1 && h > 1) {
                    EXPECT(std::fabs(w / h - aspect) < 0.001f);
                }
            }
        }
    }
}

// ---- os ops da bridge ------------------------------------------------------
// (o lambda COM captura não converte em ponteiro de função — o estado do
// teste vive num static do ficheiro apontado por g_th1229, o MESMO molde
// do g_th do test_editor_bridge)
static struct {
    int enterCalls = 0, leaveCalls = 0;
    std::string aspectApplied;
} g_th1229;
static decltype(g_th1229)* g_th = &g_th1229;

TEST(playwindow_bridge_ops) {
    bridge::Host host;
    host.enterPlay = [] { ++g_th->enterCalls; };
    host.leavePlay = [] { ++g_th->leaveCalls; };
    host.setPlayAspect = [](const char* label) {
        // o molde do main: valida pela tabela (auto/fora-da-tabela)
        const i32 id = playwin::aspectId(label);
        if (std::strcmp(label, "auto") != 0 && id == 0) {
            return false;
        }
        g_th->aspectApplied = playwin::aspectLabel(id);
        return true;
    };
    host.playAspectLabel = [] {
        return g_th->aspectApplied.c_str();
    };
    bridge::install(host);
    const auto enqueue = [](const std::string& c) {
        return bridge::enqueueCommand(c.data(), c.size());
    };

    // (1) o setPlayAspect VÁLIDO aplica (o snapshot publica o valor REAL)
    EXPECT(enqueue(R"({"op":"setPlayAspect","aspect":"16:9"})"));
    bridge::frameTick(0.2f);
    EXPECT(g_th1229.aspectApplied == "16:9");
    EXPECT(bridge::snapshotCopy().find("\"aspect\":\"16:9\"") !=
           std::string::npos);
    // o INVÁLIDO recusa (fora da tabela — nunca chega a aplicar)
    EXPECT(enqueue(R"({"op":"setPlayAspect","aspect":"21:9"})"));
    bridge::frameTick(0.2f);
    EXPECT(g_th1229.aspectApplied == "16:9");   // inalterado
    // o «auto» é um valor VÁLIDO (voltar ao ecrã inteiro)
    EXPECT(enqueue(R"({"op":"setPlayAspect","aspect":"auto"})"));
    bridge::frameTick(0.2f);
    EXPECT(g_th1229.aspectApplied == "auto");

    // (2) o playWindowRect VÁLIDO publica + o ECO no snapshot "play.window"
    f32 pr[4] = {0, 0, 0, 0};
    EXPECT(!bridge::composePlayWindowRect(pr));   // ainda nada publicado
    EXPECT(enqueue(R"({"op":"playWindowRect","x":100,"y":50,"w":462,"h":260})"));
    bridge::frameTick(0.2f);
    EXPECT(bridge::composePlayWindowRect(pr));
    EXPECT(pr[0] == 100 && pr[1] == 50 && pr[2] == 462 && pr[3] == 260);
    {
        const std::string s = bridge::snapshotCopy();
        EXPECT(s.find("\"window\":{") != std::string::npos);
        EXPECT(s.find("\"ok\":true") != std::string::npos);
        EXPECT(s.find("\"w\":462") != std::string::npos);
    }
    // o LIXO é recusado E desliga a janela (o MESMO contrato do
    // viewportRect: um rect degenerado de transição derruba o anterior —
    // a engine segue no Play clássico até um publish NOVO e válido)
    EXPECT(enqueue(R"({"op":"playWindowRect","x":0,"y":0,"w":0,"h":0})"));
    bridge::frameTick(0.2f);
    EXPECT(!bridge::composePlayWindowRect(pr));

    // (3) o op "play" LIMPA a janela da sessão anterior (um rect VELHO
    // nunca atravessa um Play novo — a UI publica o NOVO ao montar)
    EXPECT(enqueue(R"({"op":"play"})"));
    bridge::frameTick(0.2f);
    EXPECT(g_th1229.enterCalls == 1);
    EXPECT(!bridge::composePlayWindowRect(pr));
    EXPECT(bridge::snapshotCopy().find("\"window\":{\"ok\":false") !=
           std::string::npos);
    // re-publica e o op "stop" LIMPA de novo (o ciclo completo)
    EXPECT(enqueue(R"({"op":"playWindowRect","x":10,"y":10,"w":400,"h":225})"));
    bridge::frameTick(0.2f);
    EXPECT(bridge::composePlayWindowRect(pr));
    EXPECT(enqueue(R"({"op":"stop"})"));
    bridge::frameTick(0.2f);
    EXPECT(g_th1229.leaveCalls == 1);
    EXPECT(!bridge::composePlayWindowRect(pr));
    // o snapshot do editor NÃO publica janela enganadora (ok=false)
    EXPECT(bridge::snapshotCopy().find("\"window\":{\"ok\":false") !=
           std::string::npos);

    // (4) o canal é PRÓPRIO: o viewportRect do editor NÃO mexe na janela
    // (os DOIS rects vivem ao mesmo tempo, cada um no seu comando)
    EXPECT(enqueue(R"({"op":"playWindowRect","x":5,"y":5,"w":320,"h":180})"));
    bridge::frameTick(0.2f);
    EXPECT(enqueue(R"({"op":"viewportRect","x":300,"y":60,"w":900,"h":600})"));
    bridge::frameTick(0.2f);
    f32 vr[4] = {-1, -1, -1, -1};
    EXPECT(bridge::composeViewportRect(vr));
    EXPECT(vr[0] == 300 && vr[2] == 900);        // o do editor segue dele
    EXPECT(bridge::composePlayWindowRect(pr));
    EXPECT(pr[0] == 5 && pr[2] == 320);          // o da janela intacto
}
