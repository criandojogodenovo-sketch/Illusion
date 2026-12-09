// platform/BootTrace.cpp — 1.2.28 (HOTFIX DO BOOT · R-086): o traço
// passivo do arranque em FICHEIRO (boot-trace.txt — fwrite+fflush).
//
// Um ÚNICO escritor (a thread da engine: android_main/onAppCmd) — sem
// mutex por construção. O ficheiro vive no diretório de logs do elog
// (o mesmo do engine.log: /storage/emulated/0/Android/data/vv.goni/
// files/logs no device; o tmp do harness nos pins). O fflush a CADA
// linha garante que um travamento/crash a meio do passo seguinte NÃO
// esconde o último marcador — o ficheiro diz a verdade até à última
// linha escrita.
#include "platform/BootTrace.h"

#include "platform/EngineLog.h"

#include <ctime>

namespace vv {
namespace boottrace {

namespace {

// o ficheiro aberto (begin() abre; o processo inteiro escreve nele).
// NUNCA se fecha no device — o fflush por linha basta e o SO fecha no
// exit; o resetForTest() do harness fecha (os pins recomeçam o mundo).
std::FILE* g_trace = nullptr;

double nowSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) +
           static_cast<double>(ts.tv_nsec) * 1e-9;
}

double g_t0 = 0.0;   // o início da sessão (os +s relativos do traço)

} // namespace

// o molde da casa: os pins recomeçam o mundo — os átomicos a zero E o
// ficheiro do traço FECHADO (o begin() seguinte nasce noutro diretório
// de teste limpo; no device o begin() é 1× por processo e isto NUNCA
// corre)
void resetForTest() {
    if (g_trace) {
        std::fclose(g_trace);
        g_trace = nullptr;
    }
    g_step.store(kStepPre, std::memory_order_relaxed);
    g_fail.store(kFailNone, std::memory_order_relaxed);
    g_retries.store(0, std::memory_order_relaxed);
    g_frames.store(0, std::memory_order_relaxed);
    g_ready.store(false, std::memory_order_relaxed);
    g_pollBoot.store(false, std::memory_order_relaxed);
}

void begin(const char* versionLabel) {
    if (g_trace) {
        return;   // já aberto (o android_main é 1× por processo)
    }
    const char* dir = elog::dir();
    if (!dir || !dir[0]) {
        return;   // sem diretório de logs (harness) — só os átomicos
    }
    char path[512];
    std::snprintf(path, sizeof(path), "%s/boot-trace.txt", dir);
    g_trace = std::fopen(path, "w");
    if (!g_trace) {
        return;   // passivo: a falha de abrir NUNCA toca no boot
    }
    g_t0 = nowSec();
    std::fprintf(g_trace,
                 "boot-trace 1.2.28 (passivo — fwrite+fflush por passo)\n"
                 "versão: %s\n",
                 versionLabel ? versionLabel : "?");
    std::fflush(g_trace);
}

void mark(int n, const char* nome, bool ok, const char* motivo) {
    // os átomicos SEMPRE (o poll da UI lê o passo/fail — o ficheiro é
    // o bónus de device)
    if (ok) {
        if (n >= kStepPre && n <= kStep6) {
            g_step.store(n, std::memory_order_relaxed);
        }
    } else if (n == 1) {
        g_fail.store(kFailEgl, std::memory_order_relaxed);
    } else if (n == 4) {
        g_fail.store(kFailRenderer, std::memory_order_relaxed);
    }
    if (!g_trace) {
        return;   // sem ficheiro — os átomicos acima já contam a história
    }
    const double rel = nowSec() - g_t0;
    if (ok) {
        std::fprintf(g_trace, "[+%7.3fs] BOOT %d/6 %s OK\n", rel, n,
                     nome ? nome : "?");
    } else {
        std::fprintf(g_trace, "[+%7.3fs] BOOT %d/6 %s FALHOU (%s)\n", rel, n,
                     nome ? nome : "?",
                     (motivo && motivo[0]) ? motivo
                                           : "motivo no engine.log acima");
    }
    std::fflush(g_trace);
}

} // namespace boottrace
} // namespace vv
