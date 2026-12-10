// tests/test_fix1230.cpp — 1.2.30 (R-088 · FIX do print do dono 1.2.29):
// A JANELA DE PLAY VAZIA + O DOCK DESPROPORCIONADO + A CONSOLA CORTADA.
//
// O PRINT DO DONO (C33, v1.2.29): «o interior da janela está vazio, na
// cor azul-escuro do painel» + «a viewport fica reduzida a uma faixa de
// ~100 px e a Hierarquia fica sem lista» + «as linhas da Consola estão
// cortadas a meio da frase («…as cenas antigas carreg») e o aviso
// “componente estacionado” repete-se». Os pins da versão:
//   · PIN 1 — O EDGE-TRIGGER DO DRAWDIAG COM MOTIVO LONGO: o buffer
//     reason[112] TRUNCAVA a cópia guardada do kMotivo (124 chars) e o
//     strcmp do frame seguinte via o original ≠ cópia cortada → o warn
//     disparava a CADA FRAME (PROVADO no harness 1.2.29: 2050 linhas ≈
//     3 TICs × ~683 frames). Com reason[256] a cópia fica IGUAL e o
//     edge assenta: UMA linha por TIC e por carregamento de cena.
//   · PIN 2 — O TAIL DA CONSOLA NÃO CORTA A FRASE: o kViewerLineMax de
//     200 chars comia a linha do DrawDiag (ts 27 + prefixo ~45 + motivo
//     124 ≈ 196-210) a meio («…as cenas antigas carreg»); 512 carrega a
//     linha INTEIRA.
//   · PIN 3 — AS FAIXAS DO SCRIM (playwin::scrimBands — o ESPELHO C++ do
//     playScrimBands do Kotlin): 4 faixas cobrem o ecrã MENOS o buraco
//     (a soma das áreas = ecrã − buraco; nenhuma banda toca o buraco) —
//     o scrim de antes pintava o ecrã INTEIRO e tapava o jogo.
//   · PIN 4 — O ORÇAMENTO DO DOCK (dockbudget — o ESPELHO C++ do
//     dockClamp/dockDefaultFor/dockApplied do Kotlin): no C33 (corpo
//     272dp) o default é 38% (≈103dp), o teto é corpo−160 (112dp — a
//     viewport mínima) e o chão da Consola (204) CEDE; no ecrã alto o
//     chão da Consola VIVE. O clamp de 1.2.29 tinha o chão (161-204)
//     ACIMA do teto (136) → range degenerado → a faixa de ~100px.
//
// MUTAÇÕES (ver o RELATORIO-1.2.30.md §provas):
//   M-A1 — reason volta a 112 → PIN 1 vermelho (o warn por frame volta).
//   M-A2 — kViewerLineMax volta a 200 → PIN 2 vermelho (a frase corta).
//   M-A3 — o scrimBands devolve as 4 faixas SEM excluir o buraco (a
//          esquerda/direita a largura total) → PIN 3 vermelho.
//   M-A4 — o teto do dockbudget volta a 50% do corpo (sem o −160) →
//          PIN 4 vermelho (o teto 136 < chão no C33).
#include "TestFramework.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/Parked.h"
#include "platform/EngineLog.h"
#include "render/DrawDiag.h"
#include "ui/DockBudget.h"
#include "ui/PlayWindow.h"

using namespace vv;

namespace {
bool nearEqF(f32 a, f32 b, f32 eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}
void rmrfLocal(const char* dir) {
    std::string cmd = "rm -rf '";
    cmd += dir;
    cmd += "'";
    if (std::system(cmd.c_str()) != 0) {
        // best-effort (o dir pode não existir — é o pretendido)
    }
}
// conta as linhas do tail que contêm o needle (o contador do PIN 1)
int tailCount(const char* needle, int maxLines = 400) {
    std::vector<std::string> tail;
    elog::readTail(tail, maxLines, nullptr);
    int n = 0;
    for (const std::string& l : tail) {
        if (l.find(needle) != std::string::npos) ++n;
    }
    return n;
}
} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — o EDGE-TRIGGER COM MOTIVO LONGO (a causa provada da repetição)
// ---------------------------------------------------------------------------
TEST(fix1230_drawdiag_motivo_longo_edge_uma_linha) {
    drawdiag::resetForTest();
    rmrfLocal("test-fix1230-logs");
    EXPECT(vv::elog::init("test-fix1230-logs"));
    EXPECT(vv::elog::active());
    // o kMotivo REAL do Parked.h (124 chars — o que o dono VÊ cortado)
    const char* motivo = parked::kMotivo;
    EXPECT(static_cast<int>(std::strlen(motivo)) > 112);
    const u64 k = 0x1230'0000'0001ULL;
    // o NASCER: a linha entra no log 1×
    const unsigned long long antes = elog::lineCount();
    drawdiag::report(k, "Water", "Água", motivo);
    EXPECT(elog::lineCount() == antes + 1u);
    // a CÓPIA guardada é IGUAL ao original BYTE A BYTE (o reason[256]
    // carrega os 124; o bug: o reason[112] guardava 111 e o strcmp do
    // frame seguinte via «diferente» → o warn repetia a cada frame)
    const char* guardado = drawdiag::lastReasonOf(k);
    EXPECT(guardado != nullptr);
    EXPECT_MSG(guardado != nullptr &&
                   std::strcmp(guardado, motivo) == 0,
               "a cópia guardada do motivo tem de ser IGUAL ao original "
               "(se truncar, o edge-trigger parte-se e o warn dispara a "
               "cada frame — o print do dono 1.2.29)");
    // A MESMA razão N frames depois: SILÊNCIO (o 1.2.29 logava TODOS —
    // 3 TICs × ~683 frames = 2050 linhas no harness)
    for (int i = 0; i < 10; ++i) {
        drawdiag::report(k, "Water", "Água", motivo);
    }
    EXPECT(elog::lineCount() == antes + 1u);
    // o tail tem EXATAMENTE UMA linha do TIC (uma por TIC e por
    // carregamento de cena — o contrato da 1.2.30)
    EXPECT(tailCount("componente estacionado") == 1);
    // a linha no tail está INTEIRA (o fim do motivo chega ao log — o
    // kViewerLineMax de 200 comia o «…carregam sem erro»)
    {
        std::vector<std::string> tail;
        elog::readTail(tail, 40, nullptr);
        bool inteira = false;
        for (const std::string& l : tail) {
            if (l.find("carregam sem erro") != std::string::npos) {
                inteira = true;
            }
        }
        EXPECT_MSG(inteira, "a linha do kMotivo chega INTEIRA ao tail (o "
                            "corte «…as cenas antigas carreg» do print)");
    }
    drawdiag::resetForTest();
}

// ---------------------------------------------------------------------------
// PIN 2 — o TAIL NÃO CORTA FRASES: linha >200 chars sai COMPLETA (512)
// ---------------------------------------------------------------------------
TEST(fix1230_readtail_linha_longa_inteira) {
    rmrfLocal("test-fix1230-logs2");
    EXPECT(vv::elog::init("test-fix1230-logs2"));
    // o texto MAIS LONGO que o teto antigo (200): ~260 chars com sentinelas
    // no INÍCIO e no FIM — o pin aferra as DUAS pontas
    std::string texto = "fix1230: o INICIO da linha longa";
    for (int i = 0; i < 18; ++i) {
        texto += " 0123456789ABCDEFGH";   // 20 chars × 18 = 360
    }
    texto += " — o FIM da linha longa";
    EXPECT(static_cast<int>(texto.size()) > 300);
    elog::warn("%s", texto.c_str());
    std::vector<std::string> tail;
    elog::readTail(tail, 10, nullptr);
    bool inteira = false;
    for (const std::string& l : tail) {
        if (l.find("o INICIO da linha longa") != std::string::npos &&
            l.find("o FIM da linha longa") != std::string::npos) {
            inteira = true;
        }
    }
    EXPECT_MSG(inteira, "a linha de 300+ chars chega INTEIRA ao tail (o "
                        "kViewerLineMax de 200 cortava a meio da frase — "
                        "o print do dono 1.2.29)");
}

// ---------------------------------------------------------------------------
// PIN 3 — AS FAIXAS DO SCRIM: cobrem o ecrã MENOS o buraco
// ---------------------------------------------------------------------------
TEST(fix1230_scrim_bands_o_buraco_fica_livre) {
    f32 b[4][4];
    // o caso do C33 (800×360 dp / 1600×720 px em dp): janela 16:9 centrada
    const f32 sw = 800.0f, sh = 360.0f;
    const f32 hx = 220.0f, hy = 50.0f, hw = 360.0f, hh = 202.5f;
    EXPECT(playwin::scrimBands(sw, sh, hx, hy, hw, hh, b));
    // (1) a SOMA das áreas das faixas = ecrã − buraco (nada mais falta)
    f32 soma = 0.0f;
    for (int i = 0; i < 4; ++i) {
        EXPECT(b[i][2] >= 0.0f && b[i][3] >= 0.0f);   // nunca negativas
        soma += b[i][2] * b[i][3];
    }
    EXPECT(nearEqF(soma, sw * sh - hw * hh, 1.0f));
    // (2) NENHUMA faixa interseta o INTERIOR do buraco (o jogo vê-se)
    for (int i = 0; i < 4; ++i) {
        const f32 x0 = b[i][0], y0 = b[i][1];
        const f32 x1 = x0 + b[i][2], y1 = y0 + b[i][3];
        const bool interseta =
            x0 < hx + hw && x1 > hx && y0 < hy + hh && y1 > hy;
        EXPECT_MSG(!interseta, "a faixa %d do scrim interseta o buraco "
                               "(taparia o jogo)", i);
    }
    // (3) as faixas + o buraco RECONSTRUEM o ecrã (o ecrã todo coberto —
    // o editor por baixo fica TODO escurecido, sem furos)
    {
        // varre uma grelha de pontos do ecrã: cada ponto ou está numa
        // faixa, ou está no buraco (nunca ao ar)
        int descobertos = 0;
        for (int gy = 0; gy < 36; ++gy) {
            for (int gx = 0; gx < 80; ++gx) {
                const f32 px = (gx + 0.5f) * 10.0f;
                const f32 py = (gy + 0.5f) * 10.0f;
                bool coberto =
                    px >= hx && px < hx + hw && py >= hy && py < hy + hh;
                for (int i = 0; i < 4 && !coberto; ++i) {
                    if (px >= b[i][0] && px < b[i][0] + b[i][2] &&
                        py >= b[i][1] && py < b[i][1] + b[i][3]) {
                        coberto = true;
                    }
                }
                if (!coberto) ++descobertos;
            }
        }
        EXPECT(descobertos == 0);
    }
    // (4) o rect FORA do ecrã é CLAMPADO (o contrato do clampToContent —
    // as faixas nascem do rect já contido)
    EXPECT(playwin::scrimBands(sw, sh, -50.0f, -30.0f, 360.0f, 202.5f, b));
    EXPECT(nearEqF(b[2][2], 0.0f));   // a esquerda do buraco encostou a 0
    // (5) o buraco que ENGOLE o ecrã → as faixas nascem TODAS a ZERO (nada
    // se pinta: o jogo fica no ecrã inteiro — o «auto» do Play clássico;
    // o drawBehind do Kotlin salta as faixas de área zero)
    EXPECT(playwin::scrimBands(sw, sh, 0.0f, 0.0f, sw, sh, b));
    for (int i = 0; i < 4; ++i) {
        EXPECT(b[i][2] * b[i][3] == 0.0f);
    }
    // (6) o rect DEGENERADO (NaN/zero) → false (sanidade da bridge)
    EXPECT(!playwin::scrimBands(sw, sh, std::nanf(""), 10.0f, 100.0f,
                                100.0f, b));
    EXPECT(!playwin::scrimBands(sw, sh, 10.0f, 10.0f, 0.0f, 0.0f, b));
}

// ---------------------------------------------------------------------------
// PIN 4 — O ORÇAMENTO DO DOCK (o clamp novo vs o degenerado da 1.2.29)
// ---------------------------------------------------------------------------
TEST(fix1230_dock_budget_o_c33_recupera_a_viewport) {
    // o C33 paisagem: corpo útil ≈ 272dp (360 − insets − toolbar − status)
    const f32 corpo = 272.0f;
    f32 lo = 0.0f, hi = 0.0f;
    // (1) o TETO é corpo − 160 (a viewport mínima manda) — o clamp
    // degenerado da 1.2.29 tinha o teto a 136 e o chão da Consola a 204
    dockbudget::clamp(corpo, false, lo, hi);
    EXPECT(nearEqF(hi, corpo - dockbudget::VIEWPORT_MIN_DP));
    EXPECT(nearEqF(lo, dockbudget::FLOOR_DP));
    // (2) a CONSOLA no C33: o chão de 204 CEDE ao teto (a ordem nova:
    // a viewport mínima manda; a leitura do log recolhe-se a um toque)
    dockbudget::clamp(corpo, true, lo, hi);
    EXPECT(nearEqF(lo, dockbudget::FLOOR_DP));
    EXPECT(nearEqF(hi, corpo - dockbudget::VIEWPORT_MIN_DP));
    EXPECT(lo <= hi);   // NUNCA degenerado (o range da 1.2.29 era 204..204
                        // com o teto a 136 — um PONTO acima do teto)
    // (3) o DEFAULT de 38% CABE no range (a viewport fica com 62% ≥ 160)
    const f32 def = dockbudget::defaultFor(corpo);
    EXPECT(nearEqF(def, corpo * dockbudget::DEFAULT_PCT));
    EXPECT(def >= lo && def <= hi);
    EXPECT(corpo - def >= dockbudget::VIEWPORT_MIN_DP - 1.0f);
    // (4) o APPLIED: o sentinel -1 («nunca escolheu») → o default; o
    // valor guardado acima do teto CORTA (o clamp manda)
    EXPECT(nearEqF(dockbudget::applied(-1.0f, corpo, true), def));
    EXPECT(nearEqF(dockbudget::applied(500.0f, corpo, false),
                   corpo - dockbudget::VIEWPORT_MIN_DP));
    EXPECT(nearEqF(dockbudget::applied(20.0f, corpo, false),
                   dockbudget::FLOOR_DP));
    // (5) o ecrã ALTO (corpo 700dp): o chão da Consola de 204 VIVE (o
    // R-086 «6 linhas» continua nos ecrãs onde CABE) e o teto continua
    // preso à VIEWPORT MÍNIMA (700−160=540 < o 80% de 560 — a viewport
    // manda SEMPRE, mesmo nos ecrãs altos)
    dockbudget::clamp(700.0f, true, lo, hi);
    EXPECT(nearEqF(lo, dockbudget::CONSOLE_FLOOR_DP));
    EXPECT(nearEqF(hi, 700.0f - dockbudget::VIEWPORT_MIN_DP));
    // (6) O INVARIANTE em TODOS os corpos: o dock aplicado NUNCA deixa a
    // viewport abaixo de 160 (exceto nos corpos onde nem o CHÃO cabe —
    // o próprio corpo < 258: aí o dock inteiro é minúsculo por definição)
    for (f32 c = 258.0f; c <= 900.0f; c += 61.0f) {
        f32 l2 = 0.0f, h2 = 0.0f;
        dockbudget::clamp(c, true, l2, h2);
        EXPECT_MSG(c - h2 >= dockbudget::VIEWPORT_MIN_DP - 0.01f,
                   "corpo %.0f: o teto %.1f deixa a viewport em %.1f < 160",
                   (double)c, (double)h2, (double)(c - h2));
    }
    // (7) o corpo DEGENERADO (<= 0): range 0..0 (não crasha)
    dockbudget::clamp(0.0f, true, lo, hi);
    EXPECT(lo == 0.0f && hi == 0.0f);
    EXPECT(dockbudget::defaultFor(0.0f) == 0.0f);
}
