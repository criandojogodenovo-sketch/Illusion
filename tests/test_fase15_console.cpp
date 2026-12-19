// tests/test_fase15_console.cpp — ILLUSION FASE 15 (a auditoria independente
// do redesign UX/UI): O CONTRATO DA CONSOLA que a UI Compose lê.
//
// O que se aferra AQUI (cada caso é um contrato DE BEHAVIOR — o elog REAL
// escreve ficheiros de verdade e o readTail lê-os de verdade):
//
//   · o PREFIXO do engine.log: "MM-DD HH:MM:SS.mmm I/GONI: …" — o nível
//     vive COLADO À TAG "/GONI" (não num índice fixo). A ConsoleLine.kt
//     da 1.ª versão do redesign lia raw[10]/raw[11] — índices que NUNCA
//     casaram com o prefixo real (o nível saía sempre '?': os chips I/W/E
//     e as «últimas E/W» do Debugger não apanhavam NENHUMA linha). O pin
//     aferra a TAG para o parse da UI ficar colado à fonte real;
//   · o CONTADOR GLOBAL consoleLines: monótono, conta CADA linha escrita
//     (é o `lines` do snapshot — a base da aritmética da limpeza);
//   · o TAIL: as ÚLTIMAS N linhas EM ORDEM CRONOLÓGICA, janela deslizante
//     — o índice global da linha i do tail é lineCount - size + i (a
//     MESMA aritmética `base` do ConsolePanel.kt);
//   · A FRONTEIRA DA LIMPEZA: com C linhas e clearAfter = C, a PRIMEIRA
//     linha nova tem índice global EXACTAMENTE C — o filtro >= mostra-a,
//     o filtro > (a 1.ª versão) ESCONDE-A. O caso replica a aritmética
//     da UI nas DUAS variantes e prova a diferença no comportamento;
//   · a BRIDGE publica console.lines == lineCount() e o tail == readTail
//     (a FONTE que o EditorClient.kt decodifica).
#include <dirent.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "FakeStorage.h"
#include "TestFramework.h"
#include "core/Json.h"
#include "core/Scene.h"
#include "editor-bridge/EditorBridge.h"
#include "platform/EngineLog.h"

using namespace vv;

namespace {

// o diretório de logs ISOLADO por caso (o padrão do test_wiring011)
const char* kLogs = "test-fase15-logs";

void rmrfLogs() {
    DIR* d = ::opendir(kLogs);
    if (!d) {
        return;
    }
    while (dirent* e = ::readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..") {
            ::remove((std::string(kLogs) + "/" + n).c_str());
        }
    }
    ::closedir(d);
}

// o token ÚNICO de um marcador "MKX <n>" numa linha do tail (0 = ausente)
long markerOf(const std::string& line, const char* tag) {
    const size_t p = line.find(tag);
    if (p == std::string::npos) {
        return 0;
    }
    return std::atol(line.c_str() + p + std::strlen(tag));
}

// A ARITMÉTICA DA UI (a MESMA do ConsolePanel.kt — replicada nas DUAS
// variantes para o caso da fronteira): conta as linhas do tail visíveis
// após uma limpeza em clearAfter (índices globais g = base + i)
int visibleAfterClear(const std::vector<std::string>& tail,
                      unsigned long long consoleLines,
                      long long clearAfter, bool oldGreaterRule) {
    const long long base =
        static_cast<long long>(consoleLines) -
        static_cast<long long>(tail.size());
    int shown = 0;
    for (size_t i = 0; i < tail.size(); ++i) {
        const long long g = base + static_cast<long long>(i);
        const bool show =
            oldGreaterRule ? (g > clearAfter) : (g >= clearAfter);
        if (show) {
            ++shown;
        }
    }
    return shown;
}

} // namespace

// o prefixo do engine.log: o nível COLADO À TAG (o parse da UI por "X/GONI")
TEST(fase15_elog_prefixo_nivel_na_tag) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    elog::info("f15a a linha de info");
    elog::warn("f15a a linha de warn");
    elog::error("f15a a linha de error");
    std::vector<std::string> tail;
    EXPECT(elog::readTail(tail, 200) == 3);
    EXPECT(tail.size() == 3);
    // a TAG " I/GONI" / " W/GONI" / " E/GONI" existe na linha do nível
    EXPECT(tail[0].find(" I/GONI") != std::string::npos);
    EXPECT(tail[1].find(" W/GONI") != std::string::npos);
    EXPECT(tail[2].find(" E/GONI") != std::string::npos);
    // e o índice FIXO 10/11 da 1.ª versão NÃO casa (raw[11] é ':' do tempo)
    EXPECT(tail[0][11] != '/');
    EXPECT(tail[0].size() > 11);
}

// o contador global: monótono — conta CADA linha escrita
TEST(fase15_contador_global_monotonico) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    const unsigned long long antes = elog::lineCount();
    const int k = 7;
    for (int i = 0; i < k; ++i) {
        elog::info("f15b contador %d", i);
    }
    EXPECT(elog::lineCount() == antes + k);
}

// o tail: a janela deslizante das ÚLTIMAS linhas em ordem cronológica —
// o índice global da linha i do tail é lineCount - size + i (o `base` da UI)
TEST(fase15_tail_janela_deslizante) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    const unsigned long long antes = elog::lineCount();
    const int total = 250;   // > 200: o tail recorta à janela
    for (int i = 1; i <= total; ++i) {
        elog::info("f15c MKC %d", i);
    }
    const unsigned long long count = elog::lineCount();
    EXPECT(count == antes + total);
    std::vector<std::string> tail;
    EXPECT(elog::readTail(tail, 200) == 200);
    EXPECT(tail.size() == 200);
    // cronológico: a 1.ª do tail é a linha (total-200+1)=51; a última é a 250
    EXPECT(markerOf(tail[0], "MKC ") == total - 200 + 1);
    EXPECT(markerOf(tail[199], "MKC ") == total);
    // a MESMA aritmética `base` da UI: g(tail[0]) = count - 200 == antes+50
    const long long base =
        static_cast<long long>(count) - static_cast<long long>(tail.size());
    EXPECT(markerOf(tail[0], "MKC ") == base + 1 - static_cast<long long>(antes));
}

// A FRONTEIRA DA LIMPEZA DA VISTA (§3.6 da auditoria): com C linhas e
// clearAfter = C, a 1.ª linha NOVA tem índice global EXACTAMENTE C — o
// filtro >= MOSTRA-A; o filtro > (a 1.ª versão) ESCONDE-A
TEST(fase15_fronteira_da_limpeza_da_vista) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    // 1. cinco linhas (com marcadores únicos por linha)
    for (int i = 1; i <= 5; ++i) {
        elog::info("f15d MKD %d", i);
    }
    const unsigned long long c = elog::lineCount();
    // 2. «limpar vista» na UI: clearAfter = consoleLines == C
    const long long clearAfter = static_cast<long long>(c);
    std::vector<std::string> tail;
    EXPECT(elog::readTail(tail, 200) == 5);
    // NADA visível com QUALQUER regra (as 5 actuais têm índices < C)
    EXPECT(visibleAfterClear(tail, c, clearAfter, true) == 0);
    EXPECT(visibleAfterClear(tail, c, clearAfter, false) == 0);
    // 3. UMA linha nova chega — a 1.ª depois da limpeza
    elog::info("f15d MKNOVA 1");
    const unsigned long long depois = elog::lineCount();
    EXPECT(depois == c + 1);
    tail.clear();
    EXPECT(elog::readTail(tail, 200) == 6);
    // a linha NOVA é a ÚLTIMA do tail e o seu índice global É EXACTAMENTE C
    EXPECT(tail.back().find("MKNOVA 1") != std::string::npos);
    const long long base =
        static_cast<long long>(depois) -
        static_cast<long long>(tail.size());
    const long long gNova = base + static_cast<long long>(tail.size() - 1);
    EXPECT(gNova == clearAfter);   // o cerne da fronteira
    // o comportamento das DUAS regras da UI sobre o tail REAL:
    EXPECT(visibleAfterClear(tail, depois, clearAfter, false) == 1);  // >=: a nova ENTRA
    EXPECT(visibleAfterClear(tail, depois, clearAfter, true) == 0);   // >: a nova FICA ESCONDIDA
    // 4. a segunda linha nova: agora AMBAS mostram (a diferença é SEMPRE
    //    a 1.ª — o bug da 1.ª versão perdia exactamente essa)
    elog::info("f15d MKNOVA 2");
    const unsigned long long depois2 = elog::lineCount();
    tail.clear();
    EXPECT(elog::readTail(tail, 200) == 7);
    EXPECT(visibleAfterClear(tail, depois2, clearAfter, false) == 2);
    EXPECT(visibleAfterClear(tail, depois2, clearAfter, true) == 1);
}

// limpar com a CONSOLA VAZIA (o caso-limite da auditoria §3.6): clearAfter
// em 0 — a 1.ª linha nova (índice global 0) entra pelo >= e morre pelo >
TEST(fase15_limpeza_consola_vazia) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    // A CONSOLA VAZIA deste diretório: zero linhas NOVAS deste caso (as
    // anteriores pertencem a OUTRO diretório — o contador global segue,
    // mas o tail DESTE ficheiro está vazio: o «limpar» da UI corta no
    // consoleLines do snapshot — o cenário reproduz-se no índice global)
    const unsigned long long c = elog::lineCount();   // o valor que a UI veria
    const long long clearAfter = static_cast<long long>(c);
    elog::info("f15e MKVAZIA 1");
    const unsigned long long depois = elog::lineCount();
    std::vector<std::string> tail;
    EXPECT(elog::readTail(tail, 200) == 1);
    EXPECT(tail[0].find("MKVAZIA 1") != std::string::npos);
    const long long base =
        static_cast<long long>(depois) - static_cast<long long>(tail.size());
    EXPECT(base + 0 == clearAfter);   // a 1.ª nova nasce EXACTAMENTE no corte
    EXPECT(visibleAfterClear(tail, depois, clearAfter, false) == 1);  // >=: visível
    EXPECT(visibleAfterClear(tail, depois, clearAfter, true) == 0);   // >: perdida
}

// a bridge publica console.lines == lineCount e o tail == readTail (a FONTE
// que o EditorClient.kt decodifica — o `consoleLines` da limpeza vem DAQUI)
TEST(fase15_bridge_console_snapshot) {
    rmrfLogs();
    EXPECT(elog::init(kLogs, 256 * 1024, 2));
    bridge::shutdown();
    bridge::Host h;   // o console é INDEPENDENTE do Host (elog directo)
    bridge::install(h);
    for (int i = 1; i <= 3; ++i) {
        elog::info("f15f MKF %d", i);
    }
    elog::error("f15f MKF erro");
    bridge::frameTick(0.016f);
    const std::string s = bridge::snapshotCopy();
    EXPECT(!s.empty());
    Json j;
    EXPECT(Json::parse(s.c_str(), s.size(), j));
    EXPECT(j.type == Json::Type::Object);
    // o membro console: lines == lineCount, o tail == readTail
    const unsigned long long want = elog::lineCount();
    bool found = false;
    for (const auto& m : j.members) {
        if (m.first == "console") {
            found = true;
            const Json& con = m.second;
            for (const auto& cm : con.members) {
                if (cm.first == "lines") {
                    EXPECT(static_cast<unsigned long long>(cm.second.number)
                           == want);
                }
                if (cm.first == "errors") {
                    EXPECT(static_cast<unsigned long long>(cm.second.number)
                           == elog::errCount());
                }
                if (cm.first == "tail") {
                    EXPECT(cm.second.type == Json::Type::Array);
                    std::vector<std::string> tail;
                    elog::readTail(tail, 200);
                    EXPECT(static_cast<size_t>(cm.second.items.size())
                           == tail.size());
                    // a ÚLTIMA linha do array == a última do ficheiro (a
                    // mais recente; a ordem é cronológica)
                    EXPECT(!cm.second.items.empty());
                    EXPECT(cm.second.items.back().string.find("erro")
                           != std::string::npos);
                }
            }
        }
    }
    EXPECT(found);
    bridge::shutdown();
}
