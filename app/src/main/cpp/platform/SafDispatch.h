#pragma once
// platform/SafDispatch.h — 1.2.10 (FASE 3.1): o I/O content:// FORA do tick.
//
// O PROBLEMA (o dono, 1.2.10): a thread `goni-engine` bloqueava em
// VvActivity.bridgeOpenFd:898 → ContentResolver.openFileDescriptor (binder
// >1 s, held=false) — TODO o I/O SAF do projeto corria SÍNCRONO na thread
// do tick (boot, fs da bridge, thumbs, refreshCatalog, streaming por
// blocos, saves de cena/layout/autosave). Um provider lento (cloud, FUSE
// exótico, cartão SD a dormir) CONGELAVA o motor SEM erro, SEM prazo e
// SEM rastro — o frame deixava de existir enquanto o binder dormia.
//
// A CURA (o desenho pedido pelo dono):
//   • THREAD DE TRABALHO — TODAS as chamadas SafIo (rootDoc/openFd/list/
//     create/remove/resolveChild) executam num ÚNICO worker dedicado
//     ("goni-io" no attach JNI); quem chama (o tick, os jobs de import,
//     os thumbs) só submete e esperan limitado;
//   • TIMEOUT ~3 s — a espera do chamador nunca passa de timeoutMs (o
//     default da casa, kSafIoTimeoutMs=3000); esgotado: erro CLARO que
//     diz o op, o URI e o prazo;
//   • RESULTADO POR FILA — cada pedido tem id; o resultado final (ok,
//     erro ou timeout) chega pela fila interna; o resultado TARDIO do
//     worker é DESCARTADO honestamente (fd fechado, linha no log) — nunca
//     chega a meio a um chamador que já desistiu;
//   • DISJUNTOR — depois de UM timeout o circuito ABRE por cooldownMs:
//     os ops seguintes FALHAM RÁPIDOS («provider degradado») em vez de
//     pagarem 3 s cada (8 blocos × 3 s = o congelamento de novo); passado
//     o cooldown o próximo op é a sonda (half-open) — o provider lento
//     continua lento? volta a abrir o circuito;
//   • INSTRUMENTAÇÃO — cada op é MEDIDO (steady_clock); >100 ms = alerta
//     `saf-io: LENTO` no engine.log + contadores (calls/slow/timeouts/
//     pior) para o probe do detector de travamento.
//
// GL-free / Android-free (C++17 puro): o CI afere as políticas (gate
// safGatePlan), o timeout real contra um provider simulado de 5 s e o
// descarte do resultado tardio — sem device. O JniSafIo (device) é o
// alvo; nos testes o alvo é o FakeSafIo (com o knob slowOpenFdMs).
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "platform/SafIo.h"

namespace vv::storage {

// o callback do nascimento do worker (o StorageBridge fixa o nome do
// attach JNI a "goni-io"; nos testes é null)
using SafThreadStart = std::function<void()>;

// ---- as POLÍTICAS (constantes da casa — aferváveis sem threads) ------------

// o prazo do dono: ~3 s de espera no MÁXIMO por op SAF
constexpr int kSafIoTimeoutMs = 3000;
// o disjuntor: um timeout abre o circuito por este tempo (falha rápida)
constexpr int kSafIoCooldownMs = 5000;
// o alerta de lentidão: op acima disto = `saf-io: LENTO` no log
constexpr int kSafIoSlowAlertMs = 100;

enum class SafGate { Run, FailFastCooldown, NotStarted };

// a decisão PURA do portão: corre o op, falha rápido (circuito aberto)
// ou recusa (dispatch não arrancado)? — a tabela que o CI afere
inline SafGate safGatePlan(bool started, bool breakerOpen) {
    if (!started) return SafGate::NotStarted;
    if (breakerOpen) return SafGate::FailFastCooldown;
    return SafGate::Run;
}

inline const char* safGateLabel(SafGate g) {
    switch (g) {
        case SafGate::Run:              return "corre";
        case SafGate::FailFastCooldown: return "falha rápida (circuito aberto)";
        default:                        return "não arrancado";
    }
}

// ---- o pedido --------------------------------------------------------------

struct SafOp {
    enum class Kind { RootDoc, OpenFd, List, Create, Remove, ResolveChild };
    Kind kind = Kind::OpenFd;
    std::string a;   // treeUri | docUri | dirDocUri (conforme o kind)
    std::string b;   // mode (OpenFd) | mime (Create) | name (ResolveChild)
    std::string c;   // displayName (Create)

    const char* label() const {
        switch (kind) {
            case Kind::RootDoc:      return "rootDoc";
            case Kind::OpenFd:       return "openFd";
            case Kind::List:         return "list";
            case Kind::Create:       return "create";
            case Kind::Remove:       return "remove";
            case Kind::ResolveChild: return "resolveChild";
        }
        return "?";
    }
};

struct SafOpResult {
    bool ok = false;
    bool timedOut = false;   // a ESPERA esgotou (o tardio é descartado)
    std::string err;
    // os out-params do SafIo (o que cada kind preenche)
    int fd = -1;                 // OpenFd
    std::string outUri;          // RootDoc | Create | ResolveChild(found)
    bool found = false;          // ResolveChild
    std::vector<SafEntry> entries;   // List
    double ms = 0.0;            // a duração MEDIDA no worker (0 nos atalhos)
};

// contadores da instrumentação (o probe do freeze lê isto)
struct SafIoStats {
    std::uint64_t calls = 0;         // ops submetidos ao worker
    std::uint64_t slow = 0;          // ops acima de kSafIoSlowAlertMs
    std::uint64_t timeouts = 0;      // esperas esgotadas
    std::uint64_t lateDiscarded = 0; // resultados tardios descartados
    std::uint64_t failFast = 0;      // recusados pelo disjuntor
    double worstMs = 0.0;
};

// ---- o dispatch -------------------------------------------------------------

class SafDispatch {
public:
    // (o tipo do callback vive no namespace — SafThreadStart)
    SafDispatch() = default;
    ~SafDispatch();   // join honesto: stop + notify + join (nunca detach)
    SafDispatch(const SafDispatch&) = delete;
    SafDispatch& operator=(const SafDispatch&) = delete;

    void start(SafIo* target, int timeoutMs = kSafIoTimeoutMs,
               int cooldownMs = kSafIoCooldownMs,
               SafThreadStart onThreadStart = nullptr);
    bool started() const { return worker_.joinable() && running_.load(); }
    void shutdown();   // idempotente (o fim do android_main e o destrutor)

    // O CAMINHO DO TICK: submete e espera LIMITADA — nunca bloqueia além
    // de timeoutMs (+ épsilon de escalonamento). Esgotado: false +
    // out.timedOut + err claro; o resultado tardio é descartado pelo
    // worker (fd incluso).
    bool run(const SafOp& op, SafOpResult& out);

    // RESULTADO POR FILA: submete sem esperar; poll devolve true quando o
    // destino do pedido é FINAL (ok/erro/timeout) e preenche out. Não
    // bloqueia — é o molde para quem quer perguntar de frame a frame.
    std::uint64_t submit(const SafOp& op);
    bool poll(std::uint64_t id, SafOpResult& out);

    // cópia consistente (o probe do freeze lê doutra thread)
    SafIoStats stats() const;

private:
    struct Request {
        std::uint64_t id = 0;
        SafOp op;
        SafOpResult result;
        // Queued → Running → Done | Abandoned | FailedFast
        enum class State { Queued, Running, Done, Abandoned, FailedFast };
        State state = State::Queued;
    };

    void workerLoop();
    bool gateLocked(Request& r, std::string& err);   // decisão do portão
    void execute(Request& r);                        // fora do mutex
    void finishLocked(Request& r, bool abandoned);

    mutable std::mutex mu_;
    std::condition_variable cvSubmit_;   // acorda o worker
    std::condition_variable cvDone_;     // acorda quem espera
    std::map<std::uint64_t, Request> live_;   // id → pedido (fila + a correr)
    std::vector<SafOpResult> done_;          // resultados finais por ordem
    std::vector<std::uint64_t> doneIds_;
    SafIo* target_ = nullptr;
    int timeoutMs_ = kSafIoTimeoutMs;
    int cooldownMs_ = kSafIoCooldownMs;
    SafThreadStart onThreadStart_;
    std::chrono::steady_clock::time_point breakerUntil_{};
    bool breakerOpen_ = false;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_{false};
    std::thread worker_;
    std::uint64_t nextId_ = 1;
    SafIoStats stats_;
};

// ---- o adaptador SafIo → SafDispatch ----------------------------------------
//
// CADA método do SafIo vira UM op no worker; o err do alvo passa VERBATIM
// (as mensagens honestas de sempre — "ponte Java indisponível
// (handshake)"… — chegam ao chamador intocadas). O StorageBridge (device)
// usa-o com o JniSafIo cru como alvo; o harness do c33_virtual usa-o com
// o FakeSafIo — o MESMO despacho do device, aferido no CI.

class SafDispatchIo final : public SafIo {
public:
    // d é o dispatch (o dono do worker); target é o SafIo CRU que executa
    // no worker (JniSafIo no device, FakeSafIo nos testes). O arranque é
    // PREGUIÇOSO: o worker nasce no 1.º op (com os defaults da casa)
    SafDispatchIo(SafDispatch* d, SafIo* target,
                  SafThreadStart onThreadStart = nullptr)
        : d_(d), target_(target), onThreadStart_(std::move(onThreadStart)) {}

    bool rootDoc(const std::string& treeUri, std::string& outDocUri,
                 std::string& err) override;
    bool openFd(const std::string& docUri, const char* mode, int* outFd,
                std::string& err) override;
    bool list(const std::string& dirDocUri, std::vector<SafEntry>& out,
              std::string& err) override;
    bool create(const std::string& parentDocUri, const char* mime,
                const char* displayName, std::string& outDocUri,
                std::string& err) override;
    bool remove(const std::string& docUri, std::string& err) override;
    bool resolveChild(const std::string& dirDocUri, const char* name,
                      bool& found, std::string& outUri,
                      std::string& err) override;

private:
    bool run_(const SafOp& op, SafOpResult& r);

    SafDispatch* d_;
    SafIo* target_;
    SafThreadStart onThreadStart_;
};

} // namespace vv::storage
