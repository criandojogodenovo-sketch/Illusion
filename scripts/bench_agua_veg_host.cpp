// scripts/bench_agua_veg_host.cpp — a MEDIÇÃO DE CUSTO NO HOSPEDEIRO da
// 1.2.9 (ADR-006: «custo medido com o bench existente e DrawStats»).
//
// O QUE ISTO MEDE (e o que NÃO mede): o CUSTO DE CPU das peças novas —
// a fórmula de onda (waveHeightAt), o plantio (vegPlant 512) e o tick
// da física com N corpos a flutuar vs sem água — no g++ do hospedeiro.
// O CUSTO DE GPU (os draws da água/vegetação no GE8320) é DO C33 — os
// DrawStats medidos (índices/vértices por draw) viajam no RELATORIO
// com a lista «o que testar no C33» (a honestidade da casa: nada de
// afirmação de desempenho sem medição no device).
#include "components/BodyComp.h"
#include "components/Transform3D.h"
#include "components/WaterComp.h"
#include "components/VegetationComp.h"
#include "core/Scene.h"
#include "physics/PhysicsSystem.h"
#include <chrono>
#include <cstdio>

using namespace vv;

static double agora() {
    using namespace std::chrono;
    return duration_cast<duration<double>>(steady_clock::now()
                                               .time_since_epoch())
        .count();
}

int main() {
    // (1) a FÓRMULA DE ONDA (a física lê 1× por corpo por tick)
    {
        WaterComp w;
        w.waveHeight = 0.25f;
        const f32 wind[3] = {0.6f, 0.0f, -0.8f};
        volatile f32 acc = 0.0f;   // volatile: o otimizador não mata a conta
        const u32 N = 2000000u;    // 2M leituras
        const double t0 = agora();
        for (u32 i = 0; i < N; ++i) {
            acc += agua::waveHeightAt(w, 0.001f * i, 0.002f * i,
                                      0.003f * i, wind);
        }
        const double dt = agora() - t0;
        std::printf("waveHeightAt: %.1f M leituras/s (%.2f ns/leitura; "
                    "acc=%.3f)\n",
                    N / dt / 1e6, dt / N * 1e9, (double)acc);
    }
    // (2) O PLANTIO (o draw corre 1× por TIC por frame)
    {
        VegetationComp v;
        v.radius = 8.0f;
        v.density = 2.5f;   // → 503 plantas
        const u32 n = veg::vegCount(v.density, v.radius);
        static veg::VegInstance out[veg::kMaxInstances];
        const u32 FRAMES = 2000u;
        const double t0 = agora();
        for (u32 f = 0; f < FRAMES; ++f) {
            veg::vegPlant(v, 0.0f, 0.0f, 0.0f, nullptr, nullptr, out, n);
        }
        const double dt = agora() - t0;
        std::printf("vegPlant: %.1f us por frame com %u plantas (%.2f ns/"
                    "planta; %u frames)\n",
                    dt / FRAMES * 1e6, n, dt / (FRAMES * n) * 1e9, FRAMES);
    }
    // (3) O TICK DA FÍSICA: 40 Rigid a flutuar vs SEM água
    {
        auto monta = [](Scene& s, bool comAgua) {
            const BodyShape bola =
                phys::Sphere{Vec3{0, 0, 0}, 0.5f};
            for (int i = 0; i < 40; ++i) {
                const Handle h = s.create("corpo");
                Transform3D* tr = s.get(h)->addComponent<Transform3D>();
                tr->pos = Vec3{(f32)(i % 8) - 3.5f, 2.0f, (f32)(i / 8) - 2.0f};
                tr->updateWorld();
                BodyComp* b = s.get(h)->addComponent<BodyComp>();
                b->type = BodyType::Rigid;
                b->shape = bola;
            }
            if (comAgua) {
                const Handle hw = s.create("lago");
                Transform3D* tw =
                    s.get(hw)->addComponent<Transform3D>();
                tw->pos = Vec3{0.0f, 0.0f, 0.0f};
                tw->scale = Vec3{20.0f, 1.0f, 20.0f};
                tw->updateWorld();
                s.get(hw)->addComponent<WaterComp>();
            }
        };
        Scene semAgua;
        monta(semAgua, false);
        phys::PhysicsSystem sysA;
        sysA.enabled = true;
        const f32 dt = 1.0f / 60.0f;
        // aquecimento + medição
        for (int i = 0; i < 300; ++i) {
            sysA.tick(semAgua, dt);
        }
        const u32 TICKS = 12000u;   // 200 s de física
        double t0 = agora();
        for (u32 i = 0; i < TICKS; ++i) {
            sysA.tick(semAgua, dt);
        }
        const double dtSem = agora() - t0;

        Scene comAgua;
        monta(comAgua, true);
        phys::PhysicsSystem sysB;
        sysB.enabled = true;
        for (int i = 0; i < 300; ++i) {
            sysB.tick(comAgua, dt);
        }
        t0 = agora();
        for (u32 i = 0; i < TICKS; ++i) {
            sysB.tick(comAgua, dt);
        }
        const double dtCom = agora() - t0;
        std::printf("PhysicsSystem tick: sem água %.2f us · COM água (40 "
                    "flutuando) %.2f us · a diferença %.2f us/tick\n",
                    dtSem / TICKS * 1e6, dtCom / TICKS * 1e6,
                    (dtCom - dtSem) / TICKS * 1e6);
    }
    return 0;
}
