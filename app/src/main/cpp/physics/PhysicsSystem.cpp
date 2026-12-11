// physics/PhysicsSystem.cpp — física core da F4 (Character slide, Rigid
// primitivo, repel). Construída sobre as primitivas puras de physics/Shapes.
#include "physics/PhysicsSystem.h"
#include "components/BodyComp.h"
#include "components/Collider.h"   // 1.2.6 (ADR-001): os colisores do TIC
#include "components/TouchControls.h"
#include "components/WindTIC.h"    // 1.2.8 (ADR-011): o vento como campo
#include "components/WaterComp.h"   // 1.2.9 (ADR-006): a flutuação
#include "physics/InputSource.h"
#include "components/InputMap.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "render/TerrainMesh.h"   // fase/terreno T4: terrainWorldHeight
#include <cmath>

namespace vv {
namespace phys {

namespace {

constexpr f32 kMinDim        = 0.01f;  // dimensão mínima de forma (defesa)
constexpr f32 kGroundNormalY = 0.6f;   // normal com y>0.6 conta como chão
constexpr f32 kMaxFallSpeed  = 60.0f;  // teto de queda (defesa)
// 1 + extra para cantos (spec F4-B): um tick pode tocar CHÃO + PAREDE em
// sequência (diagonal) — cada contacto consome uma iteração a remover a
// componente normal; 4 deixa o tangencial livre no pior caso comum. Bounded:
// cada iteração só remove componentes — sobras descartadas, nunca atravessa.
constexpr u32 kSlideIters    = 4;
constexpr f32 kContactSkin   = 1e-4f;  // pele de contacto: sai 0,1 mm além da
                                       // superfície — impede que o arredondamento
                                       // flutuante re-dispare o contacto a toi=0
                                       // e consuma as iterações do slide

f32 maxComp(const Vec3& v) {
    f32 m = v.x > v.y ? v.x : v.y;
    return m > v.z ? m : v.z;
}

}   // namespace (as funções-membro PÚBLICAS vivem no vv::phys — não aqui)

// Deriva a forma de MUNDO a partir do BodyComp (local) + Transform3D.
// 1.2.6: PÚBLICA (PhysicsSystem::deriveBody) — o raycast da V.ONI deriva
// IGUAL à física (uma fonte de verdade).
WorldBody PhysicsSystem::deriveBody(const BodyComp& bc, const Transform3D& tr,
                                   Handle owner) {
    WorldBody w;
    w.owner = owner;
    w.type = bc.type;
    w.ticPos = tr.pos;
    w.velocity = bc.velocity;
    w.grounded = bc.grounded;
    w.restitution = bc.restitution;   // 1.2.6 (P2): o reflexo do corpo

    const Quat& q = tr.rot;
    const Vec3& s = tr.scale;
    if (const phys::Sphere* sp = std::get_if<phys::Sphere>(&bc.shape)) {
        w.kind = 0;
        w.center = tr.pos + q.rotate(sp->center);
        w.r = sp->r * (maxComp(s) > kMinDim ? maxComp(s) : kMinDim);
    } else if (const phys::OBB* ob = std::get_if<phys::OBB>(&bc.shape)) {
        w.kind = 1;
        w.center = tr.pos + q.rotate(ob->center);
        w.he = Vec3{ob->halfExtents.x * (s.x > kMinDim ? s.x : kMinDim),
                    ob->halfExtents.y * (s.y > kMinDim ? s.y : kMinDim),
                    ob->halfExtents.z * (s.z > kMinDim ? s.z : kMinDim)};
        w.rot = q * ob->rot;
    } else if (const phys::Capsule* cp = std::get_if<phys::Capsule>(&bc.shape)) {
        w.kind = 2;
        w.center = tr.pos + q.rotate(cp->center);
        const f32 sxz = s.x > s.z ? s.x : s.z;
        w.r = cp->radius * (sxz > kMinDim ? sxz : kMinDim);
        w.hh = cp->halfHeight * (s.y > kMinDim ? s.y : kMinDim);
        const Vec3 axis = q.rotate(Vec3{0.0f, 1.0f, 0.0f});   // eixo Y LOCAL
        w.segA = w.center - axis * w.hh;
        w.segB = w.center + axis * w.hh;
    } else {   // AABB → caixa alinhada ao mundo (rotação do TIC ignorada)
        const phys::AABB* bx = std::get_if<phys::AABB>(&bc.shape);
        w.kind = 1;
        const Vec3 c = bx ? (bx->min + bx->max) * 0.5f : Vec3{0, 0, 0};
        const Vec3 ext = bx ? (bx->max - bx->min) * 0.5f : Vec3{0.5f, 0.5f, 0.5f};
        w.center = tr.pos + Vec3{c.x * s.x, c.y * s.y, c.z * s.z};
        w.he = Vec3{ext.x * s.x, ext.y * s.y, ext.z * s.z};
        w.rot = Quat::identity();
    }
    return w;
}

// MTD capsule↔capsule com eixos ARBITRÁRIOS (Shapes assume Y; aqui o mundo
// pode ter cápsulas rodadas — usa segSegClosest diretamente).
namespace {

Contact capCapMTD(const WorldBody& a, const WorldBody& b) {
    Contact out;
    Vec3 p1, p2;
    segSegClosest(phys::Segment{a.segA, a.segB}, phys::Segment{b.segA, b.segB},
                  p1, p2);
    const Vec3 d = p1 - p2;
    const f32 dist = length(d);
    const f32 rr = a.r + b.r;
    if (dist > rr) {
        out.separation = dist - rr;
        return out;
    }
    out.hit = true;
    out.depth = rr - dist;
    out.normal = dist > 1e-9f ? d * (1.0f / dist) : Vec3{0, 1, 0};
    return out;
}

// MTD sphere↔capsule com eixo arbitrário da cápsula.
Contact sphCapMTD(const WorldBody& s, const WorldBody& c) {
    Contact out;
    const Vec3 cp = closestPointOnSegment(c.segA, c.segB, s.center);
    const Vec3 d = s.center - cp;
    const f32 dist = length(d);
    const f32 rr = s.r + c.r;
    if (dist > rr) {
        out.separation = dist - rr;
        return out;
    }
    out.hit = true;
    out.depth = rr - dist;
    out.normal = dist > 1e-9f ? d * (1.0f / dist) : Vec3{0, 1, 0};
    return out;
}

}   // namespace (a shapeBody é-membro — volta ao vv::phys)

// 1.2.6 (ADR-001 P1): o Collider (local) → WorldBody — a MESMA matemática do
// deriveBody, forma a forma (Box = AABB alinhado ao mundo, como o legado;
// OBB leva a rotação do shape composta com a do TIC). PÚBLICA
// (PhysicsSystem::shapeBody) para o raycast da V.ONI.
WorldBody PhysicsSystem::shapeBody(const ColliderComp::Shape& s,
                                    const Transform3D& tr, Handle owner,
                                    BodyType type, f32 restitution) {
    WorldBody w;
    w.owner = owner;
    w.type = type;
    w.ticPos = tr.pos;
    w.restitution = restitution;
    const Quat& q = tr.rot;
    const Vec3& sc = tr.scale;
    switch (s.form) {
        case ColliderComp::Form::Sphere: {
            w.kind = 0;
            w.center = tr.pos + q.rotate(s.center);
            w.r = s.radius * (maxComp(sc) > kMinDim ? maxComp(sc) : kMinDim);
            break;
        }
        case ColliderComp::Form::Capsule: {
            w.kind = 2;
            w.center = tr.pos + q.rotate(s.center);
            const f32 sxz = sc.x > sc.z ? sc.x : sc.z;
            w.r = s.radius * (sxz > kMinDim ? sxz : kMinDim);
            w.hh = s.halfHeight * (sc.y > kMinDim ? sc.y : kMinDim);
            const Vec3 axis = q.rotate(Vec3{0.0f, 1.0f, 0.0f});
            w.segA = w.center - axis * w.hh;
            w.segB = w.center + axis * w.hh;
            break;
        }
        case ColliderComp::Form::OBB: {
            w.kind = 1;
            w.center = tr.pos + q.rotate(s.center);
            w.he = Vec3{s.halfExtents.x * (sc.x > kMinDim ? sc.x : kMinDim),
                        s.halfExtents.y * (sc.y > kMinDim ? sc.y : kMinDim),
                        s.halfExtents.z * (sc.z > kMinDim ? sc.z : kMinDim)};
            w.rot = q * s.rot;
            break;
        }
        case ColliderComp::Form::Box:
        default: {
            w.kind = 1;
            w.center = tr.pos + Vec3{s.center.x * sc.x, s.center.y * sc.y,
                                      s.center.z * sc.z};
            w.he = Vec3{s.halfExtents.x * (sc.x > kMinDim ? sc.x : kMinDim),
                        s.halfExtents.y * (sc.y > kMinDim ? sc.y : kMinDim),
                        s.halfExtents.z * (sc.z > kMinDim ? sc.z : kMinDim)};
            w.rot = Quat::identity();
            break;
        }
    }
    return w;
}

namespace {

// 1.2.6 (ADR-001 P3): OVERLAP exato (bool) entre WorldBodies — as
// primitivas puras de Shapes (closest-point); SEM resposta física (é o
// teste dos TRIGGERS e do raycast futuro). O mover CAIXA (raro) testa por
// ponto (a.r==0) — os movers normais são esfera/cápsula.
bool overlapBodies(const WorldBody& a, const WorldBody& b) {
    const Vec3 aA = a.kind == 0 ? a.center : a.segA;
    const Vec3 aB = a.kind == 0 ? a.center : a.segB;
    if (a.kind == 1) {   // mover caixa: o CENTRO dentro do alvo (aprox.)
        if (b.kind == 1) {
            return pointObbSDF(phys::OBB{b.center, b.he, b.rot}, a.center) <=
                   0.0f;
        }
        const Vec3 cp = closestPointOnSegment(b.kind == 0 ? b.center : b.segA,
                                              b.kind == 0 ? b.center : b.segB,
                                              a.center);
        return length(cp - a.center) <= b.r;
    }
    if (b.kind == 1) {   // alvo caixa: segmento↔caixa, dist ≤ raio
        Vec3 ps, pb;
        segBoxClosest(phys::Segment{aA, aB}, b.center, b.he, b.rot, ps, pb);
        return length(ps - pb) <= a.r;
    }
    if (b.kind == 0) {   // alvo esfera
        const Vec3 cp = closestPointOnSegment(aA, aB, b.center);
        return length(cp - b.center) <= a.r + b.r;
    }
    // alvo cápsula
    Vec3 p1, p2;
    segSegClosest(phys::Segment{aA, aB}, phys::Segment{b.segA, b.segB}, p1, p2);
    return length(p1 - p2) <= a.r + b.r;
}

// 1.2.6 (P3): os owners tocados → o evento hit() do MOVER (o nome do último
// tocado no tick — o contacto final do slide é o relevante).
void recordHits(Scene& scene, const std::vector<Handle>& touched,
                BodyComp* bc) {
    if (!bc || touched.empty()) {
        return;
    }
    for (const Handle h : touched) {
        if (Tic* t = scene.get(h)) {
            bc->lastHitName = t->name;
            bc->hitPending = true;
        }
    }
}

} // namespace

void PhysicsSystem::translate(WorldBody& b, const Vec3& v) {
    b.ticPos = b.ticPos + v;
    b.center = b.center + v;
    b.segA = b.segA + v;
    b.segB = b.segB + v;
}

SweepResult PhysicsSystem::sweepVariant(const WorldBody& a, const Vec3& delta,
                                        const WorldBody& b) const {
    // contínuo contra CAIXAS (alvo típico: Static OBB/AABB)
    if (b.kind == 1) {
        if (a.kind == 0) {
            return sweepSegBox(phys::Segment{a.center, a.center}, a.r, delta,
                               b.center, b.he, b.rot);
        }
        if (a.kind == 2) {
            return sweepSegBox(phys::Segment{a.segA, a.segB}, a.r, delta,
                               b.center, b.he, b.rot);
        }
        return {};   // mover-caixa não existe nos presets da F4
    }

    // alvo ESFERA: sweep contínuo (bloqueia sem penetrar — Rigids/bolas)
    if (b.kind == 0) {
        if (a.kind == 0) {
            return sweepSegSphere(phys::Segment{a.center, a.center}, a.r, delta,
                                  b.center, b.r);
        }
        if (a.kind == 2) {
            return sweepSegSphere(phys::Segment{a.segA, a.segB}, a.r, delta,
                                  b.center, b.r);
        }
        return {};
    }

    // alvos CÁPSULA: depenetração discreta (Characters encostados — o repel
    // resolve a sobreposição; sem túnel relevante a velocidades de input)
    Contact ct;
    if (a.kind == 0 && b.kind == 2) {
        ct = sphCapMTD(a, b);
    } else {   // capsule ↔ capsule
        ct = capCapMTD(a, b);
    }
    SweepResult r;
    if (ct.hit) {
        r.hit = true;
        r.toi = 0.0f;
        r.depth = ct.depth;
        r.normal = ct.normal;
    }
    return r;
}

void PhysicsSystem::moveBody(WorldBody& a, const Vec3& delta,
                             std::vector<WorldBody>& all, bool hitStatics,
                             bool hitCharacters, bool hitRigids,
                             std::vector<Handle>* touched) {
    Vec3 remaining = delta;
    a.grounded = false;
    for (u32 iter = 0; iter < kSlideIters; ++iter) {
        SweepResult best;
        Handle bestOwner{};
        for (const WorldBody& ob : all) {
            if (ob.owner == a.owner) {
                continue;
            }
            const bool allowed = (ob.type == BodyType::Static && hitStatics) ||
                                 (ob.type == BodyType::Character && hitCharacters) ||
                                 (ob.type == BodyType::Rigid && hitRigids);
            if (!allowed) {
                continue;
            }
            const SweepResult r = sweepVariant(a, remaining, ob);
            if (r.hit && (!best.hit || r.toi < best.toi)) {
                best = r;
                bestOwner = ob.owner;
            }
        }
        if (!best.hit) {
            translate(a, remaining);
            return;
        }
        contacts_++;
        if (touched) {   // 1.2.6 (P3): o evento hit() da V.ONI
            touched->push_back(bestOwner);
        }
        // 1.2.6 (P2): RESTITUIÇÃO — reflete a componente normal da
        // VELOCIDADE (o delta do tick continua em slide). Só acima do
        // limiar (anti-jitter: abaixo dele o corpo assenta como sempre).
        if (a.restitution > 0.0f) {
            const f32 into0 = -(dot(a.velocity, best.normal));
            if (into0 > BodyComp::kRestitutionMinSpeed) {
                a.velocity = a.velocity +
                             best.normal * ((1.0f + a.restitution) * into0);
            }
        }
        if (best.toi > 0.0f) {
            translate(a, remaining * best.toi);
            remaining = remaining * (1.0f - best.toi);
            // aterra exatamente na superfície: dá a pele para o próximo
            // passo tangencial não re-disparar o contacto discreto
            translate(a, best.normal * kContactSkin);
        } else if (best.depth > -kContactSkin) {
            // sobreposto (toi=0): depenetra + pele
            translate(a, best.normal * (best.depth + kContactSkin));
        }
        // slide: remove a componente normal, mantém a tangencial
        const f32 into = dot(remaining, best.normal);
        if (into < 0.0f) {
            remaining = remaining - best.normal * into;
        }
        if (best.normal.y > kGroundNormalY) {
            a.grounded = true;
        }
    }
    // sobras descartadas após 2 iterações (canto) — nunca atravessa
}

void PhysicsSystem::tick(Scene& scene, f32 dt) {
    if (!enabled || dt <= 0.0f) {
        return;
    }
    contacts_ = 0;
    ComponentStore& store = scene.components();

    // 1.2.8 (ADR-011) — O VENTO COMO CAMPO: o 1.º WindTIC ATIVO da cena
    // manda (o MESMO critério das partículas — um vento só) e o RELÓGIO
    // do campo avança 1×dt por tick (o windForce da V.ONI lê o MESMO
    // relógio). SEM WindTIC: as forças abaixo pulam TODAS — o caminho de
    // sempre byte a byte (o if do perfil é o guarda do custo: nenhum
    // perfil, zero trabalho).
    windTime += dt;
    const WindTIC* windTic = nullptr;
    {
        auto& ws = store.winds();
        for (u32 i = 0; i < ws.size(); ++i) {
            const Tic* t = scene.get(ws.owner(i));
            if (t && t->active && ws.at(i).active) {
                windTic = &ws.at(i);
                break;
            }
        }
    }
    // o arrasto do Rigid: converge à velocidade do VENTO (a leitura
    // ESTÁVEL do «força = windAt × área × arrasto / massa» do ADR: com
    // v→vento a força morre — o corpo NUNCA ultrapassa o vento; sem o
    // termo −v o vento constante acelerava o corpo PARA SEMPRE)
    auto windDragRigid = [&](WorldBody& w, const BodyComp& bc) {
        const WindProfileData& p =
            kWindProfiles[static_cast<u8>(bc.windProfile)];
        f32 area = p.area;
        if (bc.windProfile == WindProfile::Bola) {
            area = 3.1415927f * w.r * w.r;   // π·r² (a frente REAL da bola)
        }
        const f32 k = p.drag * area / p.massS;   // 1/s
        if (k <= 0.0f) {
            return;
        }
        const Vec3 wind = windAt(*windTic, w.center, windTime);
        f32 f = k * dt;
        if (f > 1.0f) {
            f = 1.0f;   // a defesa do passo (a convergência nunca salta)
        }
        w.velocity.x += (wind.x - w.velocity.x) * f;
        w.velocity.y += (wind.y - w.velocity.y) * f;
        w.velocity.z += (wind.z - w.velocity.z) * f;
    };
    // o BALANÇO (folha/árvore): a mola amortecida para o repouso — o
    // corpo/cluster INTEIRO abana (a honesta do ADR). O vento lê-se NO
    // REPOUSO (a âncora estável — nunca no pos em curso, a lição do
    // grab-lock 0.7.9) e a frequência CLAMPA ao passo (a defesa de
    // sempre do ADR: a mola de freq alta treme no passo fixo)
    auto windSway = [&](Transform3D& tr, BodyComp& bc) {
        if (!bc.swayInit) {
            bc.swayRest = tr.pos;
            bc.swayInit = true;
        }
        const WindProfileData& p =
            kWindProfiles[static_cast<u8>(bc.windProfile)];
        const Vec3 wind = windAt(*windTic, bc.swayRest, windTime);
        const Vec3 f = wind * (p.drag * p.area / p.massS) * p.swayA;
        f32 omega = 6.2831853f * p.swayF;
        if (omega * dt > 0.45f) {
            omega = 0.45f / dt;
        }
        const f32 k = omega * omega;
        const f32 c = 2.0f * p.swayD * omega;
        // semi-implícito (a velocidade primeiro — o Euler nu treme)
        bc.swayVel.x += (f.x - k * bc.swayOff.x - c * bc.swayVel.x) * dt;
        bc.swayVel.y += (f.y - k * bc.swayOff.y - c * bc.swayVel.y) * dt;
        bc.swayVel.z += (f.z - k * bc.swayOff.z - c * bc.swayVel.z) * dt;
        bc.swayOff.x += bc.swayVel.x * dt;
        bc.swayOff.y += bc.swayVel.y * dt;
        bc.swayOff.z += bc.swayVel.z * dt;
        tr.pos = bc.swayRest + bc.swayOff;
        tr.worldDirty = true;
        tr.updateWorld();
    };

    // fase/terreno T4 — OS TERRENOS ATIVOS da cena (o heightfield de
    // repouso: um corpo por BAIXO da superfície no (x,z) dele sobe até ela
    // e fica grounded — a resolução VERTICAL; o sweep LATERAL contra a
    // encosta fica documentado como limite honesto no RELATORIO-TERRENO)
    struct TerrainGround {
        const TerrainComp* tc;
        const Transform3D* tr;
    };
    std::vector<TerrainGround> grounds;
    {
        auto& ts = store.terrains();
        for (u32 i = 0; i < ts.size(); ++i) {
            const Handle oh = ts.owner(i);
            Tic* t = scene.get(oh);
            const TerrainComp& tc = ts.at(i);
            const Transform3D* tr = store.transforms().find(oh);
            if (!t || !t->active || !t->visible || !tc.active || !tr) {
                continue;
            }
            grounds.push_back({&tc, tr});
        }
    }
    // o repouso: o ponto MAIS BAIXO do corpo contra a superfície do (x,z)
    auto terrainRest = [&](WorldBody& w) {
        for (const TerrainGround& g : grounds) {
            const f32 bottomXZ[3] = {w.center.x, 0.0f, w.center.z};
            (void)bottomXZ;
            // o MAIS BAIXO do corpo (esfera: centro−r; cápsula: a base do
            // segmento−r; caixa: centro−he.y — aproximação honesta vertical)
            f32 bottomY = w.center.y - w.r;
            if (w.kind == 2 && w.hh > 0.0f) {
                bottomY = std::min(w.segA.y, w.segB.y) - w.r;
            } else if (w.kind == 1) {
                bottomY = w.center.y - w.he.y;
            }
            const f32 th = terrain::terrainWorldHeight(
                *g.tc, *g.tr, w.center.x, w.center.z);
            if (th < -1e29f || bottomY >= th) {
                continue;
            }
            // sobe até à superfície + fica grounded (a velocidade vertical
            // morre no choão do terreno — o MESMO contrato do chão estático)
            const f32 lift = th - bottomY;
            w.ticPos.y += lift;
            w.center.y += lift;
            if (w.kind == 2) {
                w.segA.y += lift;
                w.segB.y += lift;
            }
            if (w.velocity.y < 0.0f) {
                w.velocity.y = 0.0f;
            }
            w.grounded = true;
        }
    };

    // 1.2.9 (ADR-006) — AS ÁGUAS ATIVAS da cena (a FLUTUAÇÃO do Rigid):
    // a pegada é a do render (a translação + |escala| XZ do TIC — a água
    // é SEMPRE horizontal, o nível SIMPLES) e a superfície é a MESMA
    // waveHeightAt do VS (a física e o visual NUNCA divergem — a auditoria
    // §4). O relógio é o windTime DESTE tick (o mesmo das ondas do VS).
    struct WaterArea {
        const WaterComp* wc;
        f32 originY;
        f32 halfX;
        f32 halfZ;
        f32 ox;
        f32 oz;
    };
    std::vector<WaterArea> aguas;
    {
        auto& wsx = store.waters();
        for (u32 i = 0; i < wsx.size(); ++i) {
            const Handle oh = wsx.owner(i);
            Tic* t = scene.get(oh);
            const WaterComp& wc = wsx.at(i);
            const Transform3D* tr = store.transforms().find(oh);
            if (!t || !t->active || !t->visible || !wc.active || !tr) {
                continue;
            }
            f32 hx = tr->scale.x >= 0.0f ? tr->scale.x : -tr->scale.x;
            f32 hz = tr->scale.z >= 0.0f ? tr->scale.z : -tr->scale.z;
            aguas.push_back({&wc, tr->pos.y, hx, hz, tr->pos.x, tr->pos.z});
        }
    }
    // A FLUTUAÇÃO (a auditoria §4.3: empuxo proporcional à submersão +
    // damping vertical + uma fração de arrasto horizontal — as
    // CONSTANTES são estimativas a calibrar no C33 com o bench, como
    // manda a auditoria; nada de números inventados como medição):
    //   kEmpuxo  2.5 — a submersão total empurra 2.5×g para cima (o
    //                   equilíbrio do corpo médio fica a 40% mergulhado)
    //   kDampV   3.0/s — o amortecimento vertical dentro de água
    //   kDragH   1.5/s — o arrasto horizontal dentro de água
    constexpr f32 kEmpuxo = 2.5f;
    constexpr f32 kAguaDampV = 3.0f;
    constexpr f32 kAguaDragH = 1.5f;
    // a direção do vento do tick (a MESMA do campo — as ondas viajam nela)
    const f32 windDirNow[3] = {
        windTic ? windTic->windDirection[0] : 1.0f,
        windTic ? windTic->windDirection[1] : 0.0f,
        windTic ? windTic->windDirection[2] : 0.0f,
    };
    auto aguaFlutua = [&](WorldBody& w) {
        for (const WaterArea& wa : aguas) {
            // DENTRO da pegada XZ? (a MESMA leitura do render)
            if (w.center.x < wa.ox - wa.halfX || w.center.x > wa.ox + wa.halfX ||
                w.center.z < wa.oz - wa.halfZ || w.center.z > wa.oz + wa.halfZ) {
                continue;
            }
            const f32 surf = agua::surfaceAt(*wa.wc, wa.originY, w.center.x,
                                             w.center.z, windTime, windDirNow);
            // a SUBMERSÃO: (superfície − centro) / a ALTURA do corpo — 0
            // fora de água, 1 totalmente mergulhado (o clamp honesto)
            f32 bodyH = w.r * 2.0f;
            if (w.kind == 2 && w.hh > 0.0f) {
                bodyH = w.hh * 2.0f + w.r * 2.0f;
            } else if (w.kind == 1) {
                bodyH = w.he.y * 2.0f;
            }
            if (bodyH < kMinDim) {
                bodyH = kMinDim;
            }
            f32 sub = (surf - w.center.y) / bodyH;
            if (sub <= 0.0f) {
                continue;   // à tona ou fora — nada (byte a byte)
            }
            if (sub > 1.0f) {
                sub = 1.0f;
            }
            // o EMPUXO (para cima, proporcional à submersão)
            w.velocity.y += gravity * kEmpuxo * sub * dt;
            // o DAMPING vertical (a água engole a queda)
            f32 k = kAguaDampV * sub * dt;
            if (k > 1.0f) {
                k = 1.0f;
            }
            w.velocity.y -= w.velocity.y * k;
            // o ARRASTO horizontal (uma fração — a água trava o nado)
            f32 kh = kAguaDragH * sub * dt;
            if (kh > 1.0f) {
                kh = 1.0f;
            }
            w.velocity.x -= w.velocity.x * kh;
            w.velocity.z -= w.velocity.z * kh;
            w.grounded = false;   // na água não há chão
        }
    };

    // 1. coleta corpos ativos com transform
    // 1.2.6 (ADR-001 P1/P3): o COLLIDER do TIC manda na forma — "o BodyComp
    // passa a usar os colisores do TIC": o 1.º SÓLIDO é a forma do corpo; os
    // SÓLIDOS EXTRA viram alvos estáticos (o skip por owner do moveBody
    // protege o self); os TRIGGERS nunca entram na resposta física — só na
    // pass de overlap (abaixo). SEM Collider: o caminho de sempre, byte a
    // byte (a migração é o default).
    std::vector<WorldBody> bodies;
    std::vector<BodyComp*> comps;      // nullptr = alvo só-Collider (sem BC)
    std::vector<Transform3D*> transforms;
    std::vector<WorldBody> triggers;   // os shapes trigger (P3)
    std::vector<std::string> trigNames;
    bodies.reserve(store.bodies().size() + store.colliders().size());
    comps.reserve(store.bodies().size() + store.colliders().size());
    transforms.reserve(store.bodies().size() + store.colliders().size());
    auto& bstore = store.bodies();
    for (u32 i = 0; i < bstore.size(); ++i) {
        const Handle oh = bstore.owner(i);
        Tic* t = scene.get(oh);
        Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        BodyComp& bc = bstore.at(i);
        const ColliderComp* col = store.colliders().find(oh);
        if (col && col->firstSolid()) {
            // o corpo USA os colisores (a forma de sempre é substituída)
            const ColliderComp::Shape* first = col->firstSolid();
            bool firstDone = false;
            for (const ColliderComp::Shape& sh : col->shapes) {
                if (sh.trigger) {
                    triggers.push_back(shapeBody(
                        sh, *tr, oh, BodyType::Static, 0.0f));
                    trigNames.push_back(t->name);
                    continue;
                }
                const BodyType bt =
                    (!firstDone && &sh == first)
                        ? bc.type
                        : BodyType::Static;   // extras = alvos
                bodies.push_back(shapeBody(sh, *tr, oh, bt,
                                                &sh == first ? bc.restitution
                                                             : 0.0f));
                if (&sh == first) {
                    bodies.back().velocity = bc.velocity;
                    bodies.back().grounded = bc.grounded;
                    comps.push_back(&bc);
                    transforms.push_back(tr);
                    firstDone = true;
                } else {
                    comps.push_back(nullptr);
                    transforms.push_back(nullptr);
                }
            }
            continue;
        }
        bodies.push_back(deriveBody(bc, *tr, oh));
        comps.push_back(&bc);
        transforms.push_back(tr);
    }
    // TICs SÓ com Collider (sem BodyComp): alvos estáticos + triggers
    auto& cstore = store.colliders();
    for (u32 i = 0; i < cstore.size(); ++i) {
        const Handle oh = cstore.owner(i);
        if (store.bodies().find(oh)) {
            continue;   // já tratado no ciclo de cima
        }
        Tic* t = scene.get(oh);
        Transform3D* tr = store.transforms().find(oh);
        if (!t || !t->active || !tr) {
            continue;
        }
        for (const ColliderComp::Shape& sh : cstore.at(i).shapes) {
            if (sh.trigger) {
                triggers.push_back(shapeBody(sh, *tr, oh,
                                                  BodyType::Static, 0.0f));
                trigNames.push_back(t->name);
            } else {
                bodies.push_back(shapeBody(sh, *tr, oh,
                                                BodyType::Static, 0.0f));
                comps.push_back(nullptr);
                transforms.push_back(nullptr);
            }
        }
    }

    // write-back: pos + dirty + world imediato + estado runtime
    auto writeBack = [&](const WorldBody& w) {
        for (size_t i = 0; i < bodies.size(); ++i) {
            if (bodies[i].owner == w.owner) {
                Transform3D* tr = transforms[i];
                BodyComp* bc = comps[i];
                tr->pos = w.ticPos;
                tr->worldDirty = true;      // invalida o cache (spec F4-B.7)
                tr->updateWorld();          // refresca já (sem lag visual)
                bc->velocity = w.velocity;
                bc->grounded = w.grounded;
                return;
            }
        }
    };

    // 2. RIGID: gravidade + sweep/slide contra Static (colisão primitiva;
    //    SEM stacking/resting — PLACEHOLDER documentado)
    std::vector<Handle> touched;   // 1.2.6 (P3): os toques do mover (hit())
    for (size_t bi = 0; bi < bodies.size(); ++bi) {
        WorldBody& w = bodies[bi];
        if (w.type != BodyType::Rigid) {
            continue;
        }
        w.velocity.y -= gravity * dt;
        if (w.velocity.y < -kMaxFallSpeed) {
            w.velocity.y = -kMaxFallSpeed;
        }
        // 1.2.8 (ADR-011): o VENTO sobre o Rigid com perfil (a folha é
        // leve e voa; a bola deriva pouco — π·r²; nenhum = byte a byte)
        if (windTic && comps[bi] &&
            comps[bi]->windProfile != WindProfile::Nenhum) {
            windDragRigid(w, *comps[bi]);
        }
        // 1.2.9 (ADR-006): A FLUTUAÇÃO — o Rigid dentro da água leva o
        // empuxo da MESMA onda do VS (sem água na cena: o vetor VAZIO
        // salta o loop — byte a byte; o custo é o guarda de sempre)
        if (aguas.size() > 0) {
            aguaFlutua(w);
        }
        touched.clear();
        moveBody(w, w.velocity * dt, bodies, true, false, false, &touched);
        recordHits(scene, touched, comps[bi]);
        if (w.grounded) {
            if (w.velocity.y < 0.0f) {
                w.velocity.y = 0.0f;   // assente: sem acumular gravidade
            }
            const f32 k = 1.0f - rigidDamping * dt;   // desliza e abranda
            w.velocity.x *= k > 0.0f ? k : 0.0f;
            w.velocity.z *= k > 0.0f ? k : 0.0f;
        }
        terrainRest(w);   // fase/terreno T4: o chão do heightfield
        writeBack(w);
    }

    // 3. CHARACTER: input → velocidade; gravidade; sweep+slide vs
    //    Static+Character (Rigid entra como obstáculo no passo 8 da F4-C)
    for (size_t bi = 0; bi < bodies.size(); ++bi) {
        WorldBody& w = bodies[bi];
        if (w.type != BodyType::Character) {
            continue;
        }
        Vec2 ax{0.0f, 0.0f};
        bool wantsJump = false;
        if (InputMap* im = store.inputMaps().find(w.owner)) {
            // fonte explícita OU o TouchControls IRMÃO do mesmo TIC (F4-D);
            // resolvido de novo a cada tick — fonte destruída nunca pendura
            const InputSource* src = im->source;
            if (!src) {
                src = store.touchControls().find(w.owner);
            }
            if (src) {
                ax = src->axis();
                wantsJump = src->action("jump");
            }
            // sem fonte → o TIC não recebe input (fica parado, só gravidade)
        }
        // 1.3.1 (a linha TPS — AUDITORIA-TPS §2): OS PARÂMETROS POR CORPO.
        // Um BodyComp default reproduz o COMPORTAMENTO DE SEMPRE (os
        // globais + o overwrite instantâneo + o salto só no chão).
        BodyComp* bc131 = comps[bi];
        const f32 speed131 =
            bc131 ? (bc131->speed > 0.0f ? bc131->speed : charSpeed) : charSpeed;
        const f32 jumpSpd131 = bc131 ? bc131->jumpSpeed : jumpSpeed;
        const f32 grav131 = bc131 ? bc131->gravity : gravity;
        const f32 accel131 = bc131 ? bc131->accel : 0.0f;
        const f32 fric131 = bc131 ? bc131->friction : 0.0f;
        const f32 airC131 =
            bc131 ? (bc131->airControl < 0.0f ? 0.0f
                     : bc131->airControl > 1.0f ? 1.0f : bc131->airControl)
                  : 1.0f;
        const f32 step131 =
            bc131 ? (bc131->stepOffset > 0.0f ? bc131->stepOffset : 0.0f) : 0.0f;
        const f32 coyote131 =
            bc131 ? (bc131->coyoteTime > 0.0f ? bc131->coyoteTime : 0.0f) : 0.0f;
        const f32 jcut131 =
            bc131 ? (bc131->jumpCut < 0.0f ? 0.0f
                     : bc131->jumpCut > 1.0f ? 1.0f : bc131->jumpCut)
                  : 0.0f;
        const f32 slope131 =
            bc131 ? (bc131->slopeLimit < 0.0f ? 0.0f
                     : bc131->slopeLimit > 90.0f ? 90.0f : bc131->slopeLimit)
                  : 90.0f;
        const Vec3 want = frame.right * ax.x + frame.fwd * ax.y;
        // (a) a ACELERAÇÃO/ATRITO até ao alvo (accel=0 = o overwrite
        // instantâneo de sempre — byte a byte nos corpos default)
        const f32 targetX = want.x * speed131;
        const f32 targetZ = want.z * speed131;
        if (accel131 <= 0.0f) {
            w.velocity.x = targetX;
            w.velocity.z = targetZ;
        } else {
            const f32 rate =
                ((want.x != 0.0f || want.z != 0.0f) ? accel131 : fric131) *
                (w.grounded ? 1.0f : airC131);
            const f32 maxD = rate * dt;
            w.velocity.x = w.velocity.x < targetX
                ? (w.velocity.x + maxD > targetX ? targetX : w.velocity.x + maxD)
                : (w.velocity.x - maxD < targetX ? targetX : w.velocity.x - maxD);
            w.velocity.z = w.velocity.z < targetZ
                ? (w.velocity.z + maxD > targetZ ? targetZ : w.velocity.z + maxD)
                : (w.velocity.z - maxD < targetZ ? targetZ : w.velocity.z - maxD);
        }
        // (b) o COYOTE: a graça do salto após deixar o chão
        if (bc131) {
            if (w.grounded) {
                bc131->coyoteLeft = coyote131;
            } else if (bc131->coyoteLeft > 0.0f) {
                bc131->coyoteLeft -= dt;
                if (bc131->coyoteLeft < 0.0f) {
                    bc131->coyoteLeft = 0.0f;
                }
            }
        }
        const bool canJump = w.grounded || (bc131 && bc131->coyoteLeft > 0.0f);
        if (wantsJump && canJump) {
            w.velocity.y = jumpSpd131;
            if (bc131) {
                bc131->coyoteLeft = 0.0f;   // gastou a graça
            }
        }
        // (c) o SALTO VARIÁVEL: largar o botão CORTA a subida (0 = o
        // salto fixo de sempre)
        if (bc131 && jcut131 > 0.0f) {
            if (bc131->jumpWasDown && !wantsJump && w.velocity.y > 0.0f) {
                w.velocity.y *= (1.0f - jcut131);
            }
            bc131->jumpWasDown = wantsJump;
        }
        w.velocity.y -= grav131 * dt;
        if (w.velocity.y < -kMaxFallSpeed) {
            w.velocity.y = -kMaxFallSpeed;
        }
        // (d) o SLOPE LIMIT contra o heightfield: acima do limite a
        // componente SUBIDA do passo sai (o corpo desliza pelo corte da
        // encosta — o sweep lateral que faltava, AUDITORIA §2); 90 = o
        // repouso vertical de sempre (tudo sobe)
        if (slope131 < 90.0f) {
            f32 hNow = 0.0f, hNext = 0.0f;
            const f32 px = w.velocity.x * dt;
            const f32 pz = w.velocity.z * dt;
            bool hasNow = false, hasNext = false;
            for (const TerrainGround& g : grounds) {
                if (!hasNow) {
                    const f32 h = terrain::terrainWorldHeight(
                        *g.tc, *g.tr, w.center.x, w.center.z);
                    if (h > -1e29f) { hNow = h; hasNow = true; }
                }
                if (!hasNext) {
                    const f32 h = terrain::terrainWorldHeight(
                        *g.tc, *g.tr, w.center.x + px, w.center.z + pz);
                    if (h > -1e29f) { hNext = h; hasNext = true; }
                }
            }
            const f32 dxz = std::sqrt(px * px + pz * pz);
            const f32 limitTan = std::tan(slope131 * 0.017453293f);
            if (hasNow && hasNext && dxz > 1e-6f && limitTan < 1e6f &&
                hNext - hNow > limitTan * dxz) {
                // o gradiente da encosta (a direção da MÁXIMA subida em XZ)
                f32 hx1 = 0.0f, hx2 = 0.0f, hz1 = 0.0f, hz2 = 0.0f;
                bool hasGx = false, hasGz = false;
                for (const TerrainGround& g : grounds) {
                    const f32 e = 0.25f;
                    if (!hasGx) {
                        const f32 a = terrain::terrainWorldHeight(
                            *g.tc, *g.tr, w.center.x - e, w.center.z);
                        const f32 b = terrain::terrainWorldHeight(
                            *g.tc, *g.tr, w.center.x + e, w.center.z);
                        if (a > -1e29f && b > -1e29f) {
                            hx1 = a;
                            hx2 = b;
                            hasGx = true;
                        }
                    }
                    if (!hasGz) {
                        const f32 a = terrain::terrainWorldHeight(
                            *g.tc, *g.tr, w.center.x, w.center.z - e);
                        const f32 b = terrain::terrainWorldHeight(
                            *g.tc, *g.tr, w.center.x, w.center.z + e);
                        if (a > -1e29f && b > -1e29f) {
                            hz1 = a;
                            hz2 = b;
                            hasGz = true;
                        }
                    }
                }
                if (hasGx && hasGz) {
                    Vec3 grad{(hx2 - hx1) / 0.5f, 0.0f, (hz2 - hz1) / 0.5f};
                    const f32 gl = std::sqrt(grad.x * grad.x + grad.z * grad.z);
                    if (gl > 1e-6f) {
                        grad.x /= gl;
                        grad.z /= gl;
                        const f32 up =
                            w.velocity.x * grad.x + w.velocity.z * grad.z;
                        if (up > 0.0f) {
                            w.velocity.x -= grad.x * up;
                            w.velocity.z -= grad.z * up;
                        }
                    }
                }
            }
            // (d2) o DESLIZE da rampa: NO chão com a encosta acima do
            // limite, a gravidade TANGENCIAL puxa para baixo da encosta
            // (a normal do PROBE do tick anterior diz a inclinação)
            if (bc131 && w.grounded) {
                const f32 ny = bc131->groundNormal.y < 0.0f
                    ? 0.0f
                    : (bc131->groundNormal.y > 1.0f ? 1.0f
                                                    : bc131->groundNormal.y);
                const f32 ang = std::acos(ny);
                if (ang > slope131 * 0.017453293f + 1e-3f) {
                    const f32 nxz = std::sqrt(
                        bc131->groundNormal.x * bc131->groundNormal.x +
                        bc131->groundNormal.z * bc131->groundNormal.z);
                    if (nxz > 1e-6f) {
                        const f32 pull = grav131 * std::sin(ang) * dt;
                        w.velocity.x += (bc131->groundNormal.x / nxz) * pull;
                        w.velocity.z += (bc131->groundNormal.z / nxz) * pull;
                    }
                }
            }
        }
        // Rigid entra como OBSTÁCULO (o player não atravessa a bola) — sem
        // transferência de momento: o empurrão na F4 é feito editando a
        // velocity do Rigid no Inspector (colisão primitiva, sem solver)
        touched.clear();
        // (e) o DEGRAU (step offset): o passo horizontal BLOQUEADO tenta
        // de NOVO a partir de +step e assenta de volta (0 = off — o move
        // de sempre, byte a byte)
        if (step131 > 0.0f && w.grounded) {
            const Vec3 start = w.center;
            const Vec3 delta = w.velocity * dt;
            moveBody(w, delta, bodies, true, true, true, &touched);
            const f32 wantXZ = std::sqrt(delta.x * delta.x + delta.z * delta.z);
            const f32 gotA = std::sqrt((w.center.x - start.x) *
                                           (w.center.x - start.x) +
                                       (w.center.z - start.z) *
                                           (w.center.z - start.z));
            if (wantXZ > 1e-6f && gotA < wantXZ - 1e-5f) {
                const WorldBody attemptA = w;   // o slide de sempre (guarda)
                translate(w, start - w.center);
                translate(w, Vec3{0.0f, step131, 0.0f});
                moveBody(w, delta, bodies, true, true, true, nullptr);
                moveBody(w, Vec3{0.0f, -(step131 + kContactSkin * 2.0f), 0.0f},
                         bodies, true, true, true, nullptr);
                const f32 gotB = std::sqrt(
                    (w.center.x - start.x) * (w.center.x - start.x) +
                    (w.center.z - start.z) * (w.center.z - start.z));
                if (gotB <= gotA + 1e-5f) {
                    w = attemptA;   // o degrau não ajudou: repõe o slide
                }
            }
        } else {
            moveBody(w, w.velocity * dt, bodies, true, true, true, &touched);
        }
        recordHits(scene, touched, comps[bi]);
        terrainRest(w);   // fase/terreno T4: o chão do heightfield
        if (w.grounded && w.velocity.y < 0.0f) {
            w.velocity.y = 0.0f;
        }
        // (f) o PROBE do chão: a NORMAL da superfície por baixo do corpo
        // (o gradiente do heightfield; senão o sweep descendente curto
        // contra as shapes) — exposta no runtime do BodyComp
        if (bc131) {
            bc131->groundNormal = Vec3{0.0f, 1.0f, 0.0f};
            bool probed = false;
            for (const TerrainGround& g : grounds) {
                const f32 th = terrain::terrainWorldHeight(
                    *g.tc, *g.tr, w.center.x, w.center.z);
                if (th < -1e29f) {
                    continue;
                }
                f32 bottomY = w.center.y - w.r;
                if (w.kind == 2 && w.hh > 0.0f) {
                    bottomY = std::min(w.segA.y, w.segB.y) - w.r;
                } else if (w.kind == 1) {
                    bottomY = w.center.y - w.he.y;
                }
                if (bottomY - th > kContactSkin + 0.1f) {
                    continue;   // longe do chão deste terreno
                }
                // o gradiente → a normal do heightfield
                const f32 e = 0.25f;
                const f32 hxa = terrain::terrainWorldHeight(
                    *g.tc, *g.tr, w.center.x - e, w.center.z);
                const f32 hxb = terrain::terrainWorldHeight(
                    *g.tc, *g.tr, w.center.x + e, w.center.z);
                const f32 hza = terrain::terrainWorldHeight(
                    *g.tc, *g.tr, w.center.x, w.center.z - e);
                const f32 hzb = terrain::terrainWorldHeight(
                    *g.tc, *g.tr, w.center.x, w.center.z + e);
                if (hxa > -1e29f && hxb > -1e29f && hza > -1e29f && hzb > -1e29f) {
                    Vec3 n{-(hxb - hxa) / (2.0f * e), 1.0f,
                           -(hzb - hza) / (2.0f * e)};
                    const f32 nl = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                    if (nl > 1e-6f) {
                        bc131->groundNormal =
                            Vec3{n.x / nl, n.y / nl, n.z / nl};
                    }
                }
                probed = true;
                break;
            }
            if (!probed) {
                // as shapes: um sweep descendente curto
                SweepResult bestP;
                bool hitP = false;
                for (const WorldBody& ob : bodies) {
                    if (ob.owner == w.owner || ob.type != BodyType::Static) {
                        continue;
                    }
                    const SweepResult r = sweepVariant(
                        w, Vec3{0.0f, -(kContactSkin + 0.05f), 0.0f}, ob);
                    if (r.hit && (!hitP || r.toi < bestP.toi)) {
                        bestP = r;
                        hitP = true;
                    }
                }
                if (hitP) {
                    bc131->groundNormal = bestP.normal;
                }
            }
        }
        // (g) a ROTAÇÃO do corpo para a direção do movimento (a física
        // NUNCA escrevia rot — o flag default desligado mantém o de sempre)
        if (bc131 && bc131->faceMove) {
            const f32 hsp = std::sqrt(w.velocity.x * w.velocity.x +
                                      w.velocity.z * w.velocity.z);
            if (hsp > 0.05f) {
                if (Transform3D* tr = store.transforms().find(w.owner)) {
                    const f32 yaw = std::atan2(w.velocity.x, w.velocity.z);
                    tr->rot = Quat::fromEuler(0.0f, yaw, 0.0f);
                    tr->worldDirty = true;
                    tr->updateWorld();
                }
            }
        }
        writeBack(w);
    }

    // 3.5. 1.2.8 (ADR-011) — O BALANÇO: o Static com perfil folha/árvore
    // ABANA (a mola para o repouso; o pos do TIC segue o desvio — o
    // colisor acompanha o corpo inteiro). Character fica FORA (o input
    // manda — o vento ler-se-ia como empurrão fantasma nos comandos);
    // Rigid já levou a deriva em 2. Sem WindTIC: nada (byte a byte).
    if (windTic) {
        for (size_t bi = 0; bi < bodies.size(); ++bi) {
            if (bodies[bi].type != BodyType::Static || !comps[bi] ||
                !transforms[bi]) {
                continue;
            }
            BodyComp& bc = *comps[bi];
            if (bc.windProfile != WindProfile::Folha &&
                bc.windProfile != WindProfile::Arvore) {
                continue;
            }
            windSway(*transforms[bi], bc);
        }
    }

    // 3.6. 1.2.8 (ADR-011) — A CORDA: verlet com restrições de distância
    // (×4 passadas), o vento lido PONTO A PONTO (o perfil «corda» da
    // tabela kWindProfiles: drag·área/massa — o MESMO campo windAt das
    // folhas e das partículas) e o "BATE": push-out dos pontos contra os
    // SÓLIDOS da cena + o repouso no terreno (o MESMO heightAt dos
    // corpos). O 1.º ponto é o PREGO (a origem do TIC no mundo).
    if (store.ropes().size() > 0) {
        auto& rs = store.ropes();
        for (u32 ri = 0; ri < rs.size(); ++ri) {
            const Handle oh = rs.owner(ri);
            Tic* t = scene.get(oh);
            Transform3D* tr = store.transforms().find(oh);
            if (!t || !t->active || !t->visible || !tr) {
                continue;
            }
            RopeComp& rc = rs.at(ri);
            rc.clampFields();   // a defesa (a edição pode ter deixado fugir)
            const i32 n = rc.segments + 1;
            const Vec3 anchor{tr->world.m[12], tr->world.m[13],
                              tr->world.m[14]};
            if (!rc.init || static_cast<i32>(rc.pts.size()) != n) {
                // (re)nascimento: a FONTE ÚNICA birthPose (1.2.14 — o
                // editor desenha a MESMA pose sem física; o init morre na
                // edição de segments)
                rc.birthPose(anchor);
            }
            const f32 sl = rc.segLen();
            const f32 dt2 = dt * dt;
            // o perfil corda: o vento como ACELERAÇÃO (o verlet não tem
            // velocidade — o empurrão entra no termo a·dt² de sempre)
            const WindProfileData& pc = kWindProfiles[static_cast<u8>(
                WindProfile::Corda)];
            const f32 kCorda = pc.drag * pc.area / pc.massS;
            for (i32 i = 1; i < n; ++i) {
                Vec3 a{0.0f, -gravity, 0.0f};
                if (windTic) {
                    const Vec3 wind =
                        windAt(*windTic, rc.pts[static_cast<size_t>(i)],
                               windTime);
                    a = a + wind * kCorda;
                }
                // verlet + o ar (0.995): novo = p + (p−prev)·0.995 + a·dt²
                const Vec3 p = rc.pts[static_cast<size_t>(i)];
                const Vec3 step = p - rc.prev[static_cast<size_t>(i)];
                rc.prev[static_cast<size_t>(i)] = p;
                rc.pts[static_cast<size_t>(i)] =
                    p + step * 0.995f + a * dt2;
            }
            rc.pts[0] = anchor;   // o PREGO segue o TIC
            rc.prev[0] = anchor;
            // as restrições de distância ×24 (o comprimento de cada elo;
            // o ponto 0 é o prego — o elo 1 estica sozinho). 24 passadas:
            // a convergência do Gauss-Seidel morre ~×0.45 por DOBRAR as
            // passadas (medido no pin: 4→0.0078, 8→0.0035) — 24 fecha o
            // elo a 1e-3 (24 elos × 24 = 576 ops/roca por tick: nada)
            for (int k = 0; k < 24; ++k) {
                for (i32 i = 1; i < n; ++i) {
                    Vec3& a = rc.pts[static_cast<size_t>(i - 1)];
                    Vec3& b = rc.pts[static_cast<size_t>(i)];
                    const Vec3 d = b - a;
                    const f32 dist = length(d);
                    if (dist <= 1e-6f) {
                        continue;
                    }
                    const f32 corr = (dist - sl) / dist;
                    if (i == 1) {
                        b = b - d * corr;
                    } else {
                        a = a + d * (corr * 0.5f);
                        b = b - d * (corr * 0.5f);
                    }
                }
            }
            // o BATE: push-out dos pontos (1..n−1) dos SÓLIDOS + o chão
            // do terreno (o repouso de sempre, ponto a ponto)
            for (i32 i = 1; i < n; ++i) {
                Vec3& p = rc.pts[static_cast<size_t>(i)];
                for (const WorldBody& w : bodies) {
                    if (w.type != BodyType::Static) {
                        continue;   // só os sólidos (sem solver de corda↔corpo)
                    }
                    if (w.kind == 0) {   // esfera: o centro ± (r+radius)
                        const Vec3 d = p - w.center;
                        const f32 dist = length(d);
                        const f32 min = w.r + rc.radius;
                        if (dist > 1e-6f && dist < min) {
                            p = w.center + d * (min / dist);
                        }
                    } else if (w.kind == 1) {   // caixa: o mais próximo
                        // NO LOCAL (pela rotação da caixa) e o push-out
                        // VOLTA ao mundo (a MESMA rotação aplicada)
                        const Vec3 d = p - w.center;
                        // o CONJUGADO (quat unitário: {−x,−y,−z,w} — a
                        // volta ao espaço LOCAL da caixa)
                        const Quat inv{-w.rot.x, -w.rot.y, -w.rot.z,
                                       w.rot.w};
                        Vec3 l = inv.rotate(d);
                        const Vec3 clamped{
                            l.x < -w.he.x ? -w.he.x
                                         : (l.x > w.he.x ? w.he.x : l.x),
                            l.y < -w.he.y ? -w.he.y
                                         : (l.y > w.he.y ? w.he.y : l.y),
                            l.z < -w.he.z ? -w.he.z
                                         : (l.z > w.he.z ? w.he.z : l.z)};
                        const Vec3 dv = l - clamped;
                        const f32 dl = length(dv);
                        if (dl <= 1e-6f) {
                            // DENTRO da caixa: sai pela face de MENOR
                            // penetração (a defesa de sempre)
                            const f32 px = w.he.x - std::fabs(l.x);
                            const f32 py = w.he.y - std::fabs(l.y);
                            const f32 pz = w.he.z - std::fabs(l.z);
                            if (px <= py && px <= pz) {
                                l.x = (l.x >= 0.0f ? 1.0f : -1.0f) *
                                      (w.he.x + rc.radius);
                            } else if (py <= pz) {
                                l.y = (l.y >= 0.0f ? 1.0f : -1.0f) *
                                      (w.he.y + rc.radius);
                            } else {
                                l.z = (l.z >= 0.0f ? 1.0f : -1.0f) *
                                      (w.he.z + rc.radius);
                            }
                            p = w.center + w.rot.rotate(l);
                        } else if (dl < rc.radius) {
                            // FORA mas perto: assenta à superfície + o raio
                            const Vec3 alvo =
                                clamped + dv * (rc.radius / dl);
                            p = w.center + w.rot.rotate(alvo);
                        }
                    } else {   // cápsula: o mais próximo do segmento
                        const Vec3 s = w.segB - w.segA;
                        const f32 L2 = dot(s, s);
                        f32 u = 0.0f;
                        if (L2 > 1e-9f) {
                            u = dot(p - w.segA, s) / L2;
                            u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
                        }
                        const Vec3 c = w.segA + s * u;
                        const Vec3 d = p - c;
                        const f32 dist = length(d);
                        const f32 min = w.r + rc.radius;
                        if (dist > 1e-6f && dist < min) {
                            p = c + d * (min / dist);
                        }
                    }
                }
                // o chão do terreno (o repouso de sempre, ponto a ponto)
                for (const auto& g : grounds) {
                    const f32 th =
                        terrain::terrainWorldHeight(*g.tc, *g.tr, p.x, p.z);
                    if (th < -1e29f) {
                        continue;
                    }
                    if (p.y < th + rc.radius) {
                        p.y = th + rc.radius;
                    }
                }
            }
        }
    }

    // 4. REPEL Character↔Character (mutuo, posicional, metade para cada)
    for (size_t i = 0; i < bodies.size(); ++i) {
        if (bodies[i].type != BodyType::Character) {
            continue;
        }
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            if (bodies[j].type != BodyType::Character) {
                continue;
            }
            // 1.2.6: kind-aware — os colliders podem fazer Characters
            // ESFERA (capCapMTD assume segmentos; a esfera entra pela
            // sphCapMTD/depenetração direta)
            Contact ct;
            if (bodies[i].kind == 0 && bodies[j].kind == 0) {
                const Vec3 d = bodies[i].center - bodies[j].center;
                const f32 dist = length(d);
                const f32 rr = bodies[i].r + bodies[j].r;
                if (dist <= rr) {
                    ct.hit = true;
                    ct.depth = rr - dist;
                    ct.normal = dist > 1e-9f ? d * (1.0f / dist)
                                              : Vec3{0, 1, 0};
                }
            } else if (bodies[i].kind == 0) {
                ct = sphCapMTD(bodies[i], bodies[j]);
            } else if (bodies[j].kind == 0) {
                ct = sphCapMTD(bodies[j], bodies[i]);
                if (ct.hit) {
                    ct.normal = ct.normal * -1.0f;   // normal i←j
                }
            } else {
                ct = capCapMTD(bodies[i], bodies[j]);
            }
            if (!ct.hit || ct.depth <= 0.0f) {
                continue;
            }
            contacts_++;
            const Vec3 half = ct.normal * (ct.depth * 0.5f);
            translate(bodies[i], half);        // normal aponta de j para i
            translate(bodies[j], half * -1.0f);
            terrainRest(bodies[i]);   // fase/terreno T4 (o REPEL dos characters)
            terrainRest(bodies[j]);
            writeBack(bodies[i]);
            writeBack(bodies[j]);
        }
    }

    // 5. 1.2.6 (ADR-001 P3) — os TRIGGERS: overlap SEM resposta física.
    // Enter/exit por DIFERENÇA de conjunto (o tick anterior vive no
    // trigOverlaps do BodyComp do mover); o evento regista-se no MOVER
    // (lastEnterName/enterPending · lastExitName/exitPending).
    // 1.2.12 (ADR-008 · FASE 5): o LIVRO-CAIXA do lado do DONO do trigger
    // (o anel triggerEvents_ — o NPC lê a SUA área por aqui; o caminho
    // da V.ONI fica INTACTO, byte a byte).
    if (!triggers.empty()) {
        triggerEvents_.clear();
        for (size_t bi = 0; bi < bodies.size(); ++bi) {
            if (bodies[bi].type == BodyType::Static || !comps[bi]) {
                continue;   // só os MOVERS recebem eventos
            }
            BodyComp* bc = comps[bi];
            std::vector<Handle> now;
            for (size_t ti = 0; ti < triggers.size(); ++ti) {
                if (!overlapBodies(bodies[bi], triggers[ti])) {
                    continue;
                }
                now.push_back(triggers[ti].owner);
                bool was = false;
                for (const Handle h : bc->trigOverlaps) {
                    if (h == triggers[ti].owner) {
                        was = true;
                        break;
                    }
                }
                if (!was) {   // ENTRA (o 1.º tick dentro)
                    bc->lastEnterName = trigNames[ti];
                    bc->enterPending = true;
                    triggerEvents_.push_back(
                        TriggerEvent{triggers[ti].owner, bodies[bi].owner,
                                     true});
                }
            }
            for (const Handle h : bc->trigOverlaps) {
                bool still = false;
                for (const Handle n : now) {
                    if (n == h) {
                        still = true;
                        break;
                    }
                }
                if (!still) {   // SAI (estava, já não está)
                    for (size_t ti = 0; ti < triggers.size(); ++ti) {
                        if (triggers[ti].owner == h) {
                            bc->lastExitName = trigNames[ti];
                            bc->exitPending = true;
                            triggerEvents_.push_back(
                                TriggerEvent{triggers[ti].owner,
                                             bodies[bi].owner, false});
                        }
                    }
                }
            }
            bc->trigOverlaps = std::move(now);
        }
    }
}

} // namespace phys
} // namespace vv
