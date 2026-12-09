#pragma once
// platform/BootTrace.h — 1.2.28 (HOTFIX DO BOOT · R-086): O DIAGNÓSTICO
// PASSIVO DO ARRANQUE.
//
// A REGRA DO DONO (o hotfix 1.2.28): o caminho crítico do boot volta
// ao nível da 1.2.25 — NADA que possa bloquear entra no arranque. O
// que a 1.2.26/1.2.27 acrescentou (a sonda glcaps, o watchdog com
// reinício sintético TERM+INIT, o anel EngineLoopDiag com mutex, o
// publishBootNow/publishBootState a tomar o MUTEX DA BRIDGE na thread
// da engine) SAIU. Fica SÓ diagnóstico passivo:
//
//   1. O ESTADO em ATÓMICOS (step/fail/retries/frames/ready): a
//      engine escreve com stores relaxados (zero alocação, zero lock,
//      zero syscall); a thread do POLL da bridge lê (o snapshot mínimo
//      do boot nasce NO POLL — bridge::snapshotCopy — nunca na thread
//      da engine). A UI mantém o boot visível (o campo "boot" do
//      snapshot, o formato de sempre) SEM um único mutex partilhado.
//
//   2. O FICHEIRO boot-trace.txt (o «fwrite+flush» do dono): UMA
//      linha fina por passo do arranque, aberto no android_main e
//      escrito com fwrite+fflush a CADA marcador (o file descriptor
//      vive aberto — o flush garante que o ficheiro diz a VERDADE
//      mesmo que o processo morra a meio do passo seguinte). SÓ a
//      thread da engine escreve (um escritor — sem mutex por
//      construção). Sem diretório de logs (o harness) as linhas
//      silenciosamente não vão a ficheiro — os ATÓMICOS seguem vivos.
//
// GL-free / Android-free (C++17 puro): os pins do harness aferram o
// traço e o estado SEM device (o molde do DrawDiag).
#include "core/Types.h"

#include <atomic>
#include <cstdio>
#include <cstring>

namespace vv {
namespace boottrace {

// o passo corrente do arranque (o índice da tabela kSteps — o header
// da UI mostra a string; -1 = o processo ainda não começou o boot)
enum Step : int {
    kStepPre     = 0,   // android_main arrancou (ainda sem janela)
    kStep1       = 1,   // contentRect (EGL init)
    kStep2       = 2,   // storage (projeto)
    kStep3       = 3,   // fontes
    kStep4       = 4,   // renderer (shaders/materiais)
    kStep5       = 5,   // sistemas (physics/tickgroups)
    kStep6       = 6,   // cena
    kStepReady   = 7,   // g_ready — o arranque acabou
};

// o passo que FALHOU (fatal — o boot morreu aí; -1 = sem falha).
// O motivo COMPLETO vive no engine.log (os marcadores BOOT n/N) e no
// boot-trace.txt — a UI mostra a linha curta.
enum Fail : int {
    kFailNone    = -1,
    kFailEgl     = 0,   // o eglInitialize do passo 1
    kFailRenderer = 1,  // o passo 4 (a única camada fatal)
};

inline const char* stepName(int s) {
    switch (s) {
        case kStepPre: return "a arrancar";
        case kStep1: return "1/6 contentRect (EGL init)";
        case kStep2: return "2/6 storage (projeto)";
        case kStep3: return "3/6 fontes";
        case kStep4: return "4/6 renderer (shaders/materiais)";
        case kStep5: return "5/6 sistemas (physics/tickgroups)";
        case kStep6: return "6/6 cena";
        case kStepReady: return "pronto";
        default: return "?";
    }
}

inline const char* failName(int f) {
    switch (f) {
        case kFailEgl: return "1/6 contentRect: o EGL não inicializou "
                              "(eglInitialize falhou)";
        case kFailRenderer: return "4/6 renderer: os shaders/materiais "
                                   "não inicializaram";
        default: return "";
    }
}

// ---- o estado (ATÓMICOS — um escritor casual na engine, um leitor
// casual no poll; SEM mutex por construção) --------------------------------
inline std::atomic<int>       g_step{kStepPre};
inline std::atomic<int>       g_fail{kFailNone};
inline std::atomic<u32>       g_retries{0};    // (informativo — 1.2.28 sem watchdog)
inline std::atomic<u64>       g_frames{0};     // o contador de frames do loop
inline std::atomic<bool>      g_ready{false};
// ARMADO no install da bridge, DESARMADO no 1.º snapshot COMPLETO
// publicado — enquanto armado, o POLL constrói o snapshot mínimo do boot
inline std::atomic<bool>      g_pollBoot{false};

// o boot está PENDENTE de publicação completa (o poll constrói o
// mínimo)? — leitura do poll: TRUE do install da bridge até ao 1.º
// snapshot COMPLETO publicado (o arranque a meio OU completo-mas-por-
// publicar — a janela máxima é o throttle de 100 ms do frameTick; um
// boot FALHADO fica pendente PARA SEMPRE e a Consola do dono actualiza
// ao vivo pelo tail)
inline bool bootPending() {
    return g_pollBoot.load(std::memory_order_relaxed);
}
// a bridge liga/desliga o poll do boot (install / 1.º publish completo)
inline void setPollBoot(bool on) {
    g_pollBoot.store(on, std::memory_order_relaxed);
}
// a engine conta UM frame desenhado (o tick visível — chamado no fim
// de TODOS os exits do frame(); relaxed, zero lock)
inline void countFrame() {
    g_frames.fetch_add(1, std::memory_order_relaxed);
}
// o frame counter para o fingerprint do stall detector (o Kotlin lê
// pelo snapshot — o poll copia daqui)
inline u64 frames() {
    return g_frames.load(std::memory_order_relaxed);
}

// resetForTest(): os pins recomeçam o mundo (o molde da casa) — a
// implementação vive no BootTrace.cpp (tem de FECHAR o ficheiro do
// traço: o begin() é 1× por processo no device, os testes precisam de
// recomeçar com diretório limpo)
void resetForTest();

// begin(const char*): abre (trunca) o boot-trace.txt no diretório de
// logs do elog e escreve o cabeçalho da sessão. Sem diretório (harness
// sem elog::init) o ficheiro fica morto e os marcadores seguem só nos
// átomicos + engine.log. Chamar UMA vez por processo (android_main);
// o harness chama resetForTest() antes de cada begin().
void begin(const char* versionLabel);

// mark(): o marcador FINO entre cada passo — actualiza os átomicos
// (step/fail) e escreve a linha no boot-trace.txt com fwrite+fflush.
// n segue a numeração BOOT n/N do engine.log (0 = o preâmbulo do
// android_main); ok=false com motivo escreve a linha FALHOU.
void mark(int n, const char* nome, bool ok, const char* motivo = "");

// setStep()/setFail(): as transições sem marcador de ficheiro (o fim
// do boot — g_ready — usa setStep(kStepReady))
inline void setStep(int s) {
    g_step.store(s, std::memory_order_relaxed);
}
inline void setFail(int f) {
    g_fail.store(f, std::memory_order_relaxed);
}
inline void setReady(bool r) {
    g_ready.store(r, std::memory_order_relaxed);
    if (r) {
        g_step.store(kStepReady, std::memory_order_relaxed);
    }
}

} // namespace boottrace
} // namespace vv
