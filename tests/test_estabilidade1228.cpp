// tests/test_estabilidade1228.cpp — 1.2.28 (o HOTFIX DO BOOT · R-086): O
// BOOT PASSIVO + AS CAMADAS ESTACIONADAS.
//
// O print do dono (C33 1.2.27/190): o boot pára DEPOIS do áudio («áudio
// oboe ATIVO» é a última linha; nunca chega ao 6/6 nem diz FALHOU) com a
// viewport preta — DUAS aberturas no MESMO ponto. A 1.2.25 arrancava: a
// regressão está no que a 1.2.26/1.2.27 acrescentaram ao caminho crítico.
// O HOTFIX do dono: o arranque volta ao nível da 1.2.25 (sem watchdog,
// sem sonda glcaps, sem o anel EngineLoopDiag, sem o publishBootState a
// tomar o MUTEX DA BRIDGE na thread da engine) e a Água/Vegetação/Corda
// ficam ESTACIONADAS (fora do boot, do menu «Criar TIC» e dos presets
// visíveis — o código fica compilado, nada se apaga).
//
// Os pins daqui aferram as DUAS metades (GL-free — o caminho REAL do
// boot vive no test_wiring087 e na FASE 1.2.28 do c33_virtual):
//   · PIN 1 — O SNAPSHOT MÍNIMO NASCE NO POLL: o snapshotCopy constrói o
//     objeto "boot" dos ATÓMICOS do BootTrace quando o arranque está
//     pendente (a engine NÃO toma um mutex — a cura da suspeita 1.2.27);
//     o 1.º publish COMPLETO desliga o poll (a entrega do comando);
//   · PIN 2 — O boot-trace.txt (begin + mark): UMA linha fina por passo,
//     fwrite+fflush (a verdade sobrevive a um crash a meio do passo
//     seguinte), os átomicos step/fail actualizados em CADA marcador;
//   · PIN 3 — O ESTACIONAMENTO é o INTERRUPTOR: os flags do core/Parked.h
//     são constexpr true (o boot/menu não tocam nas 3 camadas) e o
//     motivo é a frase honesta que a Consola mostra.
//
// MUTAÇÕES (coladas no RELATORIO-1.2.28.md):
//   M-28a — a camada «agua» volta à bootLayers (o estacionamento desligado
//           no registo) → a FASE 1.2.28 do c33_virtual + o wiring1228
//           vermelhos (os renderers «nascem» outra vez no boot).
//   M-28b — o boottrace::mark sai do bootMark (o traço cala) → o PIN 2
//           vermelho (o boot-trace.txt fica sem os marcadores).
//   M-28c — o snapshotCopy deixa de construir o mínimo (o bootPending
//           ignorado) → o PIN 1 vermelho (a UI volta a ficar CEGA).
#include "TestFramework.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/Parked.h"
#include "editor-bridge/EditorBridge.h"
#include "platform/BootTrace.h"
#include "platform/EngineLog.h"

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

// lê um ficheiro de TEXTO inteiro (o boot-trace.txt do pin 2)
bool readTextFile(const char* path, std::string& out) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        out.append(buf, n);
    }
    std::fclose(f);
    return true;
}
} // namespace

// ---------------------------------------------------------------------------
// PIN 1 — O SNAPSHOT MÍNIMO DO BOOT NASCE NA THREAD DO POLL: o snapshotCopy
// constrói o objeto "boot" (passo/motivo/retries/frames + o TAIL da consola)
// dos ATÓMICOS do BootTrace enquanto o arranque está pendente — a engine
// NÃO toma um único mutex da bridge no caminho crítico (a cura da suspeita
// da regressão 1.2.26/1.2.27 no C33)
// ---------------------------------------------------------------------------
TEST(estabilidade1228_o_snapshot_minimo_nasce_no_poll) {
    rmrfLocal("test-estab1228-logs");
    EXPECT(vv::elog::init("test-estab1228-logs"));
    // uma linha que o TAIL do mínimo tem de levar (o marcador do boot)
    elog::info("BOOT 1/6 contentRect (EGL init) FALHOU (teste do mínimo)");

    // o mundo do arranque pendente: instalado + sem boot (o relógio da UI)
    boottrace::resetForTest();
    bridge::install(bridge::Host{});   // liga o poll do boot (setPollBoot)
    boottrace::setPollBoot(true);      // explícito (o install já o faz)
    boottrace::setStep(boottrace::kStep1);
    boottrace::setFail(boottrace::kFailEgl);

    const std::string s = bridge::snapshotCopy();
    EXPECT_MSG(!s.empty(),
               "estabilidade1228: o snapshot mínimo não publicou NADA (a UI "
               "ficaria CEGA no «a engine a arrancar…» — o print do dono)");
    EXPECT_MSG(s.find("\"protocol\"") != std::string::npos,
               "estabilidade1228: o snapshot mínimo sem o protocol (o poll "
               "Kotlin recusa a bridge velha — o decode precisa dele)");
    EXPECT_MSG(s.find("\"boot\"") != std::string::npos &&
                   s.find("\"ready\":false") != std::string::npos,
               "estabilidade1228: o objeto boot não vai no mínimo (a UI não "
               "vê que o arranque não completou)");
    EXPECT_MSG(s.find("1/6 contentRect: o EGL não inicializou") !=
                   std::string::npos,
               "estabilidade1228: o MOTIVO da falha não vai no mínimo (a UI "
               "não diz PORQUÊ o motor não arrancou — o cabeçalho de 2 linhas "
               "do dono lê ESTE texto)");
    EXPECT_MSG(s.find("BOOT 1/6 contentRect (EGL init) FALHOU") !=
                   std::string::npos,
               "estabilidade1228: o TAIL da consola não vai no mínimo (o "
               "separador Consola lê ESTE tail — o print do dono mostra o "
               "ponto exacto mesmo com o motor parado)");
    EXPECT_MSG(s.find("\"console\"") != std::string::npos,
               "estabilidade1228: a secção consola não vai no mínimo");

    // a forma do boot ARRANCANDO (sem falha — o passo corrente): a UI
    // mostra «a engine a arrancar… (passo X)» e o campo fail vem VAZIO
    boottrace::setFail(boottrace::kFailNone);
    boottrace::setStep(boottrace::kStep6);
    const std::string s2 = bridge::snapshotCopy();
    EXPECT_MSG(s2.find("6/6 cena") != std::string::npos,
               "estabilidade1228: o PASSO corrente não vai no mínimo (a UI "
               "não mostra ONDE o arranque está)");
    EXPECT_MSG(s2.find("\"fail\":\"\"") != std::string::npos,
               "estabilidade1228: sem falha o campo fail não vem VAZIO (a UI "
               "acusaria um boot falhado que não falhou)");

    // A ENTREGA: o publish COMPLETO desliga o poll — o snapshotCopy passa a
    // devolver o ÚLTIMO publicado (o frameTick é o dono do snapshot outra
    // vez; o boot mínimo NÃO se reconstrói para sempre)
    boottrace::setStep(boottrace::kStep4);   // um passo NOVO (não pode
                                             // aparecer no snapshot velho)
    boottrace::setPollBoot(false);           // o que o publish completo faz
    const std::string s3 = bridge::snapshotCopy();
    EXPECT_MSG(s3 == s2,
               "estabilidade1228: o poll do boot não desligou com o publish "
               "completo (o snapshotCopy continuaria a reconstruir o mínimo "
               "para sempre — o passo 4/6 não podia estar ali)");

    // o arranque COMPLETO antes do 1.º publish: o poll segue ARMADO até o
    // frameTick publicar — o mínimo com ready=true é a ÚLTIMA coisa que a
    // UI vê antes do snapshot completo (a transição sem «a arrancar…"
    // fantasma)
    boottrace::setPollBoot(true);
    boottrace::setReady(true);
    const std::string s4 = bridge::snapshotCopy();
    EXPECT_MSG(s4.find("\"ready\":true") != std::string::npos,
               "estabilidade1228: o mínimo com o boot PRONTO não publica "
               "ready=true (a linha do projeto da UI não trocaria para o "
               "nome do projeto)");
    EXPECT_MSG(s4.find("\"step\":\"pronto\"") != std::string::npos,
               "estabilidade1228: o passo do boot pronto não diz pronto "
               "(a tabela do BootTrace é a fonte)");

    bridge::shutdown();
    boottrace::resetForTest();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 2 — O boot-trace.txt: UMA linha fina por passo com fwrite+fflush (a
// verdade sobrevive a um crash a meio do passo SEGUINTE) + os átomicos
// step/fail actualizados em CADA marcador (o poll lê-os sem lock)
// ---------------------------------------------------------------------------
TEST(estabilidade1228_o_boot_trace_txt) {
    rmrfLocal("test-estab1228b-logs");
    EXPECT(vv::elog::init("test-estab1228b-logs"));
    boottrace::resetForTest();

    // o android_main do device chama begin(); o harness idem (o traço é do
    // PROCESSO — os INIT de rotação continuam no MESMO ficheiro)
    boottrace::begin("1.2.28-teste");
    boottrace::mark(2, "storage (projeto)", true);
    boottrace::mark(1, "contentRect (EGL init)", true);
    boottrace::mark(3, "fontes", true);
    boottrace::mark(4, "shaders/materiais", true);
    boottrace::mark(6, "cena", true);
    boottrace::setReady(true);

    std::string trace;
    EXPECT_MSG(readTextFile("test-estab1228b-logs/boot-trace.txt", trace),
               "estabilidade1228: o boot-trace.txt não nasceu no diretório "
               "de logs (o dono não teria O ficheiro do hotfix)");
    EXPECT_MSG(trace.find("1.2.28-teste") != std::string::npos,
               "estabilidade1228: o cabeçalho de versão não vai no traço (o "
               "dono não sabe QUE build traçou)");
    EXPECT_MSG(trace.find("BOOT 2/6 storage (projeto) OK") !=
                   std::string::npos,
               "estabilidade1228: o marcador fino do passo 2 não vai no "
               "traço");
    EXPECT_MSG(trace.find("BOOT 4/6 shaders/materiais OK") !=
                   std::string::npos,
               "estabilidade1228: o marcador fino do renderer não vai no "
               "traço");
    EXPECT_MSG(trace.find("BOOT 6/6 cena OK") != std::string::npos,
               "estabilidade1228: o marcador fino da cena não vai no traço");

    // os átomicos acompanharam os marcadores (o passo FINAL + o ready)
    EXPECT_MSG(boottrace::g_step.load() == boottrace::kStepReady,
               "estabilidade1228: o átomico do passo não acompanhou o fim do "
               "boot (o poll da UI mostraria o passo errado)");
    EXPECT_MSG(boottrace::g_ready.load(),
               "estabilidade1228: o átomico ready não acompanhou o fim do "
               "boot");
    EXPECT_MSG(boottrace::g_fail.load() == boottrace::kFailNone,
               "estabilidade1228: o átomico fail sujou num boot limpo");

    // a FALHA: o marcador FALHOU com o motivo + o átomico fail da tabela
    boottrace::setReady(false);
    boottrace::setStep(boottrace::kStep4);
    boottrace::mark(4, "renderer (shaders/materiais)", false,
                    "sem shaders não há frame");
    std::string trace2;
    EXPECT(readTextFile("test-estab1228b-logs/boot-trace.txt", trace2));
    EXPECT_MSG(trace2.find("BOOT 4/6 renderer (shaders/materiais) FALHOU "
                           "(sem shaders não há frame)") !=
                   std::string::npos,
               "estabilidade1228: o marcador FALHOU com o motivo não vai no "
               "traço (o dono não lê PORQUÊ o boot morreu)");
    EXPECT_MSG(boottrace::g_fail.load() == boottrace::kFailRenderer,
               "estabilidade1228: o átomico fail não apontou o renderer (o "
               "motivo curto do cabeçalho da UI lê ESTA tabela)");

    boottrace::resetForTest();
    vv::elog::shutdown();
}

// ---------------------------------------------------------------------------
// PIN 3 — O ESTACIONAMENTO é o INTERRUPTOR: os flags constexpr do
// core/Parked.h (true = as 3 camadas fora do boot/menu/catálogo) + a frase
// honesta que a Consola mostra no 1.º draw de um TIC antigo
// ---------------------------------------------------------------------------
TEST(estabilidade1228_as_camadas_estacionadas) {
    EXPECT_MSG(parked::kAgua && parked::kVegetacao && parked::kCorda,
               "estabilidade1228: um flag de estacionamento desligou (a "
               "1.2.28 mantém as TRÊS camadas fora do boot — a reativação é "
               "uma versão futura COM o dono, não um descuido)");
    EXPECT_MSG(std::strstr(parked::kMotivo, "componente estacionado") !=
                   nullptr,
               "estabilidade1228: o motivo não diz «componente estacionado» "
               "(a Consola do dono procura ESTA frase no 1.º draw de um TIC "
               "antigo)");
    EXPECT_MSG(std::strstr(parked::kMotivo, "1.2.28") != nullptr,
               "estabilidade1228: o motivo não cita a versão (o dono precisa "
               "de saber QUE hotfix estacionou o componente)");
}
