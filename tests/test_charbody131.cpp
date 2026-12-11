// tests/test_charbody131.cpp — 1.3.1 (a linha TPS — AUDITORIA-TPS §2):
// O CharacterBody DE JOGO. Os pins aferram que:
//   1. OS DEFAULTS reproduzem o comportamento de sempre (a velocidade
//      instantânea, o salto só no chão, a gravidade global — byte a byte
//      nos corpos default, as cenas antigas NÃO mudam);
//   2. a ACELERAÇÃO/ATRITO por corpo rampa a velocidade (0 = instantâneo);
//   3. o DEGRAU de 0,3 u sobe com step offset (e BLOCKA sem ele);
//   4. a RAMPA de 45° com slope limit 30 NÃO sobe (o sweep lateral contra
//      o heightfield) e DESLIZA para baixo; com 90 (default) sobe;
//   5. o COYOTE dá a graça do salto após deixar o chão (e expira);
//   6. o SALTO VARIÁVEL corta a subida ao largar o botão;
//   7. o PROBE do chão expõe a NORMAL (plana = +Y; rampa 45° = 0,707);
//   8. o faceMove roda o corpo para a direção do movimento;
//   9. a SERIALIZAÇÃO grava SÓ o não-default (o .goni de sempre fica byte
//      a byte) e o round-trip repõe os valores.
// Tudo GL-free (a física é C++ puro — o mesmo molde do test_physics.cpp).
#include "TestFramework.h"
#include <cstdio>
#include <cmath>
#include "components/BodyComp.h"
#include "components/InputMap.h"
#include "components/TerrainComp.h"
#include "components/Transform3D.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "physics/InputSource.h"
#include "physics/PhysicsSystem.h"
#include <cstring>

using namespace vv;
using ::test::nearEqF;

namespace {

struct FakeSource : InputSource {
    Vec2 ax{0.0f, 0.0f};
    bool jump = false;
    Vec2 axis() const override { return ax; }
    bool action(const char* n) const override {
        return jump && std::strcmp(n, "jump") == 0;
    }
};

Handle makeBody(Scene& s, const char* name, BodyType t, const Vec3& pos,
                BodyShape shape) {
    const Handle h = s.create(name);
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->pos = pos;
    tr->updateWorld();
    BodyComp* b = s.get(h)->addComponent<BodyComp>();
    b->type = t;
    b->shape = shape;
    return h;
}

// o CHÃO plano (topo em y=0) do tamanho pedido
Handle makeFloor(Scene& s, f32 hx, f32 hz, f32 x0 = 0.0f) {
    return makeBody(s, "chao", BodyType::Static, Vec3{x0, -0.5f, 0.0f},
                    phys::OBB{Vec3{0, 0, 0}, Vec3{hx, 0.5f, hz},
                              Quat::identity()});
}

// o player CÁPSULA (r 0,3 · hh 0,25) com a fonte de input ligada
struct Player {
    Handle h;
    FakeSource* src;
};

Player makePlayer(Scene& s, FakeSource& src, const Vec3& pos) {
    const Handle h = makeBody(s, "player", BodyType::Character, pos,
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    s.get(h)->addComponent<InputMap>()->source = &src;
    return {h, &src};
}

// a RAMPA de 45° no heightfield (sobe para +X; h = x local)
Handle makeRamp45(Scene& s) {
    const Handle h = s.create("rampa");
    Tic* t = s.get(h);
    Transform3D* tr = t->addComponent<Transform3D>();
    tr->updateWorld();
    TerrainComp* tc = t->addComponent<TerrainComp>();
    // grelha 65×65 (2×2 chunks de 8 u · step 0,25): h(gx,gz) = (gx-32)*0,25
    // → a altura SOBE 0,25 por 0,25 de x = 45° exatos
    for (u32 gz = 0; gz < tc->gridZ(); ++gz) {
        for (u32 gx = 0; gx < tc->gridX(); ++gx) {
            const f32 hgt = (static_cast<f32>(gx) - 32.0f) * 0.25f;
            tc->setHeight(gx, gz, hgt);
        }
    }
    return h;
}

const Transform3D* trOf(Scene& s, Handle h) {
    return s.get(h)->getComponent<Transform3D>();
}
const BodyComp* bcOf(Scene& s, Handle h) {
    return s.get(h)->getComponent<BodyComp>();
}

constexpr f32 kDt = 1.0f / 60.0f;

} // namespace

// ---- 1. OS DEFAULTS = O COMPORTAMENTO DE SEMPRE ------------------------------

TEST(charbody131_defaults_reproduzem_o_de_sempre) {
    Scene s;
    makeFloor(s, 10.0f, 10.0f);
    FakeSource src;
    src.ax = Vec2{1.0f, 0.0f};   // anda para +X
    const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});

    phys::PhysicsSystem sys;
    sys.enabled = true;
    // 30 ticks a andar: a velocidade é INSTANTÂNEA (5 u/s no 1.º tick) e
    // a posição é a analítica v·t (a Closed form do comportamento de sempre)
    for (int i = 0; i < 30; ++i) {
        sys.tick(s, kDt);
    }
    EXPECT_MSG(nearEqF(bcOf(s, p.h)->velocity.x, sys.charSpeed, 1e-3f),
               "charbody131: a velocidade instantânea de sempre (5 u/s)");
    EXPECT_MSG(nearEqF(trOf(s, p.h)->pos.x, sys.charSpeed * 30.0f * kDt, 1e-2f),
               "charbody131: a posição analítica v·t (o default não muda nada)");
    EXPECT_MSG(nearEqF(trOf(s, p.h)->pos.y, 0.55f, 1e-3f),
               "charbody131: a altura de repouso no chão (a de sempre)");

    // o SALTO com default: só no chão, impulso 7, gravidade 18 (a Closed
    // form: y(t) = 7t − 9t²)
    src.jump = true;
    sys.tick(s, kDt);   // o tick do impulso
    src.jump = false;
    EXPECT_MSG(bcOf(s, p.h)->velocity.y > 6.0f,
               "charbody131: o salto dispara no chão (impulso 7 − grav 0,3)");
    const f32 y0 = trOf(s, p.h)->pos.y;
    const f32 vy0 = bcOf(s, p.h)->velocity.y;
    sys.tick(s, kDt);
    const f32 y1 = trOf(s, p.h)->pos.y;
    // a integração de sempre: a gravidade SUBTRAI primeiro e o passo usa
    // a velocidade JÁ com a gravidade (y += (vy − g·dt)·dt)
    EXPECT_MSG(nearEqF(y1 - y0, (vy0 - 18.0f * kDt) * kDt, 1e-3f),
               "charbody131: a gravidade 18 u/s² do sempre (a integração)");
    // sem coyote default: NO AR o botão NÃO repõe o impulso (o arco
    // SEGUE — a velocidade continua a DESCER de 6,7; nunca volta a 7)
    for (int i = 0; i < 10; ++i) {
        sys.tick(s, kDt);
    }
    src.jump = true;
    sys.tick(s, kDt);
    EXPECT_MSG(bcOf(s, p.h)->velocity.y < 5.0f,
               "charbody131: sem coyote o salto no ar NÃO repõe o impulso "
               "(o arco segue — nunca volta aos 7)");
}

// ---- 2. A ACELERAÇÃO/ATRITO POR CORPO ----------------------------------------

TEST(charbody131_aceleracao_e_atrito) {
    Scene s;
    makeFloor(s, 10.0f, 10.0f);
    FakeSource src;
    src.ax = Vec2{1.0f, 0.0f};
    const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
    BodyComp* bc = s.get(p.h)->getComponent<BodyComp>();
    bc->accel = 10.0f;      // 0,5 s até aos 5 u/s
    bc->friction = 10.0f;

    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, kDt);
    // 1.º tick: v = 0 + 10·dt ≈ 0,167 (NÃO o 5 instantâneo)
    EXPECT_MSG(bc->velocity.x < 0.2f && bc->velocity.x > 0.1f,
               "charbody131: a aceleração RAMPA (0,167 no 1.º tick — não o "
               "instantâneo)");
    for (int i = 0; i < 29; ++i) {
        sys.tick(s, kDt);
    }
    // 30 ticks = 0,5 s: CHEGA ao alvo (5·(1−e)≈… — o approach linear:
    // 10·0,5 = 5 = o alvo)
    EXPECT_MSG(nearEqF(bc->velocity.x, 5.0f, 0.05f),
               "charbody131: chega à velocidade alvo em ~0,5 s");
    // largar o input: o ATRITO abranda (não o stop instantâneo)
    src.ax = Vec2{0.0f, 0.0f};
    sys.tick(s, kDt);
    EXPECT_MSG(bc->velocity.x > 4.5f && bc->velocity.x < 5.0f,
               "charbody131: o atrito ABRANDA (≈4,83 — não o stop de sempre)");
    // o AIR CONTROL 0: no ar a resposta morre (o input SÓ entra depois
    // de estar no ar — no tick do salto ainda estava no chão)
    Scene s2;
    makeFloor(s2, 10.0f, 10.0f);
    FakeSource src2;
    const Player p2 = makePlayer(s2, src2, Vec3{0.0f, 0.55f, 0.0f});
    BodyComp* bc2 = s2.get(p2.h)->getComponent<BodyComp>();
    bc2->accel = 10.0f;
    bc2->airControl = 0.0f;
    phys::PhysicsSystem sys2;
    sys2.enabled = true;
    sys2.tick(s2, kDt);            // assenta (grounded)
    src2.jump = true;              // o impulso (SEM input horizontal)
    sys2.tick(s2, kDt);
    src2.jump = false;             // já no AR: o input entra AGORA
    src2.ax = Vec2{1.0f, 0.0f};
    for (int i = 0; i < 5; ++i) {
        sys2.tick(s2, kDt);
    }
    EXPECT_MSG(bc2->velocity.x < 0.01f,
               "charbody131: airControl 0 = sem resposta no ar");
}

// ---- 3. O DEGRAU DE 0,3 U -----------------------------------------------------

TEST(charbody131_degrau_03) {
    // o cenário: chão plano + um bloco de 0,3 u à frente (x ∈ [1,2])
    // (a) COM step offset 0,35: o player SOBE e passa
    {
        Scene s;
        makeFloor(s, 10.0f, 10.0f);
        makeBody(s, "degrau", BodyType::Static, Vec3{1.5f, 0.15f, 0.0f},
                 phys::OBB{Vec3{0, 0, 0}, Vec3{0.5f, 0.15f, 1.0f},
                           Quat::identity()});
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        s.get(p.h)->getComponent<BodyComp>()->stepOffset = 0.35f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        f32 maxY = 0.0f;
        for (int i = 0; i < 40; ++i) {   // 0,66 s ≈ 3,3 u
            sys.tick(s, kDt);
            if (trOf(s, p.h)->pos.y > maxY) {
                maxY = trOf(s, p.h)->pos.y;
            }
        }
        EXPECT_MSG(trOf(s, p.h)->pos.x > 2.3f,
                   "charbody131: com step 0,35 o player PASSA o degrau");
        EXPECT_MSG(maxY > 0.75f,
                   "charbody131: o player SUBIU ao degrau (o pico da passagem "
                   "y ≈ 0,85)");
    }
    // (b) SEM step offset (default 0): o BLOCK de sempre
    {
        Scene s;
        makeFloor(s, 10.0f, 10.0f);
        makeBody(s, "degrau", BodyType::Static, Vec3{1.5f, 0.15f, 0.0f},
                 phys::OBB{Vec3{0, 0, 0}, Vec3{0.5f, 0.15f, 1.0f},
                           Quat::identity()});
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        phys::PhysicsSystem sys;
        sys.enabled = true;
        for (int i = 0; i < 40; ++i) {
            sys.tick(s, kDt);
        }
        EXPECT_MSG(trOf(s, p.h)->pos.x < 0.8f,
                   "charbody131: sem step o degrau é PAREDE (o de sempre)");
        EXPECT_MSG(nearEqF(trOf(s, p.h)->pos.y, 0.55f, 1e-2f),
                   "charbody131: sem step a altura fica a do chão");
    }
}

// ---- 4. A RAMPA DE 45° E O SLOPE LIMIT ---------------------------------------

TEST(charbody131_rampa_45_slope_limit_30) {
    // (a) slope limit 30: a rampa de 45° NÃO sobe (o sweep lateral)
    {
        Scene s;
        makeRamp45(s);
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};   // para +X = para CIMA da rampa
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        s.get(p.h)->getComponent<BodyComp>()->slopeLimit = 30.0f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        for (int i = 0; i < 60; ++i) {
            sys.tick(s, kDt);
        }
        EXPECT_MSG(trOf(s, p.h)->pos.x < 0.5f,
                   "charbody131: slope 30 BLOCKA a subida da rampa de 45° "
                   "(o sweep lateral contra o heightfield)");
        EXPECT_MSG(trOf(s, p.h)->pos.y < 1.0f,
                   "charbody131: o player não MONTOU na rampa");
    }
    // (b) default 90: TUDO sobe (o repouso vertical de sempre)
    {
        Scene s;
        makeRamp45(s);
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        phys::PhysicsSystem sys;
        sys.enabled = true;
        for (int i = 0; i < 60; ++i) {
            sys.tick(s, kDt);
        }
        EXPECT_MSG(trOf(s, p.h)->pos.x > 3.0f,
                   "charbody131: com 90 (default) a rampa SOBE (o de sempre)");
        EXPECT_MSG(trOf(s, p.h)->pos.y > 4.0f,
                   "charbody131: o repouso vertical acompanha a altura");
    }
    // (c) o DESLIZE: parado na rampa com slope 30, desce
    {
        Scene s;
        makeRamp45(s);
        FakeSource src;   // SEM input
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        s.get(p.h)->getComponent<BodyComp>()->slopeLimit = 30.0f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        for (int i = 0; i < 30; ++i) {
            sys.tick(s, kDt);
        }
        EXPECT_MSG(trOf(s, p.h)->pos.x < -0.1f,
                   "charbody131: o DESLIZE da rampa puxa para baixo (−X)");
    }
}

// ---- 5. O COYOTE ---------------------------------------------------------------

TEST(charbody131_coyote) {
    // o ledge: o chão ACABA em x=0 (a metade [−2,0] existe)
    // (a) DENTRO da janela (0,15 s): o salto DISPARA após deixar o chão
    {
        Scene s;
        makeBody(s, "chao", BodyType::Static, Vec3{-1.0f, -0.5f, 0.0f},
                 phys::OBB{Vec3{0, 0, 0},
                           Vec3{1.0f, 0.5f, 2.0f},
                           Quat::identity()});
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};
        const Player p = makePlayer(s, src, Vec3{-0.5f, 0.55f, 0.0f});
        s.get(p.h)->getComponent<BodyComp>()->coyoteTime = 0.15f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        int airborneTick = -1;
        for (int i = 0; i < 30; ++i) {
            sys.tick(s, kDt);
            if (!bcOf(s, p.h)->grounded) {
                airborneTick = i;
                break;
            }
        }
        EXPECT_MSG(airborneTick > 0, "charbody131: o player deixou o chão");
        // 4 ticks depois (0,066 s < 0,15): o salto DISPARA
        for (int i = 0; i < 3; ++i) {
            sys.tick(s, kDt);
        }
        src.jump = true;
        sys.tick(s, kDt);
        EXPECT_MSG(bcOf(s, p.h)->velocity.y > 6.0f,
                   "charbody131: o coyote dá o salto DENTRO da janela");
    }
    // (b) FORA da janela: o salto NÃO dispara
    {
        Scene s;
        makeBody(s, "chao", BodyType::Static, Vec3{-1.0f, -0.5f, 0.0f},
                 phys::OBB{Vec3{0, 0, 0},
                           Vec3{1.0f, 0.5f, 2.0f},
                           Quat::identity()});
        FakeSource src;
        src.ax = Vec2{1.0f, 0.0f};
        const Player p = makePlayer(s, src, Vec3{-0.5f, 0.55f, 0.0f});
        s.get(p.h)->getComponent<BodyComp>()->coyoteTime = 0.15f;
        phys::PhysicsSystem sys;
        sys.enabled = true;
        while (bcOf(s, p.h)->grounded) {
            sys.tick(s, kDt);
        }
        for (int i = 0; i < 20; ++i) {   // 0,33 s > 0,15 s
            sys.tick(s, kDt);
        }
        src.jump = true;
        sys.tick(s, kDt);
        EXPECT_MSG(bcOf(s, p.h)->velocity.y < 0.0f,
                   "charbody131: FORA da janela o salto NÃO dispara (a graça "
                   "expirou)");
    }
}

// ---- 6. O SALTO VARIÁVEL -------------------------------------------------------

TEST(charbody131_salto_variavel) {
    Scene s;
    makeFloor(s, 10.0f, 10.0f);
    FakeSource src;
    const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
    s.get(p.h)->getComponent<BodyComp>()->jumpCut = 0.5f;
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, kDt);            // assenta
    src.jump = true;
    sys.tick(s, kDt);            // o impulso (7 − 0,3)
    src.jump = false;            // LARGA
    sys.tick(s, kDt);            // o corte: v × 0,5 − 0,3
    EXPECT_MSG(bcOf(s, p.h)->velocity.y < 4.0f,
               "charbody131: largar o botão CORTA a subida (≈3,2)");
    // com jumpCut 0 (default): a subida SEGUE
    Scene s2;
    makeFloor(s2, 10.0f, 10.0f);
    FakeSource src2;
    const Player p2 = makePlayer(s2, src2, Vec3{0.0f, 0.55f, 0.0f});
    phys::PhysicsSystem sys2;
    sys2.enabled = true;
    sys2.tick(s2, kDt);
    src2.jump = true;
    sys2.tick(s2, kDt);
    src2.jump = false;
    sys2.tick(s2, kDt);
    EXPECT_MSG(bcOf(s2, p2.h)->velocity.y > 5.0f,
               "charbody131: sem jumpCut a subida segue (o salto fixo de "
               "sempre)");
}

// ---- 7. O PROBE E A NORMAL DO CHÃO -------------------------------------------

TEST(charbody131_probe_normal_do_chao) {
    // (a) plano: a normal é +Y
    {
        Scene s;
        makeFloor(s, 10.0f, 10.0f);
        FakeSource src;
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        phys::PhysicsSystem sys;
        sys.enabled = true;
        sys.tick(s, kDt);
        sys.tick(s, kDt);
        const Vec3 n = bcOf(s, p.h)->groundNormal;
        EXPECT_MSG(nearEqF(n.y, 1.0f, 1e-3f) && std::fabs(n.x) < 1e-3f,
                   "charbody131: a normal do chão plano é +Y (o probe)");
    }
    // (b) a rampa de 45°: |n.y| ≈ 0,707 e n.x ≈ −0,707 (sobe para +X)
    {
        Scene s;
        makeRamp45(s);
        FakeSource src;
        const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
        phys::PhysicsSystem sys;
        sys.enabled = true;
        sys.tick(s, kDt);
        sys.tick(s, kDt);
        const Vec3 n = bcOf(s, p.h)->groundNormal;
        EXPECT_MSG(std::fabs(n.y - 0.7071f) < 0.02f,
                   "charbody131: a normal da rampa 45° (cos 45° ≈ 0,707)");
        EXPECT_MSG(std::fabs(n.x + 0.7071f) < 0.02f,
                   "charbody131: a normal INCLINA para −X (a rampa sobe +X)");
    }
}

// ---- 8. O faceMove ---------------------------------------------------------------

TEST(charbody131_face_move_dir) {
    Scene s;
    makeFloor(s, 10.0f, 10.0f);
    FakeSource src;
    src.ax = Vec2{1.0f, 0.0f};   // +X
    const Player p = makePlayer(s, src, Vec3{0.0f, 0.55f, 0.0f});
    s.get(p.h)->getComponent<BodyComp>()->faceMove = true;
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, kDt);
    const Quat q = trOf(s, p.h)->rot;
    // yaw = atan2(vx, vz) = atan2(5, 0) = 90° → quat (0, sin45°, 0, cos45°)
    EXPECT_MSG(std::fabs(q.y - 0.7071f) < 0.01f &&
                   std::fabs(q.w - 0.7071f) < 0.01f,
               "charbody131: o corpo VIRA para +X (yaw 90°)");
    // SEM o flag (default): a física NUNCA rodou o corpo (identidade)
    Scene s2;
    makeFloor(s2, 10.0f, 10.0f);
    FakeSource src2;
    src2.ax = Vec2{1.0f, 0.0f};
    const Player p2 = makePlayer(s2, src2, Vec3{0.0f, 0.55f, 0.0f});
    phys::PhysicsSystem sys2;
    sys2.enabled = true;
    sys2.tick(s2, kDt);
    const Quat q2 = trOf(s2, p2.h)->rot;
    EXPECT_MSG(std::fabs(q2.y) < 1e-4f && std::fabs(q2.w - 1.0f) < 1e-4f,
               "charbody131: sem o flag o corpo NÃO roda (o de sempre)");
}

// ---- 9. A SERIALIZAÇÃO (byte-compat + round-trip) ---------------------------

TEST(charbody131_serializacao_sozinha_nao_default) {
    Scene s;
    const Handle h = s.create("player");
    s.get(h)->addComponent<Transform3D>();
    BodyComp* b = s.get(h)->addComponent<BodyComp>();
    b->type = BodyType::Character;

    // (a) o default NÃO grava os campos novos (byte a byte)
    std::string dump = SceneSerializer::dump(s);
    EXPECT_MSG(dump.find("\"spd\"") == std::string::npos &&
                   dump.find("\"jmp\"") == std::string::npos &&
                   dump.find("\"grav\"") == std::string::npos &&
                   dump.find("\"acc\"") == std::string::npos &&
                   dump.find("\"coy\"") == std::string::npos &&
                   dump.find("\"slope\"") == std::string::npos &&
                   dump.find("\"facem\"") == std::string::npos,
               "charbody131: o BodyComp default grava SEM os campos novos "
               "(o .goni de sempre fica byte a byte)");

    // (b) o custom grava E o round-trip repõe
    b->speed = 8.0f;
    b->jumpSpeed = 9.5f;
    b->gravity = 22.0f;
    b->accel = 12.0f;
    b->friction = 6.0f;
    b->airControl = 0.5f;
    b->stepOffset = 0.35f;
    b->coyoteTime = 0.12f;
    b->jumpCut = 0.4f;
    b->slopeLimit = 45.0f;
    b->faceMove = true;
    dump = SceneSerializer::dump(s);
    EXPECT_MSG(dump.find("\"spd\":8") != std::string::npos &&
                   dump.find("\"slope\":45") != std::string::npos &&
                   dump.find("\"facem\":true") != std::string::npos,
               "charbody131: os campos custom gravam (spd/slope/facem)");
    Scene loaded;
    ASSERT(SceneSerializer::loadText(loaded, dump, {}));
    const BodyComp* rb = loaded.get(
        loaded.find("player"))->getComponent<BodyComp>();
    ASSERT(rb != nullptr);
    EXPECT_MSG(nearEqF(rb->speed, 8.0f, 1e-4f) &&
                   nearEqF(rb->jumpSpeed, 9.5f, 1e-4f) &&
                   nearEqF(rb->gravity, 22.0f, 1e-4f) &&
                   nearEqF(rb->accel, 12.0f, 1e-4f) &&
                   nearEqF(rb->friction, 6.0f, 1e-4f) &&
                   nearEqF(rb->airControl, 0.5f, 1e-4f) &&
                   nearEqF(rb->stepOffset, 0.35f, 1e-4f) &&
                   nearEqF(rb->coyoteTime, 0.12f, 1e-4f) &&
                   nearEqF(rb->jumpCut, 0.4f, 1e-4f) &&
                   nearEqF(rb->slopeLimit, 45.0f, 1e-4f) && rb->faceMove,
               "charbody131: o round-trip repõe TODOS os parâmetros");
    // o runtime NUNCA viaja
    EXPECT_MSG(dump.find("groundNormal") == std::string::npos &&
                   dump.find("coyoteLeft") == std::string::npos,
               "charbody131: o runtime (normal/coyoteLeft) não serializa");
}
