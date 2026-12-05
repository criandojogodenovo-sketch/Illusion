// components/NpcComp.cpp — 1.2.12 (ADR-008 P1 · a FASE 5): o passo do NPC
// (a implementação do contrato em NpcComp.h — o .cpp existe porque o tick
// precisa da Scene COMPLETA; o header fica incluído pelo ComponentStore
// sem ciclo).
//
// O DETERMINISMO é o contrato (ADR-008 §P1: «percurso determinístico»):
// o passo é uma FUNÇÃO PURA do estado + dt — a volta N do percurso é
// IGUAL à 1.ª (o pin afere ×N voltas); os nomes podres de waypoint
// SALTA (o percurso segue — nunca trava), o percurso aberto TERMINA
// (done) e o fechado dá a volta.
#include "components/NpcComp.h"

#include "core/Scene.h"
#include "core/Tic.h"
#include "components/Transform3D.h"

#include <cmath>

namespace vv {
namespace npc {

bool stepTowards(f32& x, f32& z, f32 tx, f32 tz, f32 speed, f32 dt) {
    const f32 dx = tx - x;
    const f32 dz = tz - z;
    const f32 d = std::sqrt(dx * dx + dz * dz);
    if (d < NpcComp::kChegada) {
        return true;   // JÁ está (o limiar de chegada da casa)
    }
    const f32 step = speed * dt;
    if (step >= d) {
        x = tx;   // chega NESTE passo (o snap exato — a volta determinística)
        z = tz;
        return true;
    }
    x += dx / d * step;
    z += dz / d * step;
    return false;
}

void tick(Scene& scene, Tic& owner, NpcComp& n, f32 dt, const Step& det,
          void* user, OpenDialogFn openDialog, TerrainAtFn terrainAt) {
    // 1) A DETEÇÃO: o contador de corpos DENTRO da área (o anel de
    // triggers da física entra pelos enters/exits; o clamp ≥0 — um par
    // perdido nunca deixa o NPC preso para sempre)
    n.inside += det.enters - det.exits;
    if (n.inside < 0) {
        n.inside = 0;
    }
    const bool detected = n.inside > 0;

    // 2) O DIÁLOGO LIGADO: abre 1× POR ENTRADA (o re-armo é ao SAIR —
    // entrar de novo volta a abrir; o MESMO contrato 1× do hit())
    if (detected && !n.dlgShown) {
        n.dlgShown = true;
        if (!n.dialog.empty() && openDialog) {
            openDialog(user, n.dialog.c_str());
        }
    } else if (!detected) {
        n.dlgShown = false;
    }

    // 3) A CAMINHADA: detetado PAUSA (o jogador é o rei — o NPC para e
    // conversa); o percurso ABERTO no fim = done (para para sempre)
    if (detected || n.done || n.waypoints.empty()) {
        return;
    }
    n.clampFields();   // a defesa de sempre (speed/wpIndex/waypoints)
    Transform3D* tr = owner.getComponent<Transform3D>();
    if (!tr) {
        return;   // sem transform não há caminhada (o Inspector ensina)
    }

    // o ALVO: o waypoint CORRENTE pelo NOME (o morto/podre SALTA — o
    // guarda de voltas inteiras evita o ciclo infinito com tudo podre)
    for (u32 tentativa = 0; tentativa <= n.waypoints.size(); ++tentativa) {
        if (n.wpIndex >= n.waypoints.size()) {
            if (!n.loop) {
                n.done = true;
                return;
            }
            n.wpIndex = 0;   // a VOLTA do percurso fechado
        }
        const Handle h = scene.find(n.waypoints[n.wpIndex]);
        const Tic* w = h.valid() ? scene.get(h) : nullptr;
        const Transform3D* wt =
            w ? w->getComponent<Transform3D>() : nullptr;
        if (!wt) {
            n.wpIndex += 1;   // o nome podre: SALTA (o percurso segue)
            continue;
        }
        f32 x = tr->pos.x;
        f32 z = tr->pos.z;
        if (stepTowards(x, z, wt->pos.x, wt->pos.z, n.speed, dt)) {
            // CHEGOU: o snap exato + o PRÓXIMO alvo arma-se (a volta/paragem
            // decide no passo seguinte — um frame de descanso por waypoint)
            tr->pos.x = wt->pos.x;
            tr->pos.z = wt->pos.z;
            n.wpIndex += 1;
            if (n.wpIndex >= n.waypoints.size() && !n.loop) {
                n.done = true;
            }
        } else {
            tr->pos.x = x;
            tr->pos.z = z;
            tr->worldDirty = true;   // o TransformSystem refresca o cache
        }
        // o Y segue o TERRENO ATIVO (quando existe; sem terreno o Y do
        // autor fica — o chão de sempre)
        if (terrainAt) {
            f32 y = 0.0f;
            if (terrainAt(user, tr->pos.x, tr->pos.z, &y)) {
                tr->pos.y = y;
                tr->worldDirty = true;
            }
        }
        return;
    }
    // todos os nomes podres: o percurso não existe na prática — descansa
    // neste passo (o próximo passo volta a tentar; nunca trava em loop)
}

} // namespace npc
} // namespace vv
