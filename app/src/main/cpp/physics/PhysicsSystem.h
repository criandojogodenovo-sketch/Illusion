#pragma once
// physics/PhysicsSystem.h — sistema de física core da F4 (grupo TickGroup::Physics).
//
// O que faz por passo fixo (dt):
//   1. RIGID   — gravidade + sweep/slide contra Static (cai, para, desliza);
//                amortecimento horizontal no chão. SEM solver de
//                stacking/resting: dois Rigid empilhados PODEM intersectar —
//                PLACEHOLDER DE SOLVER, aceite pela spec e documentado no
//                relatório da fase (o Rigid não colide com Rigid: a bola de
//                cima atravessa a de baixo e vai ao chão).
//   2. CHARACTER — input (InputSource do InputMap) → velocidade horizontal;
//                gravidade; jump (action("jump") com grounded); sweep contra
//                Static + Character (+Rigid como obstáculo) com SLIDE estilo
//                move_and_slide (remove a componente normal, mantém a
//                tangencial; 1 iteração extra para cantos).
//   3. REPEL   — Characters sobrepostos repelem-se mutuamente (posicional).
//
// Após mover cada corpo: Transform3D.pos atualizado + worldDirty marcado +
// updateWorld() imediato (o TransformSystem do Update seguinte reconfirma).
//
// Notas da F4 (documentadas no relatório):
//   • a física só avança em modo Play (enabled — main liga ao botão Play);
//   • movers são sphere/capsule (presets); caixas são alvos (sweep contínuo
//     contra caixas; alvos sphere/capsule usam depenetração discreta por
//     substep — sem túnel porque o CCD limita o avanço por substep);
//   • scale do TIC aplica-se à forma: OBB componente a componente, sphere
//     pelo maior eixo, capsule r=max(sx,sz) e hh=sy (não-uniforme aproximado).
#include "components/BodyComp.h"
#include "components/Collider.h"   // 1.2.6 (ADR-001): os colisores do TIC
#include "core/Handle.h"
#include "core/Tick.h"
#include "core/Types.h"
#include "math/Math.h"
#include "physics/Shapes.h"
#include <vector>

namespace vv {

class Scene;
class InputMap;
class Transform3D;

namespace phys {

// Corpo derivado para o tick: forma em MUNDO (esfera/caixa/cápsula) + estado.
// kind: 0 = sphere, 1 = box (OBB-ready; AABB entra como rot identidade),
//       2 = capsule (eixo Y local do TIC, já rotacionado).
struct WorldBody {
    Handle owner{};
    BodyType type = BodyType::Static;
    Vec3  ticPos;        // pos do TIC (write-back da física)
    u8    kind = 0;
    Vec3  center;        // centro no mundo (sphere/box/capsule)
    f32   r = 0.0f;      // raio (sphere/capsule)
    f32   hh = 0.0f;     // meia-altura do segmento (capsule)
    Vec3  he;            // meia-extensão (box)
    Quat  rot = Quat::identity();   // orientação (box)
    Vec3  segA, segB;    // segmento do mundo (capsule)
    Vec3  velocity{0.0f, 0.0f, 0.0f};
    bool  grounded = false;
    f32   restitution = 0.0f;   // 1.2.6 (ADR-001 P2): 0 = assenta (de sempre)
};

class PhysicsSystem : public System {
public:
    // Base de movimento do input (mundo). O main liga à câmara: stick para
    // cima = afastar-se da câmara, stick para a direita = direita do ecrã.
    struct MoveFrame {
        Vec3 right{1.0f, 0.0f, 0.0f};
        Vec3 fwd{0.0f, 0.0f, -1.0f};
    };

    MoveFrame frame;
    f32  gravity      = 18.0f;   // unidades/s² (afeta Character e Rigid)
    f32  charSpeed    = 5.0f;    // velocidade horizontal do Character (input)
    f32  jumpSpeed    = 7.0f;    // impulso vertical do jump
    f32  rigidDamping = 6.0f;    // amortecimento horizontal do Rigid no chão
    bool enabled      = false;   // física avança só em modo Play

    // 1.2.8 (ADR-011) — O RELÓGIO DO VENTO: o tempo acumulado do campo
    // (avança 1×dt por tick; o windAt da física E o windForce da V.ONI
    // leem o MESMO relógio — um vento só). Público de propósito: o host
    // da V.ONI consulta-o pelo hook do main.
    f32  windTime = 0.0f;

    void tick(Scene& scene, f32 dt) override;

    // métricas do último tick (testes/diagnóstico)
    u32 contactsLastTick() const { return contacts_; }

    // ---- 1.2.12 (ADR-008 · FASE 5): o ANEL DE EVENTOS DE TRIGGER ----------
    // A MESMA pass de overlap da 1.2.6 com o livro-caixa a mais: cada
    // par (trigger, mover) que ENTROU/SAIU fica registado DESTE lado
    // também (os eventos entered()/exited() da V.ONI continuam a viver
    // no BodyComp do MOVER — byte a byte; o lado do DONO do trigger é
    // o que o NPC lê: a área de deteção é um Collider trigger do TIC).
    // Limpo no início do pass 5 de CADA tick (só o último tick vive).
    struct TriggerEvent {
        Handle triggerOwner{};   // o TIC dono da área (o NPC)
        Handle mover{};          // o corpo que entrou/saiu (o jogador)
        bool   enter = true;     // true = entrou; false = saiu
    };
    const std::vector<TriggerEvent>& lastTriggerEvents() const {
        return triggerEvents_;
    }

    // ---- 1.2.6 (ADR-001): a derivação de formas, PÚBLICA -------------------
    // (o raycast da V.ONI e futuros consumidores derivam IGUAL à física —
    // UMA fonte de verdade para local→mundo; GL-free, puras).
    static WorldBody deriveBody(const BodyComp& bc, const Transform3D& tr,
                                Handle owner);
    static WorldBody shapeBody(const ColliderComp::Shape& s,
                               const Transform3D& tr, Handle owner,
                               BodyType type, f32 restitution);

private:
    u32 contacts_ = 0;
    std::vector<TriggerEvent> triggerEvents_;   // 1.2.12: o anel do último tick

    // 1.2.6 (ADR-001 P3): `touched` (opcional) recebe os owners dos corpos
    // tocados pelo movimento (os eventos hit() da V.ONI — o nome do alvo é
    // resolvido no tick, que tem a Scene).
    void moveBody(WorldBody& a, const Vec3& delta, std::vector<WorldBody>& all,
                  bool hitStatics, bool hitCharacters, bool hitRigids,
                  std::vector<Handle>* touched = nullptr);
    SweepResult sweepVariant(const WorldBody& a, const Vec3& delta,
                             const WorldBody& b) const;
    static void translate(WorldBody& b, const Vec3& v);
};

} // namespace phys
} // namespace vv
