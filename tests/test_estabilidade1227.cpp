// tests/test_estabilidade1227.cpp — 1.2.27 (o HOTFIX do boot): A ENGINE
// ARRANCA SEMPRE QUE PUDER — E QUANDO NÃO PODE, DIZ PORQUÊ.
//
// O print do dono (C33 1.2.26/189): «a engine nunca chega a arrancar» — o
// cabeçalho no «a engine a arrancar…» para sempre, fps «—», tics/verts/
// draws 0, «Criar TIC: 0 tipos», a Hierarquia «Cena vazia» e a viewport
// PRETA (a 1.2.25 arrancava — regressão da 1.2.26). Os pins GL-free daqui
// afervel as DUAS metades do HOTFIX:
//   · O INJETOR POR NEEDLE (glstub::failShaderSourceNeedle): a falha
//     CIRÚRGICA de UMA camada (água «uHalf» / vegetação «aPlant» / corda
//     «uCol») — o boot tem de SOBREVIVER a cada uma a morrer SOZINHA (o
//     caminho REAL do boot vive no test_wiring087 — o TU que inclui o
//     platform/main.cpp — e na FASE 1.2.27 do c33_virtual);
//   · O SNAPSHOT MÍNIMO DO BOOT (bridge::publishBootState): publicado nas
//     MUDANÇAS do arranque enquanto !g_ready — o frameTick nunca corre sem
//     g_ready e a UI ficava CEGA no «a arrancar…» eterno; o mínimo leva o
//     passo, o motivo, as retries e o TAIL da consola (os marcadores
//     BOOT n/N chegam ao separador Consola MESMO com o motor parado).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.27.md):
//   M-A — a tolerância do boot morre (a camada opcional a falhar volta a
//         abortar) → o pin do wiring087 + a FASE 1.2.27 vermelhos.
//   M-B — o teto do watchdog morre (kBootWatchdogMaxRetries fora da
//         decisão) → a FASE 1.2.27 vermelha (as retries sobem acima de 2).
#include "TestFramework.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "editor-bridge/EditorBridge.h"
#include "platform/EngineLog.h"
#include "render/RopeRender.h"
#include "render/VegetationRender.h"
#include "render/WaterRender.h"
#include <GLES3/gl3.h>   // o stub (o injetor failShaderSourceNeedle)

using namespace vv;

namespace {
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
// PIN 1 — O INJETOR POR NEEDLE é cirúrgico: mata UMA camada (até ao fundo —
// o COMPLETO e o SIMPLES de fallback), não toca nas vizinhas
// ---------------------------------------------------------------------------
TEST(estabilidade1227_o_injetor_por_needle_e_cirurgico) {
    rmrfLocal("test-estab1227-logs");
    EXPECT(vv::elog::init("test-estab1227-logs"));

    // (a) a ÁGUA morre COMPLETA com o needle dela («uHalf» está no VS do
    // COMPLETO e no VS do SIMPLES — as DUAS tentativas falham)
    {
        WaterRender wr;
        glstub::reset();
        EXPECT(wr.init());
        EXPECT(wr.ok());
        wr.destroy();
        glstub::reset();
        glstub::failShaderSourceNeedle = "uHalf";
        const bool morreu = !wr.init();
        glstub::failShaderSourceNeedle = nullptr;
        EXPECT_MSG(morreu && !wr.ok(),
                   "estabilidade1227: o needle «uHalf» não matou a água "
                   "COMPLETA (o COMPLETO e o SIMPLES tinham de falhar — sem "
                   "isto o pin do boot não aferra a camada a morrer sozinha)");
        EXPECT_MSG(wr.initError() != nullptr,
                   "estabilidade1227: a água morta pelo needle fica SEM o "
                   "motivo (o DrawDiag precisa do errBuf)");
        wr.destroy();
    }

    // (b) a VEGETAÇÃO morre com o needle dela («aPlant» — o atributo de
    // instância do COMPLETO e do SIMPLES)
    {
        VegetationRender vr;
        glstub::reset();
        EXPECT(vr.init());
        vr.destroy();
        glstub::reset();
        glstub::failShaderSourceNeedle = "aPlant";
        const bool morreu = !vr.init();
        glstub::failShaderSourceNeedle = nullptr;
        EXPECT_MSG(morreu && !vr.ok(),
                   "estabilidade1227: o needle «aPlant» não matou a "
                   "vegetação completa (o fallback também tinha de falhar)");
        vr.destroy();
    }

    // (c) a CORDA morre com o needle dela («uCol;» — a declaração EXATA do
    // uniform do FS mínimo; SEM o «;» o needle colidia com o «uColor» da
    // vegetação — a lição da 1.ª run da 1.2.27)
    {
        RopeRender rr;
        glstub::reset();
        EXPECT(rr.init());
        rr.destroy();
        glstub::reset();
        glstub::failShaderSourceNeedle = "uCol;";
        const bool morreu = !rr.init();
        glstub::failShaderSourceNeedle = nullptr;
        EXPECT_MSG(morreu && !rr.ok(),
                   "estabilidade1227: o needle «uCol;» não matou a corda (o "
                   "shader mínimo dela tinha de falhar)");
        rr.destroy();
    }

    // (d) o needle NÃO toca nas vizinhas: o needle da CORDA («uCol;»)
    // deixa a ÁGUA e a VEGETAÇÃO vivas (a falha é cirúrgica — o
    // «uColor» da vegetação NÃO contém «uCol;»)
    {
        WaterRender wr;
        VegetationRender vr;
        glstub::reset();
        glstub::failShaderSourceNeedle = "uCol;";
        const bool aguaViva = wr.init();
        const bool vegViva = vr.init();
        glstub::failShaderSourceNeedle = nullptr;
        EXPECT_MSG(aguaViva && wr.ok(),
                   "estabilidade1227: o needle da corda matou a ÁGUA (o "
                   "injetor deixou de ser cirúrgico — é contagem global?)");
        EXPECT_MSG(vegViva && vr.ok(),
                   "estabilidade1227: o needle da corda matou a VEGETAÇÃO (a "
                   "colisão «uCol» ↔ «uColor» voltou — o needle tem de ser a "
                   "declaração EXATA «uCol;»)");
        wr.destroy();
        vr.destroy();
    }

    // (e) o reset() desliga o injetor (a higiene entre fases do harness)
    {
        WaterRender wr;
        glstub::reset();
        glstub::failShaderSourceNeedle = "uHalf";
        glstub::reset();
        EXPECT_MSG(wr.init() && wr.ok(),
                   "estabilidade1227: o glstub::reset() não desligou o "
                   "needle (a fase seguinte herdaría a morte da camada)");
        wr.destroy();
        glstub::reset();
    }
}

// ---------------------------------------------------------------------------
// PIN 2 — O SNAPSHOT MÍNIMO DO BOOT (publishBootState): o JSON que a UI lê
// quando o frameTick NUNCA corre (boot falhado = !g_ready) — o passo, o
// motivo, as retries e o TAIL da consola (os marcadores BOOT n/N)
// ---------------------------------------------------------------------------
TEST(estabilidade1227_o_snapshot_minimo_do_boot) {
    rmrfLocal("test-estab1227b-logs");
    EXPECT(vv::elog::init("test-estab1227b-logs"));
    // uma linha que o TAIL tem de levar (o marcador do boot no engine.log)
    elog::info("BOOT 1/6 contentRect (EGL init) FALHOU (teste do mínimo)");

    // o snapshot mínimo de um boot MORTO no passo 1 com 2 retries (a forma
    // exata do estado estável do watchdog capado)
    bridge::publishBootState(/*ready=*/false,
                             /*step=*/"1/6 contentRect",
                             /*fail=*/"1/6 contentRect (EGL init)",
                             /*retries=*/2,
                             /*frames=*/0);
    const std::string s = bridge::snapshotCopy();
    EXPECT_MSG(!s.empty(),
               "estabilidade1227: o snapshot mínimo não publicou NADA (a UI "
               "ficaria CEGA no «a engine a arrancar…» — o print do dono)");
    EXPECT_MSG(s.find("\"protocol\"") != std::string::npos,
               "estabilidade1227: o snapshot mínimo sem o protocol (o poll "
               "Kotlin recusa a bridge velha — o decode precisa dele)");
    EXPECT_MSG(s.find("\"boot\"") != std::string::npos &&
                   s.find("\"ready\":false") != std::string::npos,
               "estabilidade1227: o objeto boot não vai no mínimo (a UI não "
               "vê que o arranque não completou)");
    EXPECT_MSG(s.find("1/6 contentRect (EGL init)") != std::string::npos,
               "estabilidade1227: o MOTIVO da falha não vai no mínimo (a UI "
               "não diz PORQUÊ o motor não arrancou)");
    EXPECT_MSG(s.find("\"retries\"") != std::string::npos,
               "estabilidade1227: as retries do watchdog não vão no mínimo");
    EXPECT_MSG(s.find("BOOT 1/6 contentRect (EGL init) FALHOU") !=
                   std::string::npos,
               "estabilidade1227: o TAIL da consola não vai no mínimo (o "
               "print do dono não mostraria o ponto exacto da falha — o "
               "separador Consola lê ESTE tail)");
    EXPECT_MSG(s.find("\"console\"") != std::string::npos,
               "estabilidade1227: a secção consola não vai no mínimo");

    // a forma do BOOT ARRANCANDO (ready=false mas SEM falha — o passo
    // corrente: a UI mostra «a engine a arrancar… (passo X)»)
    bridge::publishBootState(false, "4/6 a água", "", 0, 0);
    const std::string s2 = bridge::snapshotCopy();
    EXPECT_MSG(s2.find("4/6 a água") != std::string::npos,
               "estabilidade1227: o PASSO corrente não vai no mínimo (a UI "
               "não mostra ONDE o arranque está)");
    EXPECT_MSG(s2.find("\"fail\":\"\"") != std::string::npos,
               "estabilidade1227: sem falha o campo fail não vem VAZIO (a UI "
               "acusaria um boot falhado que não falhou)");
}
