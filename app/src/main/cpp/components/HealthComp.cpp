// components/HealthComp.cpp — O PASSO DA VIDA (1.3.4 · a linha TPS —
// AUDITORIA-TPS §10). GL-free (o molde do TouchControls.cpp): a FONTE
// ÚNICA das transições de vida — o main chama no passo fixo EM PLAY ao
// lado do npcPlayStep; os testes chamam-na direto. O dano entra pela
// V.ONI (dano → Host::damageTic → o hp desce); AQUI decide-se tudo:
// o nascimento (a pos capturada + o hp cheio), a MORTE (o evento
// morreu() consome 1×) e o RENASCER.
#include "components/HealthComp.h"
#include "components/Transform3D.h"
#include "core/Scene.h"

namespace vv {

void healthPlayStep(Scene& scene, f32 dt) {
    auto& hs = scene.components().healths();
    for (u32 i = 0; i < hs.size(); ++i) {
        const Handle h = hs.owner(i);
        Tic* t = scene.get(h);   // active=false (soft-destroy) → nullptr
        HealthComp& hc = hs.at(i);
        if (t == nullptr) {
            continue;
        }
        if (!hc.birthSet) {
            if (const Transform3D* tr =
                    scene.components().transforms().find(h)) {
                hc.birthPos = tr->pos;
            }
            hc.birthSet = true;
            hc.hp = hc.hpMax;   // o TIC novo nasce CHEIO
        }
        if (hc.dead) {
            if (hc.respawnDelay <= 0.0f) {
                continue;   // morto para sempre (decisão do dono)
            }
            hc.respawnLeft -= dt;
            if (hc.respawnLeft <= 0.0f) {
                hc.dead = false;
                hc.hp = hc.hpMax;
                t->visible = true;
                if (hc.respawnAtBirth) {
                    if (Transform3D* tr =
                            scene.components().transforms().find(h)) {
                        tr->pos = hc.birthPos;
                        tr->updateWorld();
                        tr->worldDirty = false;
                    }
                }
            }
        } else if (hc.hp <= 0.0f) {
            // MORREU: some + arma o evento (o morreu() consome 1×) + o
            // respawn conta atrás. O TIC fica ACTIVE (o find/física o
            // vÊem — o cadáver sólido é o limite documentado; a camada
            // por máscara da fila 1.3.5 resolve-o)
            hc.dead = true;
            hc.diedPending = true;
            hc.respawnLeft = hc.respawnDelay;
            t->visible = false;
        }
    }
}

} // namespace vv
