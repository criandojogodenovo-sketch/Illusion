// platform/SafDispatch.cpp — 1.2.10 (FASE 3.1): a implementação do
// I/O content:// fora do tick (o desenho vive no header — este ficheiro é
// a máquina: fila, worker único, espera limitada, disjuntor, descarte do
// tardio e a instrumentação >100 ms).
//
// INVARIANTES (aferrados em tests/test_saf_dispatch.cpp):
//   1. a espera de run() nunca passa de timeoutMs + épsilon — nem que o
//      provider durma para sempre (o pin do provider de 5 s);
//   2. um resultado tardio NUNCA é entregue: quem esgotou o prazo recebeu
//      o erro claro e seguiu — o fd do tardio FECHA aqui (sem leak);
//   3. depois de UM timeout os ops seguintes falham RÁPIDO (disjuntor
//      avaliado NO CHAMADOR — mesmo com o worker preso num binder lento,
//      o op novo recusa ao instante; o custo total de um provider morto
//      é UM timeout, não N);
//   4. cada op é medido; >kSafIoSlowAlertMs = `saf-io: LENTO` no log.
#include "platform/SafDispatch.h"

#include <algorithm>
#include <cstdio>
#include <unistd.h>

#include "platform/EngineLog.h"

namespace vv::storage {

SafIoStats SafDispatch::stats() const {
    std::lock_guard<std::mutex> lk(mu_);
    return stats_;
}

SafDispatch::~SafDispatch() {
    shutdown();
}

void SafDispatch::start(SafIo* target, int timeoutMs, int cooldownMs,
                        SafThreadStart onThreadStart) {
    std::lock_guard<std::mutex> lk(mu_);
    if (worker_.joinable()) {
        return;   // já arrancou (idempotente — o molde da casa)
    }
    target_ = target;
    timeoutMs_ = timeoutMs > 0 ? timeoutMs : kSafIoTimeoutMs;
    cooldownMs_ = cooldownMs > 0 ? cooldownMs : kSafIoCooldownMs;
    onThreadStart_ = std::move(onThreadStart);
    breakerOpen_ = false;
    stop_.store(false);
    running_.store(true);
    worker_ = std::thread([this]() { workerLoop(); });
}

void SafDispatch::shutdown() {
    std::thread dead;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!worker_.joinable()) {
            return;   // nunca arrancou (ou já desligou) — nada a fazer
        }
        stop_.store(true);
        // os pedidos ainda em fila morrem AGORA com erro claro (quem
        // esperava é acordado pelo cvDone_; o worker só fica com o que já
        // ESTÁ a executar — esse termina e sai)
        for (auto& kv : live_) {
            Request& r = kv.second;
            if (r.state == Request::State::Queued) {
                r.state = Request::State::Abandoned;
                r.result.ok = false;
                r.result.err = "dispatch a encerrar";
                done_.push_back(std::move(r.result));
                doneIds_.push_back(r.id);
            }
        }
        cvSubmit_.notify_all();
        cvDone_.notify_all();
        dead = std::move(worker_);
    }
    // o join FORA do mutex: o worker precisa do mu_ para acordar e sair
    if (dead.joinable()) {
        dead.join();
    }
    std::lock_guard<std::mutex> lk(mu_);
    running_.store(false);
}

std::uint64_t SafDispatch::submit(const SafOp& op) {
    std::uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!worker_.joinable() || !target_) {
            return 0;   // recusa (NotStarted) — o poll devolve o erro
        }
        id = nextId_++;
        Request& r = live_[id];
        r.id = id;
        r.op = op;
    }
    cvSubmit_.notify_all();
    return id;
}

bool SafDispatch::poll(std::uint64_t id, SafOpResult& out) {
    std::lock_guard<std::mutex> lk(mu_);
    if (id == 0) {
        out = SafOpResult{};
        out.ok = false;
        out.err = "saf-io dispatch não arrancado (worker ausente — ver engine.log)";
        return true;
    }
    for (size_t i = 0; i < doneIds_.size(); ++i) {
        if (doneIds_[i] == id) {
            out = done_[i];
            // entregue: sai da fila (a fila é o INBOX de resultados, não
            // um arquivo — cada resultado é pedido UMA vez)
            done_.erase(done_.begin() + static_cast<long>(i));
            doneIds_.erase(doneIds_.begin() + static_cast<long>(i));
            return true;
        }
    }
    if (live_.find(id) == live_.end()) {
        out = SafOpResult{};
        out.ok = false;
        out.err = "pedido desconhecido";
        return true;
    }
    return false;   // ainda a correr (ou em fila) — pergunta de novo
}

bool SafDispatch::run(const SafOp& op, SafOpResult& out) {
    out = SafOpResult{};
    // O PORTÃO NO CHAMADOR: com o disjuntor aberto o op recusa AO
    // INSTANTE — mesmo que o worker esteja preso num binder de 5 s, o
    // tick NÃO volta a pagar a espera (o custo total é UM timeout)
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!worker_.joinable() || !target_) {
            out.err = "saf-io dispatch não arrancado (worker ausente — ver "
                      "engine.log)";
            return false;
        }
        if (breakerOpen_) {
            const auto now = std::chrono::steady_clock::now();
            if (now < breakerUntil_) {
                stats_.failFast++;
                const int restMs = static_cast<int>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        breakerUntil_ - now)
                        .count());
                char msg[256];
                std::snprintf(msg, sizeof(msg),
                              "provider degradado — circuito aberto (falha "
                              "rápida; nova sonda em ~%d ms)",
                              restMs > 0 ? restMs : 0);
                out.err = msg;
                return false;
            }
            breakerOpen_ = false;   // cooldown esgotado — a sonda segue
        }
    }
    const std::uint64_t id = submit(op);
    if (id == 0) {
        out.err = "saf-io dispatch não arrancado (worker ausente — ver engine.log)";
        return false;
    }
    // a ESPERA LIMITADA: o prazo é o timeout do dispatch + uma folga de
    // escalonamento (o SO pode demorar a acordar-nos; a folga NÃO faz
    // parte do contrato do provider, é só honestidade com o relógio)
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeoutMs_ + 25);
    std::unique_lock<std::mutex> lk(mu_);
    for (;;) {
        // o resultado FINAL deste id já está na fila?
        for (size_t i = 0; i < doneIds_.size(); ++i) {
            if (doneIds_[i] == id) {
                out = done_[i];
                done_.erase(done_.begin() + static_cast<long>(i));
                doneIds_.erase(doneIds_.begin() + static_cast<long>(i));
                return out.ok;
            }
        }
        if (std::cv_status::timeout == cvDone_.wait_until(lk, deadline)) {
            break;   // esgotou — uma última olhada antes de desistir
        }
    }
    // a corrida honesta do fim de prazo: o worker pode ter acabado o op
    // EXATAMENTE enquanto o prazo expirava — se o resultado já está na
    // fila, ENTREGA-SE (não se declara timeout com a resposta na mão)
    for (size_t i = 0; i < doneIds_.size(); ++i) {
        if (doneIds_[i] == id) {
            out = done_[i];
            done_.erase(done_.begin() + static_cast<long>(i));
            doneIds_.erase(doneIds_.begin() + static_cast<long>(i));
            return out.ok;
        }
    }
    // TIMEOUT: o pedido passa a ABANDONED (o worker descarta o tardio);
    // o disjuntor ABRE — os próximos ops falham rápido pelo cooldown
    auto it = live_.find(id);
    if (it != live_.end()) {
        Request& r = it->second;
        if (r.state == Request::State::Queued ||
            r.state == Request::State::Running) {
            r.state = Request::State::Abandoned;
        }
        breakerOpen_ = true;
        breakerUntil_ = std::chrono::steady_clock::now() +
                        std::chrono::milliseconds(cooldownMs_);
        stats_.timeouts++;
    }
    out.ok = false;
    out.timedOut = true;
    out.ms = static_cast<double>(timeoutMs_);
    char msg[320];
    std::snprintf(msg, sizeof(msg),
                  "provider SAF não respondeu em %d ms (%s '%.120s') — o "
                  "motor segue; tenta de novo quando o provider acordar",
                  timeoutMs_, op.label(), op.a.c_str());
    out.err = msg;
    elog::error("saf-io: TIMEOUT op=%s ms=%d uri='%.120s' — circuito aberto "
                "por %d ms (os próximos ops falham rápido)",
                op.label(), timeoutMs_, op.a.c_str(), cooldownMs_);
    return false;
}

bool SafDispatch::gateLocked(Request& r, std::string& err) {
    // chamado COM o mutex — a 2ª linha do portão (para pedidos que
    // entraram por submit() antes do disjuntor abrir)
    if (running_.load()) {
        return true;
    }
    err = "dispatch não arrancado";
    return false;
}

void SafDispatch::execute(Request& r) {
    // FORA do mutex — a chamada REAL ao SafIo (o binder vive aqui, na
    // thread goni-io, nunca no tick)
    const auto t0 = std::chrono::steady_clock::now();
    SafOpResult& res = r.result;
    switch (r.op.kind) {
        case SafOp::Kind::RootDoc:
            res.ok = target_->rootDoc(r.op.a, res.outUri, res.err);
            break;
        case SafOp::Kind::OpenFd:
            res.ok = target_->openFd(r.op.a, r.op.b.c_str(), &res.fd, res.err);
            break;
        case SafOp::Kind::List:
            res.ok = target_->list(r.op.a, res.entries, res.err);
            break;
        case SafOp::Kind::Create:
            res.ok = target_->create(r.op.a, r.op.b.c_str(), r.op.c.c_str(),
                                     res.outUri, res.err);
            break;
        case SafOp::Kind::Remove:
            res.ok = target_->remove(r.op.a, res.err);
            break;
        case SafOp::Kind::ResolveChild:
            res.ok = target_->resolveChild(r.op.a, r.op.b.c_str(), res.found,
                                           res.outUri, res.err);
            break;
    }
    res.ms = std::chrono::duration<double, std::milli>(
                 std::chrono::steady_clock::now() - t0)
                 .count();
}

void SafDispatch::finishLocked(Request& r, bool abandoned) {
    if (abandoned) {
        // o tardio: NINGUÉM o quer — o fd (se abriu) FECHA aqui (sem
        // leak), o resultado morre com a linha honesta no log
        if (r.result.fd >= 0) {
            ::close(r.result.fd);
            r.result.fd = -1;
        }
        stats_.lateDiscarded++;
        elog::warn("saf-io: resultado TARDIO descartado op=%s ms=%.1f — o "
                   "chamador já desistiu (timeout anterior)",
                   r.op.label(), r.result.ms);
    } else {
        done_.push_back(std::move(r.result));
        doneIds_.push_back(r.id);
    }
    r.state = abandoned ? Request::State::Abandoned : Request::State::Done;
    live_.erase(r.id);
    cvDone_.notify_all();
}

void SafDispatch::workerLoop() {
    if (onThreadStart_) {
        onThreadStart_();   // o StorageBridge fixa o attach "goni-io" AQUI
    }
    std::unique_lock<std::mutex> lk(mu_);
    for (;;) {
        // o encerramento é o PRIMEIRO cheque (não se pega em mais nada)
        if (stop_.load()) {
            for (auto& kv : live_) {
                Request& r = kv.second;
                if (r.state == Request::State::Queued) {
                    r.state = Request::State::Abandoned;
                    r.result.ok = false;
                    r.result.err = "dispatch a encerrar";
                    done_.push_back(std::move(r.result));
                    doneIds_.push_back(r.id);
                }
            }
            cvDone_.notify_all();
            return;   // fim honesto (join no shutdown)
        }
        // há pedido em fila? (o primeiro por id — FIFO)
        std::uint64_t pickId = 0;
        for (auto& kv : live_) {
            if (kv.second.state == Request::State::Queued) {
                pickId = kv.first;
                break;
            }
        }
        if (pickId == 0) {
            cvSubmit_.wait_for(lk, std::chrono::milliseconds(50));
            continue;
        }
        Request& r = live_[pickId];
        r.state = Request::State::Running;
        stats_.calls++;
        lk.unlock();
        execute(r);   // o binder dorme AQUI — só esta thread paga
        lk.lock();
        // abandonado enquanto corria? o resultado é tardio — descarta
        const bool abandoned = r.state == Request::State::Abandoned;
        if (!abandoned) {
            // a INSTRUMENTAÇÃO: >100 ms = alerta (o dono vê o provider a
            // resvalar ANTES do timeout; o pior fica nos contadores)
            if (r.result.ms > static_cast<double>(kSafIoSlowAlertMs)) {
                stats_.slow++;
                elog::warn("saf-io: LENTO op=%s ms=%.1f uri='%.120s' — acima "
                           "do alerta de %d ms",
                           r.op.label(), r.result.ms, r.op.a.c_str(),
                           kSafIoSlowAlertMs);
            }
            stats_.worstMs = std::max(stats_.worstMs, r.result.ms);
        }
        finishLocked(r, abandoned);
    }
}

// ---- o adaptador SafIo → SafDispatch ----------------------------------------

bool SafDispatchIo::run_(const SafOp& op, SafOpResult& r) {
    if (!d_->started()) {
        // arranque preguiçoso: o 1.º op do processo nasce o worker (com os
        // defaults da casa; o onThreadStart fixa o nome do attach — no
        // device é o "goni-io" do StorageBridge)
        d_->start(target_, kSafIoTimeoutMs, kSafIoCooldownMs, onThreadStart_);
    }
    return d_->run(op, r);
}

bool SafDispatchIo::rootDoc(const std::string& treeUri, std::string& outDocUri,
                            std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::RootDoc;
    op.a = treeUri;
    SafOpResult r;
    const bool ok = run_(op, r);
    outDocUri = r.outUri;
    err = r.err;
    return ok;
}

bool SafDispatchIo::openFd(const std::string& docUri, const char* mode,
                           int* outFd, std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::OpenFd;
    op.a = docUri;
    op.b = mode ? mode : "r";
    SafOpResult r;
    const bool ok = run_(op, r);
    *outFd = r.fd;
    err = r.err;
    return ok && *outFd >= 0;
}

bool SafDispatchIo::list(const std::string& dirDocUri,
                         std::vector<SafEntry>& out, std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::List;
    op.a = dirDocUri;
    SafOpResult r;
    const bool ok = run_(op, r);
    out = std::move(r.entries);
    err = r.err;
    return ok;
}

bool SafDispatchIo::create(const std::string& parentDocUri, const char* mime,
                           const char* displayName, std::string& outDocUri,
                           std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::Create;
    op.a = parentDocUri;
    op.b = mime ? mime : "";
    op.c = displayName ? displayName : "";
    SafOpResult r;
    const bool ok = run_(op, r);
    outDocUri = r.outUri;
    err = r.err;
    return ok;
}

bool SafDispatchIo::remove(const std::string& docUri, std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::Remove;
    op.a = docUri;
    SafOpResult r;
    const bool ok = run_(op, r);
    err = r.err;
    return ok;
}

bool SafDispatchIo::resolveChild(const std::string& dirDocUri, const char* name,
                                 bool& found, std::string& outUri,
                                 std::string& err) {
    SafOp op;
    op.kind = SafOp::Kind::ResolveChild;
    op.a = dirDocUri;
    op.b = name ? name : "";
    SafOpResult r;
    const bool ok = run_(op, r);
    found = r.found;
    outUri = r.outUri;
    err = r.err;
    return ok;
}

} // namespace vv::storage
