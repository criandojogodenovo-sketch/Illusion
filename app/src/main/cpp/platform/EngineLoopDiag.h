#pragma once
// platform/EngineLoopDiag.h — 1.2.26 (Bloco 1): A MEMÓRIA DO LOOP DA ENGINE.
//
// O PROBLEMA (o dump 1.2.25/188 do dono): o travamento com a UI Compose
// viva mostrava `goni-engine` em do_epoll_wait e os ÚLTIMOS COMANDOS da
// bridge — mas NÃO dizia o estado do LOOP (pronto? sem janela? boot
// falhado em que passo?) nem os últimos EVENTOS DO MOTOR (lifecycle,
// boot, recuperações, watchdog). O dono não via a CAUSA; o diagnóstico
// era mudo na parte que importava.
//
// O CONTRATO: um ANEL dos últimos 20 eventos (kMaxEvents) + o RETRATO do
// estado do loop, MUTEX-guarded — a engine escreve (a thread do loop:
// lifecycle, passos do boot, recuperação de contexto, o watchdog, o modo
// de render) e a SONDA da bridge lê (a thread do dump do detector —
// PerfMonitor). O probe() cola o bloco no dump: a linha «loop:» diz
// PRONTO/SEM-JANELA/BOOT-FALHADO (+ o passo e as retries) e a lista dos
// eventos conta a história recente em segundos desde o boot.
//
// A DISTINÇÃO que o detector pediu: «pausado de propósito» (a janela
// morreu no lifecycle do Android — TERM sem INIT, o app em fundo) NÃO é
// «bloqueado» (boot falhado com a janela VIVA, ou ready=1 com o tick
// parado — o swap preso). A linha «loop:» carrega os números que os
// separam: ready · boot= · inits/terms · retries · frames.
//
// GL-free / Android-free (C++17 puro): os pins afervel o anel, o teto e
// o formato SEM device (o mesmo molde do DrawDiag).
#include <cstdio>
#include <cstring>
#include <mutex>
#include "core/Types.h"

namespace vv {
namespace loopdiag {

constexpr u32 kMaxEvents = 20;   // os ÚLTIMOS 20 (o pedido do dono)

struct Event {
    double t = 0.0;          // segundos absolutos (nowSeconds da casa)
    char what[56] = {0};     // curto e humano («INIT_WINDOW», «boot 4/6
                             // renderer FALHOU», «watchdog retry #2»)
};

// o RETRATO do loop (a engine escreve nas mudanças + 1×/frame para os
// contadores; a sonda lê sob o MESMO mutex — nunca meio-escrito)
struct State {
    bool ready = false;        // g_ready
    bool playMode = false;     // em Play (o «pausado de propósito» do jogo)
    bool paused = false;
    u32 inits = 0;             // g_windowInits
    u32 terms = 0;             // g_windowTerms
    u32 recoveries = 0;        // g_contextRecreations
    u32 retries = 0;           // as retries do watchdog do boot
    u64 frames = 0;            // g_framesDrawn (o tick visível do loop)
    int renderMode = 100;      // o modo de render ACTIVO (100 = directo)
    char bootFail[48] = {0};   // o passo que FALHOU (vazio = boot limpo)
    double bootFailAt = 0.0;   // quando falhou (o watchdog espera 0.5 s)
};

inline std::mutex g_mtx;
inline Event g_events[kMaxEvents] = {};
inline u32 g_eventHead = 0;     // a próxima vaga (o anel roda)
inline u32 g_eventCount = 0;    // o TOTAL histórico (o anel mostra ≤20)
inline State g_state = {};
inline double g_t0 = 0.0;       // o boot do processo (os eventos saem em +s)

inline void setT0(double t) {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_t0 = t;
}

// regista um evento (trunca a 55 chars — o que interessa cabe)
inline void push(double t, const char* what) {
    std::lock_guard<std::mutex> lk(g_mtx);
    Event& e = g_events[g_eventHead];
    e.t = t;
    std::snprintf(e.what, sizeof(e.what), "%s", what ? what : "?");
    g_eventHead = (g_eventHead + 1) % kMaxEvents;
    ++g_eventCount;
}

// muta o estado sob lock (a engine passa um lambda pequeno)
template <typename F>
inline void update(F&& fn) {
    std::lock_guard<std::mutex> lk(g_mtx);
    fn(g_state);
}

// O BLOCO do dump: a linha «loop: …» + a lista dos últimos eventos (os
// mais recentes NO FIM — a cronologia lê-se de cima para baixo).
// Devolve o número de BYTES escrito (o truncamento é honesto).
inline size_t format(char* buf, size_t cap) {
    std::lock_guard<std::mutex> lk(g_mtx);
    const State& s = g_state;
    size_t n = static_cast<size_t>(
        std::snprintf(buf, cap,
                      "loop: ready=%d frames=%llu renderMode=%d play=%d "
                      "pausa=%d inits=%u terms=%u recuperacoes=%u "
                      "watchdog_retries=%u boot=%s",
                      s.ready ? 1 : 0,
                      static_cast<unsigned long long>(s.frames),
                      s.renderMode, s.playMode ? 1 : 0, s.paused ? 1 : 0,
                      s.inits, s.terms, s.recoveries, s.retries,
                      s.bootFail[0] ? s.bootFail : "ok"));
    if (n >= cap) {
        return cap;
    }
    const u32 total = g_eventCount < kMaxEvents ? g_eventCount : kMaxEvents;
    n += static_cast<size_t>(
        std::snprintf(buf + n, cap - n,
                      "\neventos_da_engine(ultimos %u de %u):",
                      static_cast<unsigned>(total),
                      static_cast<unsigned>(g_eventCount)));
    if (n >= cap) {
        return cap;
    }
    // o anel: o MAIS ANTIGO dos guardados está na cabeça quando deu a
    // volta — percorre cronologicamente a partir dela
    const u32 start =
        g_eventCount < kMaxEvents ? 0u : g_eventHead;
    for (u32 i = 0; i < total; ++i) {
        const Event& e = g_events[(start + i) % kMaxEvents];
        const double rel = g_t0 > 0.0 ? e.t - g_t0 : e.t;
        const int w = static_cast<int>(
            std::snprintf(buf + n, cap - n, "\n  +%7.2fs %s", rel,
                          e.what));
        if (w < 0 || static_cast<size_t>(w) >= cap - n) {
            buf[cap - 1] = 0;
            return cap;
        }
        n += static_cast<size_t>(w);
    }
    return n;
}

// os pins recomeçam o mundo
inline void resetForTest() {
    std::lock_guard<std::mutex> lk(g_mtx);
    g_eventHead = 0;
    g_eventCount = 0;
    g_state = {};
    g_t0 = 0.0;
    for (u32 i = 0; i < kMaxEvents; ++i) {
        g_events[i] = {};
    }
}

} // namespace loopdiag
} // namespace vv
