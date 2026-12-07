// tests/test_estabilidade1226.cpp — 1.2.26 (o bloco de ESTABILIDADE do
// dono): A ÁGUA/CORDA/VEGETAÇÃO VISÍVEIS + O FIM DO TRAVAMENTO.
//
// O print do dono (C33 1.2.25/188): «os testes host passam, mas o
// aparelho prova o contrário» — a água/corda/vegetação com o motivo «o
// renderizador não inicializou» e o motor a colar com a UI viva. Os
// pins da fase (a causa raiz do BOOT vive na FASE 1.2.26 do c33_virtual
// — o bootLayers é do main.cpp; AQUI afervel-se o que é GL-free):
//   · O FALLBACK SIMPLES GARANTIDO (WaterRender/VegetationRender): o
//     shader COMPLETO falha (o injetor do stub) → o SIMPLES assumE
//     (cor+alpha) → ok() VERDADEIRO + o AVISO no engine.log + o draw
//     CONTINUA (1 draw call) — «shader falhado NÃO é água invisível»;
//   · A NOTA DA LINHA POSITIVA (DrawDiag): as «512 plantas» da
//     vegetação e o «shader simples» do fallback viajam NA MESMA linha
//     (o dono lê a contagem real de instâncias);
//   · O ANEL DE EVENTOS DO LOOP (EngineLoopDiag): os últimos 20 eventos
//     + a linha «loop:» — o que o DUMP do detector passa a mostrar (o
//     estado do loop distingue o fundo do Android do travamento real).
//
// MUTAÇÕES (coladas no RELATORIO-1.2.26.md):
//   M-Ea — o fallback morre (o init devolve false sem tentar o SIMPLES)
//          → os pins 1/3 vermelhos (a água invisível de sempre).
//   M-Eb — o anel perde o ring (só guarda o último evento) → o pin 5
//          vermelho (o dump sem história).
#include "TestFramework.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "components/VegetationComp.h"
#include "platform/EngineLog.h"
#include "platform/EngineLoopDiag.h"
#include "render/DrawDiag.h"
#include "render/VegetationRender.h"
#include "render/VegetationShader.h"
#include "render/WaterRender.h"
#include "render/WaterShader.h"
#include <GLES3/gl3.h>   // o stub (o injetor failShaderCompileCalls + as stats)

using namespace vv;

namespace {
// o rmrf local (o molde do test_drawdiag1214)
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
// PIN 1 — O FALLBACK SIMPLES DA ÁGUA: o shader COMPLETO falha → o SIMPLES
// garantido assume → a água DESENHA (1 draw) com o AVISO na Consola
// ---------------------------------------------------------------------------
TEST(estabilidade1226_agua_o_fallback_simples_garante_o_draw) {
    rmrfLocal("test-estab1226-logs");
    EXPECT(vv::elog::init("test-estab1226-logs"));
    WaterRender wr;
    // o caminho COMPLETO de sempre (o injetor desligado)
    glstub::reset();
    EXPECT(wr.init());
    EXPECT_MSG(!wr.fallbackActive(),
               "estabilidade1226: com o shader saudável o fallback NÃO "
               "está ativo");
    EXPECT(wr.initError() == nullptr);
    const f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    WaterRender::Params p;
    p.vp = vp;
    p.half[0] = 2.0f;
    p.half[1] = 2.0f;
    DrawStats st = wr.draw(p);
    EXPECT(st.drawCalls == 1);

    // O INJETOR: as próximas 2 consultas de COMPILE_STATUS falham (o VS e
    // o FS do COMPLETO) — o SIMPLES assumE SEM device
    wr.destroy();
    glstub::reset();
    glstub::failShaderCompileCalls = 2;
    EXPECT(wr.init());
    EXPECT_MSG(wr.ok() && wr.fallbackActive(),
               "estabilidade1226: o shader COMPLETO falhou e o SIMPLES "
               "garantido NÃO assumiu (a água ficaria invisível — o "
               "print do dono)");
    EXPECT_MSG(wr.initError() == nullptr,
               "estabilidade1226: com o fallback ATIVO não há erro de "
               "init (o draw acontece — o aviso é a via da Consola)");
    // o AVISO chega ao engine.log (a Consola lê o tail)
    std::vector<std::string> tail;
    elog::readTail(tail, 32, nullptr);
    bool achouAviso = false;
    for (const std::string& l : tail) {
        if (l.find("SIMPLES garantido") != std::string::npos &&
            l.find("WaterRender") != std::string::npos) {
            achouAviso = true;
        }
    }
    EXPECT_MSG(achouAviso,
               "estabilidade1226: o AVISO do fallback não chegou ao "
               "engine.log (o dono ficaria sem saber PORQUÊ a água está "
               "simples)");
    // o DRAW continua (a regra: «em vez de não desenhar»)
    glstub::reset();
    st = wr.draw(p);
    EXPECT_MSG(st.drawCalls == 1,
               "estabilidade1226: o draw da água NO FALLBACK deixou de "
               "ser 1 call (%u)",
               st.drawCalls);
    // o CAMINHO COMPLETO VOLTA: re-init sem o injetor limpa o fallback
    wr.destroy();
    glstub::reset();
    EXPECT(wr.init());
    EXPECT_MSG(!wr.fallbackActive(),
               "estabilidade1226: o re-init saudável não LIMPOU o "
               "fallback (o Fresnel nunca mais voltava)");
    wr.destroy();
    glstub::reset();
}

// ---------------------------------------------------------------------------
// PIN 2 — os FONTES do fallback são o PAR MAIS SIMPLES que um GLES 3.0
// aceita (a auditoria da causa GE8320: nada de inteiros no FS, nada de
// hash, nada de Fresnel — cor+alpha e a grelha posicionada)
// ---------------------------------------------------------------------------
TEST(estabilidade1226_os_fontes_do_fallback_sao_minimos) {
    const std::string vsA(agua::kVertexSimpleSrc);
    const std::string fsA(agua::kFragmentSimpleSrc);
    // SEM onda, SEM normal, SEM Fresnel (o risco todo fora)
    EXPECT(vsA.find("waveHeightGL") == std::string::npos);
    EXPECT(vsA.find("vNormal") == std::string::npos);
    EXPECT(fsA.find("fres") == std::string::npos);
    EXPECT(fsA.find("reflect") == std::string::npos);
    // a LIÇÃO P0 no FS simples também (o highp int desde o 1.º dia)
    EXPECT(fsA.find("precision highp int;") != std::string::npos);
    // o par mínimo: posição + cor + alpha
    EXPECT(vsA.find("uVP") != std::string::npos &&
           vsA.find("uOrigin") != std::string::npos &&
           vsA.find("uHalf") != std::string::npos);
    EXPECT(fsA.find("uWaterCol") != std::string::npos &&
           fsA.find("uAlpha") != std::string::npos);

    const std::string vsV(veg::kVertexSimpleSrc);
    const std::string fsV(veg::kFragmentSimpleSrc);
    // SEM o campo de vento (o hash uint — o risco do GE8320), SEM o
    // desenho procedural (o discard)
    EXPECT(vsV.find("windHashGL") == std::string::npos);
    EXPECT(vsV.find("windFieldGL") == std::string::npos);
    EXPECT(fsV.find("discard") == std::string::npos);
    EXPECT(fsV.find("uKind") == std::string::npos);
    // o bilboard sobrevive (a leitura da forma) + a LIÇÃO P0
    EXPECT(vsV.find("uEye") != std::string::npos &&
           vsV.find("uSize") != std::string::npos);
    EXPECT(fsV.find("precision highp int;") != std::string::npos);
}

// ---------------------------------------------------------------------------
// PIN 3 — O FALLBACK DA VEGETAÇÃO: idem água — o quad SÓLIDO desenha
// instanciado mesmo com o shader completo morto
// ---------------------------------------------------------------------------
TEST(estabilidade1226_veg_o_fallback_simples_garante_o_draw) {
    VegetationRender vr;
    glstub::reset();
    EXPECT(vr.init());
    EXPECT(!vr.fallbackActive());
    veg::VegInstance plantas[4] = {};
    plantas[0] = {0.0f, 0.0f, 0.0f, 0.1f};
    plantas[1] = {1.0f, 0.0f, 0.0f, 0.4f};
    plantas[2] = {0.0f, 1.0f, 0.0f, 0.7f};
    plantas[3] = {1.0f, 1.0f, 0.0f, 0.9f};
    const f32 vp[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    VegetationRender::Params p;
    p.vp = vp;
    p.plants = plantas;
    p.count = 4;
    DrawStats st = vr.draw(p);
    EXPECT(st.drawCalls == 1 && st.vertices == 16);   // 4×4 vértices

    // o injetor mata o COMPLETO → o SIMPLES assumE
    vr.destroy();
    glstub::reset();
    glstub::failShaderCompileCalls = 2;
    EXPECT(vr.init());
    EXPECT_MSG(vr.ok() && vr.fallbackActive(),
               "estabilidade1226: o fallback da VEGETAÇÃO não assumiu "
               "(as plantas ficariam invisíveis)");
    glstub::reset();
    st = vr.draw(p);
    EXPECT_MSG(st.drawCalls == 1 && st.vertices == 16,
               "estabilidade1226: o draw instanciado NO FALLBACK "
               "deixou de desenhar as plantas");
    vr.destroy();
    glstub::reset();
}

// ---------------------------------------------------------------------------
// PIN 4 — A NOTA DA LINHA POSITIVA: as «N plantas» e o «shader simples»
// viajam na MESMA linha (o dono lê a contagem real de instâncias)
// ---------------------------------------------------------------------------
TEST(estabilidade1226_a_nota_da_linha_positiva) {
    drawdiag::resetForTest();
    rmrfLocal("test-estab1226-logs");
    EXPECT(vv::elog::init("test-estab1226-logs"));
    const u64 k = 0x5555'0000'0006ULL;
    const f32 pos[3] = {2.0f, 0.0f, 2.0f};
    const f32 scl[3] = {8.0f, 1.0f, 8.0f};
    drawdiag::reportDrawn(k, "Mato", "Vegetação", 1u, 2048u, pos, scl,
                          "512 plantas");
    // a nota fica no mapa (os pins leem-na) e na LINHA do engine.log
    EXPECT(drawdiag::lastNoteOf(k) != nullptr);
    EXPECT(std::strcmp(drawdiag::lastNoteOf(k), "512 plantas") == 0);
    std::vector<std::string> tail;
    elog::readTail(tail, 16, nullptr);
    bool achou = false;
    for (const std::string& l : tail) {
        if (l.find("Mato") != std::string::npos &&
            l.find("512 plantas") != std::string::npos &&
            l.find("desenha") != std::string::npos) {
            achou = true;
        }
    }
    EXPECT_MSG(achou,
               "estabilidade1226: a NOTA («512 plantas») não chegou à "
               "linha positiva da Consola");
    // SEM nota: a linha de sempre (o parâmetro é opcional — nada parte)
    const u64 k2 = 0x6666'0000'0007ULL;
    drawdiag::reportDrawn(k2, "Lago", "Água", 1u, 384u, pos, scl);
    EXPECT(drawdiag::lastNoteOf(k2) == nullptr);
    // a RECUPERAÇÃO com nota nova atualiza o mapa
    drawdiag::report(k, "Mato", "Vegetação", "motivo de teste");
    drawdiag::report(k, "Mato", "Vegetação", nullptr);
    drawdiag::reportDrawn(k, "Mato", "Vegetação", 1u, 2048u, pos, scl,
                          "128 plantas (shader simples)");
    EXPECT(std::strcmp(drawdiag::lastNoteOf(k),
                       "128 plantas (shader simples)") == 0);
    drawdiag::resetForTest();
}

// ---------------------------------------------------------------------------
// PIN 5 — O ANEL DE EVENTOS DO LOOP (EngineLoopDiag): guarda os ÚLTIMOS
// 20, na ordem, e a linha «loop:» carrega o retrato (o dump do detector)
// ---------------------------------------------------------------------------
TEST(estabilidade1226_o_anel_de_eventos_do_loop) {
    loopdiag::resetForTest();
    loopdiag::setT0(100.0);
    // 25 eventos → o anel guarda os ÚLTIMOS 20 (o pedido do dono)
    for (u32 i = 1; i <= 25; ++i) {
        char ev[32];
        std::snprintf(ev, sizeof(ev), "evento-%02u", i);
        loopdiag::push(100.0 + static_cast<double>(i), ev);
    }
    loopdiag::update([](loopdiag::State& st) {
        st.ready = false;
        st.renderMode = 200;
        st.retries = 2;
        std::snprintf(st.bootFail, sizeof(st.bootFail),
                      "4/6 renderer (shaders/materiais)");
    });
    char buf[2048];
    const size_t n = loopdiag::format(buf, sizeof(buf));
    EXPECT(n > 0 && n < sizeof(buf));
    const std::string dump(buf);
    // a linha «loop:» com o retrato (o detector distingue por ela)
    EXPECT(dump.find("loop: ready=0") != std::string::npos);
    EXPECT(dump.find("renderMode=200") != std::string::npos);
    EXPECT(dump.find("watchdog_retries=2") != std::string::npos);
    EXPECT(dump.find("boot=4/6 renderer (shaders/materiais)") !=
           std::string::npos);
    // o ANEL: os últimos 20 dos 25 (o evento-06 ENTRA, o evento-05 SAI)
    EXPECT(dump.find("evento-06") != std::string::npos);
    EXPECT(dump.find("evento-05") == std::string::npos);
    EXPECT(dump.find("evento-25") != std::string::npos);
    // a CRONOLOGIA: o -06 aparece ANTES do -25 na lista
    EXPECT(dump.find("evento-06") < dump.find("evento-25"));
    // a contagem honesta (20 de 25)
    EXPECT(dump.find("ultimos 20 de 25") != std::string::npos);
    // o estado SAUDÁVEL formata igualmente (boot=ok)
    loopdiag::resetForTest();
    loopdiag::update([](loopdiag::State& st) { st.ready = true; });
    loopdiag::format(buf, sizeof(buf));
    const std::string dump2(buf);
    EXPECT(dump2.find("loop: ready=1") != std::string::npos);
    EXPECT(dump2.find("boot=ok") != std::string::npos);
    loopdiag::resetForTest();
}
