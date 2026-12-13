#pragma once
// core/PlaySnapshot.h — sandbox do modo Play (F4.2), header-only, GL-free.
//
// O bug do C33 (B3): ao sair do Play os Transform3D ficavam na pose
// pós-simulação (o corpo continuava caído no editor). Comportamento correto
// de editor: Play é uma sandbox TEMPORÁRIA.
//   • ENTRAR no Play  → capture(): guarda pos/rot/scale de TODOS os
//     Transform3D ativos + velocity/grounded de TODOS os BodyComp ativos;
//   • SAIR do Play    → restore(): repõe o snapshot e descarta as mudanças
//     da simulação. A física (TickGroup::Physics, gate `enabled`) continua a
//     correr SÓ durante o Play — inalterado.
//
// Restrições respeitadas: SEM componentes novos e SEM física nova — é um log
// de dados dos componentes existentes, guardado FORA da Scene (no main).
//   • TIC criado durante o Play: não está no snapshot → mantém a pose
//     simulada (aceite pela spec; nada o restaura).
//   • TIC destruído durante o Play: handle obsoleto → get() devolve nullptr
//     → simplesmente saltado no restore (handles generacionais nunca
//     reutilizam slots — ver core/Scene.h), sem crash.
// updateWorld() no restore: o cache do TRS volta à pose de editor no MESMO
// frame (feedback imediato; o TransformSystem reconfirma no passo seguinte).
#include <vector>
#include "components/BodyComp.h"
#include "components/CameraComp.h"   // 1.3.3: o FOV do mira (sandbox)
#include "components/HealthComp.h"   // 1.3.4: o HP (sandbox)
#include "components/Transform3D.h"
#include "components/UiCanvas.h"   // 0.8.0: elementos animáveis no Play
#include "core/Scene.h"

namespace vv {

struct PlaySnapshot {
    struct Tf {
        Handle h{};
        Vec3 pos{};
        Quat rot = Quat::identity();
        Vec3 scale{1.0f, 1.0f, 1.0f};
    };
    struct Body {
        Handle h{};
        Vec3 velocity{};
        bool grounded = false;
    };
    // 0.8.0 (F7): elementos de UI animáveis (pos/cor/alpha pelos tracks do
    // AnimationPlayer) — guardados por ÍNDICE (estável dentro do Play; criar
    // elementos durante o Play é caso de canto já aceite pela spec F4.2)
    struct Ui {
        Handle h{};
        i32  index = -1;
        f32  ox = 0.0f, oy = 0.0f;
        f32  color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    };
    // 1.2.5 (ADR-003): o soft-destroy da V.ONI (destroy(alvo) desativa o
    // TIC em Play) é SANDBOX — ao SAIR, os TICs ATIVOS ao ENTRAR voltam a
    // ATIVAR (com o visible de editor deles; o destroy REAL estrutural,
    // que remove o TIC, é decisão futura que exige snapshot de existência)
    struct Act {
        Handle h{};
        bool   visible = true;
    };
    // 1.3.3 (a linha TPS): o FOV da câmara é ANIMÁVEL em Play (o mira da
    // V.ONI interpola-o) — o snapshot repõe-no ao sair (a mesma sandbox
    // da pose: sair do Play A MIRAR devolve a câmara ao FOV de editor)
    struct Cam {
        Handle h{};
        f32   fovY = 60.0f;
    };
    // 1.3.4 (a linha TPS): o HP é RUNTIME de Play (o dano da V.ONI, o
    // healthPlayStep) — ao SAIR o TIC volta CHEIO (a mesma sandbox: o
    // editor nunca herda um alvo morto/meio-vivo)
    struct Hps {
        Handle h{};
        f32   hp = 100.0f;
    };

    std::vector<Tf>   transforms;
    std::vector<Body> bodies;
    std::vector<Ui>   uiElems;   // 0.8.0
    std::vector<Act>  actives;   // 1.2.5 (ADR-003): o sandbox do soft-destroy
    std::vector<Cam>  cameras;   // 1.3.3 (a linha TPS): o FOV do mira
    std::vector<Hps>  healths;   // 1.3.4 (a linha TPS): o HP de editor
    bool captured = false;   // true entre capture e restore (sandbox aberta)
};

// ENTRAR no Play: pose de editor de todos os TICs ativos → snapshot.
inline void playSnapshotCapture(const Scene& scene, PlaySnapshot& out) {
    out.transforms.clear();
    out.bodies.clear();
    out.uiElems.clear();   // 0.8.0
    out.actives.clear();   // 1.2.5 (ADR-003)
    out.cameras.clear();   // 1.3.3 (a linha TPS)
    out.healths.clear();   // 1.3.4 (a linha TPS)
    using Tf   = PlaySnapshot::Tf;
    using Body = PlaySnapshot::Body;
    using Ui   = PlaySnapshot::Ui;
    using Act  = PlaySnapshot::Act;
    using Cam  = PlaySnapshot::Cam;
    using Hps  = PlaySnapshot::Hps;
    // storages independentes: um TIC pode ter Body sem Transform e vice-versa
    scene.forEachActive([&scene, &out](const Tic& t) {
        const Handle h = t.handle;
        // 1.2.5: TODOS os ativos (com ou sem componentes) — o restore repõe
        // o active/visible de quem o soft-destroy da V.ONI desligou
        out.actives.push_back(Act{h, t.visible});
        if (const Transform3D* tr = scene.components().transforms().find(h)) {
            out.transforms.push_back(Tf{h, tr->pos, tr->rot, tr->scale});
        }
        if (const BodyComp* b = scene.components().bodies().find(h)) {
            out.bodies.push_back(Body{h, b->velocity, b->grounded});
        }
        // 1.3.3: o FOV de editor da câmara (o mira interpola-o em Play — o
        // restore repõe-no: sair a MIRAR não deixa a câmara fechada)
        if (const CameraComp* cam = scene.components().cameras().find(h)) {
            out.cameras.push_back(Cam{h, cam->fovY});
        }
        // 1.3.4: o HP de editor (o TIC volta CHEIO ao sair — o runtime
        // hp/birthPos/dead morre com o Play; o healthPlayStep volta a
        // encher no PRÓXIMO Play)
        if (const HealthComp* hc = scene.components().healths().find(h)) {
            out.healths.push_back(Hps{h, hc->hp});
        }
        // 0.8.0: elementos de UI (animáveis pelo AnimationPlayer em Play)
        if (const UiCanvas* ui = scene.components().uiCanvases().find(h)) {
            for (size_t i = 0; i < ui->elements.size(); ++i) {
                const UiElement& e = ui->elements[i];
                Ui r{};
                r.h = h;
                r.index = static_cast<i32>(i);
                r.ox = e.ox;
                r.oy = e.oy;
                for (int c = 0; c < 4; ++c) {
                    r.color[c] = e.color[c];
                }
                out.uiElems.push_back(r);
            }
        }
    });
    out.captured = true;
}

// SAIR do Play: repõe a pose de editor e descarta a simulação. TICs mortos
// ou sem o componente são saltados (nunca crasha).
inline void playSnapshotRestore(Scene& scene, const PlaySnapshot& snap) {
    if (!snap.captured) {
        return;   // Play nunca abriu — nada a restaurar
    }
    // 1.2.5 (ADR-003): PRIMEIRO o active — o soft-destroy da V.ONI em Play
    // desligou TICs que o editor tinha ATIVOS; eles voltam a ATIVAR (com o
    // visible de editor) ANTES das poses — os loops abaixo usam Scene::get,
    // que NÃO devolve inativos (o revive é o único caminho)
    for (const PlaySnapshot::Act& rec : snap.actives) {
        if (Tic* t = scene.revive(rec.h)) {
            t->visible = rec.visible;
        }
    }
    for (const PlaySnapshot::Tf& rec : snap.transforms) {
        Tic* t = scene.get(rec.h);
        if (!t || !t->active) {
            continue;   // destruído durante o Play → saltado
        }
        if (Transform3D* tr = scene.components().transforms().find(rec.h)) {
            tr->pos = rec.pos;
            tr->rot = rec.rot;
            tr->scale = rec.scale;
            tr->updateWorld();   // cache do TRS de volta à pose de editor
            tr->worldDirty = false;
        }
    }
    for (const PlaySnapshot::Body& rec : snap.bodies) {
        Tic* t = scene.get(rec.h);
        if (!t || !t->active) {
            continue;
        }
        if (BodyComp* b = scene.components().bodies().find(rec.h)) {
            b->velocity = rec.velocity;
            b->grounded = rec.grounded;
            // 1.2.8 (ADR-011): o estado do BALANÇO morre no restore (o pos
            // já voltou ao de editor; o 1.º tick do próximo Play volta a
            // capturar o repouso — sem isto o offset pendurado da sessão
            // passada puxava o pos DEPOIS do restore)
            b->swayInit = false;
            b->swayOff = Vec3{0.0f, 0.0f, 0.0f};
            b->swayVel = Vec3{0.0f, 0.0f, 0.0f};
            b->swayRest = Vec3{0.0f, 0.0f, 0.0f};
        }
    }
    // 0.8.0: elementos de UI de volta à pose de editor (índice fora do
    // intervalo = canvas mudou durante o Play → saltado, nunca crasha)
    for (const PlaySnapshot::Ui& rec : snap.uiElems) {
        Tic* t = scene.get(rec.h);
        if (!t || !t->active) {
            continue;
        }
        if (UiCanvas* ui = scene.components().uiCanvases().find(rec.h)) {
            if (rec.index >= 0 &&
                static_cast<size_t>(rec.index) < ui->elements.size()) {
                UiElement& e = ui->elements[static_cast<size_t>(rec.index)];
                e.ox = rec.ox;
                e.oy = rec.oy;
                for (int c = 0; c < 4; ++c) {
                    e.color[c] = rec.color[c];
                }
            }
        }
    }
    // 1.3.3 (a linha TPS): o FOV das câmaras de volta ao de editor (o
    // mira escreveu-o em Play — a sandbox repõe; sair a MIRAR devolve
    // o FOV de descanso SEM falhar o round-trip do .goni)
    for (const PlaySnapshot::Cam& rec : snap.cameras) {
        Tic* t = scene.get(rec.h);
        if (!t || !t->active) {
            continue;
        }
        if (CameraComp* cam = scene.components().cameras().find(rec.h)) {
            cam->fovY = rec.fovY;
        }
    }
    // 1.3.4 (a linha TPS): o HP de volta ao de ENTRADA (o dano era
    // runtime de Play — o editor nunca herda o alvo morto; o runtime
    // morto/birthPos reseta AQUI para o próximo Play nascer limpo)
    for (const PlaySnapshot::Hps& rec : snap.healths) {
        Tic* t = scene.get(rec.h);
        if (!t) {
            continue;   // destruído em Play → saltado (o padrão da Tf)
        }
        if (HealthComp* hc = scene.components().healths().find(rec.h)) {
            hc->hp = rec.hp;
            hc->dead = false;
            hc->diedPending = false;
            hc->respawnLeft = 0.0f;
            hc->birthSet = false;   // o próximo Play volta a capturar
        }
    }
}

} // namespace vv
