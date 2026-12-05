// tests/test_saf_dispatch.cpp — 1.2.10 (FASE 3.1): os pins do I/O
// content:// FORA do tick. O PROBLEMA do dono: a thread goni-engine
// bloqueava em VvActivity.bridgeOpenFd:898 (ContentResolver
// .openFileDescriptor, binder >1 s, held=false) — TODO o I/O SAF corria
// síncrono no tick. A CURA (platform/SafDispatch.h): worker "goni-io",
// espera limitada ~3 s, resultado por fila, erro claro, disjuntor,
// instrumentação >100 ms.
//
// Os pins usam o FakeSafIo com o knob slowOpenFdMs (o provider simulado
// — incluído o de 5 s do pedido do dono) e instâncias PRÓPRIAS de
// SafDispatch (o global do jniSafIo() é do motor; os pins não o tocam
// para não contaminar o estado entre casos).
#include "TestFramework.h"

#include <fcntl.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "FakeSafIo.h"
#include "platform/JniAttach.h"
#include "platform/SafDispatch.h"
#include "platform/StorageBridge.h"
#include "core/SafStorage.h"

using vv::storage::SafDispatch;
using vv::storage::SafOp;
using vv::storage::SafOpResult;

namespace {

double msSince(const std::chrono::steady_clock::time_point& t0) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - t0)
        .count();
}

// espera até a condição (por polling) — os pins não dormem às cegas
bool waitFor(bool (*cond)(void*), void* user, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (cond(user)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return cond(user);
}

bool fdIsClosed(int fd) {
    return fd < 0 || ::fcntl(fd, F_GETFD) == -1;   // EBADF = fechado
}

SafOp rootDocOp() {
    SafOp op;
    op.kind = SafOp::Kind::RootDoc;
    op.a = "content://tree/x";
    return op;
}

SafOp openFdOp(const std::string& uri) {
    SafOp op;
    op.kind = SafOp::Kind::OpenFd;
    op.a = uri;
    op.b = "r";
    return op;
}

// cria um FICHEIRO no fake e devolve o docUri (para o openFd ter o quê abrir)
std::string fakeFile(FakeSafIo& io, const char* name) {
    std::string uri, err;
    EXPECT(io.create("fake://doc/1", "application/octet-stream", name, uri,
                     err));
    return uri;
}

struct StatsCtx {
    SafDispatch* d;
    vv::storage::SafIoStats want;
    bool byLate;
};

bool statsCond(void* p) {
    StatsCtx* c = static_cast<StatsCtx*>(p);
    const auto s = c->d->stats();
    return c->byLate ? s.lateDiscarded >= c->want.lateDiscarded
                     : s.calls >= c->want.calls;
}

} // namespace

// ---- as POLÍTICAS puras (a tabela que o CI afere sem threads) ---------------

TEST(saf_dispatch_politicas_puras) {
    // o pedido do dono: timeout ~3 s, cooldown honesto, alerta >100 ms
    EXPECT(vv::storage::kSafIoTimeoutMs == 3000);
    EXPECT(vv::storage::kSafIoCooldownMs == 5000);
    EXPECT(vv::storage::kSafIoSlowAlertMs == 100);

    // a tabela do portão
    EXPECT(vv::storage::safGatePlan(true, false) ==
           vv::storage::SafGate::Run);
    EXPECT(vv::storage::safGatePlan(true, true) ==
           vv::storage::SafGate::FailFastCooldown);
    EXPECT(vv::storage::safGatePlan(false, false) ==
           vv::storage::SafGate::NotStarted);
    EXPECT(vv::storage::safGatePlan(false, true) ==
           vv::storage::SafGate::NotStarted);
    EXPECT(std::strcmp(vv::storage::safGateLabel(
                           vv::storage::SafGate::FailFastCooldown),
                       "falha rápida (circuito aberto)") == 0);

    // os nomes das threads: o sintoma do dono era a 'goni-engine' presa no
    // bridgeOpenFd — agora o I/O mora na 'goni-io' (o attach do worker)
    EXPECT(std::strcmp(vv::jni::kEngineThreadName, "goni-engine") == 0);
    EXPECT(std::strcmp(vv::jni::kIoThreadName, "goni-io") == 0);
}

// ---- o caminho feliz: passa, mede e não inventa erro -------------------------

TEST(saf_dispatch_passa_e_mede) {
    FakeSafIo io;
    const std::string fileUri = fakeFile(io, "nota.txt");
    SafDispatch d;
    d.start(&io, 2000, 100);
    // o ADAPTADOR (a fiação do device: SafStorage(SafDispatchIo(provider))
    // — o mesmo que o jniSafIo() devolve e que o c33_virtual monta)
    vv::storage::SafDispatchIo dio(&d, &io);

    SafOpResult r;
    EXPECT(d.run(rootDocOp(), r));
    EXPECT(r.ok && r.outUri == "fake://doc/1");
    EXPECT(r.ms >= 0.0);

    // pelo ADAPTADOR (o caminho real do SafStorage)
    std::string uri, err;
    EXPECT(dio.rootDoc("content://tree/x", uri, err));
    EXPECT(uri == "fake://doc/1");
    int fd = -1;
    EXPECT(dio.openFd(fileUri, "r", &fd, err));
    EXPECT(fd >= 0);
    ::close(fd);

    SafOp ropen = openFdOp(fileUri);
    EXPECT(d.run(ropen, r));
    EXPECT(r.ok && r.fd >= 0);
    ::close(r.fd);   // o fd é do chamador quando chega a tempo

    SafOp rlist;
    rlist.kind = SafOp::Kind::List;
    rlist.a = "fake://doc/1";
    EXPECT(d.run(rlist, r));
    EXPECT(r.ok && !r.entries.empty());

    SafOp rres;
    rres.kind = SafOp::Kind::ResolveChild;
    rres.a = "fake://doc/1";
    rres.b = "nota.txt";
    EXPECT(d.run(rres, r));
    EXPECT(r.ok && r.found);

    // a instrumentação contou os 6 (2 diretos + 4 pelo adaptador) e
    // NENHUM timeout
    const auto s = d.stats();
    EXPECT(s.calls == 6);
    EXPECT(s.timeouts == 0);
    EXPECT(s.lateDiscarded == 0);

    // o err do ALVO passa VERBATIM (o contrato das mensagens honestas):
    // abrir um doc INEXISTENTE dá o err do FakeSafIo, não um do dispatch
    EXPECT(!d.run(openFdOp("fake://doc/inexistente"), r));
    EXPECT(r.err.find("doc ausente") != std::string::npos);
}

// ---- O TRAVAMENTO: timeout ~3 s com erro claro + disjuntor + tardio ----------
// (valores pequenos para a suíte; o provider de 5 s REAL está no pin
// saf_dispatch_provider_de_5s com os defaults da casa)

TEST(saf_dispatch_timeout_erro_claro_e_disjuntor) {
    FakeSafIo io;
    io.slowOpenFdMs.store(400);   // o binder a dormir (400 ms > timeout)
    const std::string fileUri = fakeFile(io, "lento.bin");
    SafDispatch d;
    d.start(&io, 120, 200);   // timeout 120 ms, cooldown 200 ms

    // 1) a espera é LIMITADA: falhou ANTES do provider responder
    SafOpResult r;
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok = d.run(openFdOp(fileUri), r);
    const double el = msSince(t0);
    EXPECT(!ok);
    EXPECT(r.timedOut);
    // o ERRO CLARO: diz o prazo e o op (o dono lê isto no engine.log)
    EXPECT(r.err.find("não respondeu em 120 ms") != std::string::npos);
    EXPECT(r.err.find("openFd") != std::string::npos);
    EXPECT(el < 380.0);   // não esperou os 400 ms do provider
    EXPECT(el >= 100.0);  // mas esperou o prazo dele (120 ± folga)

    // 2) o DISJUNTOR abre: o op SEGUINTE falha RÁPIDO (nem chega ao
    // provider — o worker ainda lá está preso, não importa)
    const auto t1 = std::chrono::steady_clock::now();
    EXPECT(!d.run(rootDocOp(), r));
    EXPECT(msSince(t1) < 100.0);
    EXPECT(r.err.find("degradado") != std::string::npos);
    EXPECT(!r.timedOut);   // falha rápida ≠ timeout

    // 3) o RESULTADO TARDIO é descartado — e o fd que o provider acabou
    // por abrir FECHA no dispatch (sem leak)
    io.releaseEarly.store(true);   // o sleep larga ao próximo tick de 10 ms
    StatsCtx ctx{&d, {}, true};
    ctx.want.lateDiscarded = 1;
    EXPECT(waitFor(statsCond, &ctx, 1500));
    const auto s = d.stats();
    EXPECT(s.lateDiscarded == 1);
    EXPECT(s.timeouts == 1);
    EXPECT(s.failFast >= 1);
    EXPECT(fdIsClosed(io.lastOpenedFd.load()));

    // 4) o cooldown PASSA e a SONDA volta a correr (meio-aberto)
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    io.slowOpenFdMs.store(0);   // o provider acordou
    SafOpResult r2;
    EXPECT(d.run(rootDocOp(), r2));
    EXPECT(r2.ok);
}

// ---- resultado POR FILA (o submit/poll — o molde assíncrono) -----------------

TEST(saf_dispatch_resultado_por_fila) {
    FakeSafIo io;
    io.slowOpenFdMs.store(800);   // o provider demora 800 ms a responder
    const std::string fileUri = fakeFile(io, "fila.bin");
    SafDispatch d;
    d.start(&io, 4000, 100);

    const auto t0 = std::chrono::steady_clock::now();
    const std::uint64_t id = d.submit(openFdOp(fileUri));
    EXPECT(id != 0);

    // espera o resultado FINAL pela FILA sem nunca bloquear o chamador:
    // o resultado só fica pronto DEPOIS de o provider responder (>= 800 ms
    // desde o submit — a fila não antecipa o provider)
    struct PollCtx {
        SafDispatch* d;
        std::uint64_t id;
        bool done = false;
    } pctx{&d, id};
    EXPECT(waitFor(
        [](void* p) -> bool {
            PollCtx* c = static_cast<PollCtx*>(p);
            SafOpResult rr;
            if (!c->d->poll(c->id, rr)) {
                return false;   // ainda a correr — pergunta de novo
            }
            if (rr.ok && rr.fd >= 0) {
                ::close(rr.fd);
                c->done = true;
            }
            return c->done;
        },
        &pctx, 3000));
    EXPECT(pctx.done);
    EXPECT(msSince(t0) >= 750.0);   // a fila só entregou com o provider respondido

    // entregue UMA vez: o 2.º poll do MESMO id diz «desconhecido» (o
    // resultado não é entregue duas vezes — a fila é inbox, não arquivo)
    SafOpResult again;
    EXPECT(d.poll(id, again));
    EXPECT(!again.ok);
    EXPECT(again.err.find("desconhecido") != std::string::npos);
}

// ---- a instrumentação: >100 ms = lento (o alerta do dono) --------------------

TEST(saf_dispatch_alerta_lentidao_100ms) {
    FakeSafIo io;
    io.slowOpenFdMs.store(150);   // 150 ms > alerta de 100 ms
    const std::string fileUri = fakeFile(io, "arrastado.bin");
    SafDispatch d;
    d.start(&io, 2000, 100);   // timeout LONGE (2 s) — não é timeout, é LENTIDÃO

    SafOpResult r;
    EXPECT(d.run(openFdOp(fileUri), r));   // completa (150 ms < 2 s)
    EXPECT(r.ok);
    EXPECT(::close(r.fd) == 0);
    EXPECT(r.ms >= 100.0);   // a DURAÇÃO medida viajou no resultado
    const auto s = d.stats();
    EXPECT(s.slow >= 1);     // contou como LENTO (o log "saf-io: LENTO"
                             // é aferrado no c33_virtual pelo engine.log)
}

// ---- O PIN DO DONO: provider simulado de 5 s com os DEFAULTS da casa ---------

TEST(saf_dispatch_provider_de_5s) {
    FakeSafIo io;
    io.slowOpenFdMs.store(5000);   // o provider do dono: 5 s a abrir o fd
    const std::string fileUri = fakeFile(io, "cinco.bin");
    SafDispatch d;
    d.start(&io);   // DEFAULTS: timeout 3000 ms, cooldown 5000 ms

    // o motor DESISTE aos ~3 s com o erro claro — ANTES do provider
    // responder (antes: o tick ficava 5 s+ preso, sem erro, sem prazo)
    SafOpResult r;
    const auto t0 = std::chrono::steady_clock::now();
    EXPECT(!d.run(openFdOp(fileUri), r));
    const double el = msSince(t0);
    EXPECT(r.timedOut);
    EXPECT(r.err.find("não respondeu em 3000 ms") != std::string::npos);
    EXPECT(el < 4600.0);   // desistiu bem antes dos 5 s do provider
    EXPECT(el >= 2900.0);  // e respeitou o prazo da casa (~3 s)

    // o tick NÃO volta a pagar: com o worker AINDA preso no binder de 5 s,
    // o op seguinte falha RÁPIDO pelo disjuntor
    const auto t1 = std::chrono::steady_clock::now();
    EXPECT(!d.run(rootDocOp(), r));
    EXPECT(msSince(t1) < 300.0);
    EXPECT(r.err.find("degradado") != std::string::npos);

    // o tardio (5 s) é descartado quando chega — o release larga o sleep
    io.releaseEarly.store(true);
    StatsCtx ctx{&d, {}, true};
    ctx.want.lateDiscarded = 1;
    EXPECT(waitFor(statsCond, &ctx, 2000));
    EXPECT(fdIsClosed(io.lastOpenedFd.load()));
}

// ---- shutdown honesto: drena, recusa e REARRANCA (o re-entry do editor) ------

TEST(saf_dispatch_shutdown_e_rearranque) {
    FakeSafIo io;
    SafDispatch d;
    // SEM start: o run recusa com o erro honesto (não crash, não bloqueia)
    SafOpResult r;
    EXPECT(!d.run(rootDocOp(), r));
    EXPECT(r.err.find("não arrancado") != std::string::npos);

    // start → funciona → shutdown → volta ao estado «não arrancado»
    d.start(&io, 1000, 100);
    EXPECT(d.started());
    EXPECT(d.run(rootDocOp(), r) && r.ok);
    d.shutdown();
    EXPECT(!d.started());
    EXPECT(!d.run(rootDocOp(), r));
    EXPECT(r.err.find("não arrancado") != std::string::npos);

    // o REARRANQUE (o android_main corre de novo ao reentrar no editor
    // depois de «Sair para projetos» — o mesmo worker tem de renascer)
    d.start(&io, 1000, 100);
    EXPECT(d.started());
    EXPECT(d.run(rootDocOp(), r) && r.ok);
    // o 2.º shutdown é idempotente (o destrutor no fim do processo também)
    d.shutdown();
    d.shutdown();
}

// ---- o MOTOR: o jniSafIo() devolve o DISPATCH (a fiação de 1.2.10) ----------

TEST(saf_engine_jni_saf_io_despacha_e_encerra) {
    // SEM depender do estado do handshake (outros pins mexem no stub):
    // o que se afirma é que o op CORRE (pelo worker, rápido) e que o
    // encerramento do motor (safIoShutdown) é limpo — o caminho que o
    // android_main percorre no destroyRequested
    const auto t0 = std::chrono::steady_clock::now();
    std::string uri, err;
    (void)vv::storage::jniSafIo()->rootDoc("content://tree/x", uri, err);
    EXPECT(msSince(t0) < 500.0);   // o stub responde à instantânea

    // a instrumentação do MOTOR existe e tem a linha canónica
    const std::string stats = vv::storage::safIoStatsText();
    EXPECT(stats.find("saf-io: calls=") != std::string::npos);

    // o encerramento não trava (join honesto) e é idempotente
    vv::storage::safIoShutdown();
    vv::storage::safIoShutdown();
}

// ---- o SafStorage serializado (tick ↔ import worker partem o storage) --------

TEST(saf_storage_serializado_entre_threads) {
    FakeSafIo io;
    vv::SafStorage st(&io, "content://tree/serial");
    EXPECT(st.makeDirs("cena"));
    EXPECT(st.writeText("cena/a.txt", "aaaa"));

    // duas threads a martelar o MESMO storage (o tick a ler, o import a
    // escrever — a corrida que o rangeMu do conversor documentava); o
    // mutex recursivo de 1.2.10 serializa as caches dirUris_/fileUris_
    std::atomic<bool> bad{false};
    auto reader = [&st, &bad]() {
        for (int i = 0; i < 120; ++i) {
            std::string t;
            if (!st.readText("cena/a.txt", t) || t != "aaaa") {
                bad.store(true);
            }
            std::vector<vv::ProjectDirEntry> e;
            (void)st.listDirEntries("cena", e);
        }
    };
    auto writer = [&st, &bad]() {
        for (int i = 0; i < 120; ++i) {
            if (!st.writeText("cena/b.txt", "bbbb")) {
                bad.store(true);
            }
            if (!st.makeDirs("cena")) {
                bad.store(true);
            }
        }
    };
    std::thread a(reader), b(writer);
    a.join();
    b.join();
    EXPECT(!bad.load());

    // o conteúdo final é coerente (a escrita venceu)
    std::string t;
    EXPECT(st.readText("cena/b.txt", t) && t == "bbbb");
}
