// tests/test_physics.cpp — F4-B..E: BodyComp no registry/serializer, sistema
// de física (Character slide/repel, Rigid primitivo), input (InputSource/
// TouchControls) e presets. Tudo GL-free (a física é C++ puro).
#include "TestFramework.h"
#include <cstdio>
#include "components/BodyComp.h"
#include "components/Collider.h"   // 1.2.6 (ADR-001): os colisores
#include "components/InputMap.h"
#include "components/MeshRenderer.h"
#include "components/TouchControls.h"
#include "components/Transform3D.h"
#include "core/ComponentStore.h"
#include "core/Scene.h"
#include "core/SceneSerializer.h"
#include "core/TransformSystem.h"
#include "physics/InputSource.h"
#include "physics/PhysicsSystem.h"
#include <cstring>

using namespace vv;
using ::test::nearEqF;
using ::test::vecNearF;

namespace {

// fonte de input falsa para os testes de sistema (GL-free)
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

const BodyComp* bodyOf(Scene& s, Handle h) {
    return s.get(h)->getComponent<BodyComp>();
}

} // namespace

// ---- registry -----------------------------------------------------------------

TEST(bodycomp_registo_factory_e_ciclo) {
    Scene s;
    ComponentStore& store = s.components();
    const Handle h = s.create("corpo");

    EXPECT(store.registry().find("BodyComp") == 3);   // ordem fixa do ctor
    EXPECT(store.registry().create("BodyComp", store, h));
    BodyComp* b = store.get<BodyComp>(h);
    EXPECT(b != nullptr);
    EXPECT(b->type == BodyType::Static);              // default
    EXPECT(b->shape.index() == 3u);                   // Capsule (default do variant)
    EXPECT(b->owner == s.get(h));

    b->type = BodyType::Character;
    b->velocity = Vec3{1, 2, 3};
    EXPECT(store.remove<BodyComp>(h));
    EXPECT(store.get<BodyComp>(h) == nullptr);

    // removeAll (Scene::destroy) limpa o corpo
    EXPECT(store.registry().create("BodyComp", store, h));
    EXPECT(s.destroy(h));
    EXPECT(store.bodies().size() == 0u);
}

// ---- worldDirty (invalidação do cache world — F4-B.7) ----------------------------

TEST(world_dirty_marcado_pela_fisica_e_limpo_ao_refrescar) {
    Scene s;
    const Handle h = s.create("tic");
    Transform3D* tr = s.get(h)->addComponent<Transform3D>();
    tr->updateWorld();

    // "física move pos": marca dirty sem recomputar o cache
    tr->pos = Vec3{1, 0, 0};
    tr->worldDirty = true;
    EXPECT(tr->worldDirty);
    f32 out[4];
    Mat4::transformPoint4(tr->world, Vec3{0, 0, 0}, out);
    EXPECT(nearEqF(out[0], 0.0f));   // cache ainda obsoleto

    // TransformSystem (Update) refresca e limpa
    TransformSystem sys;
    sys.tick(s, 1.0f / 60.0f);
    EXPECT(!tr->worldDirty);
    Mat4::transformPoint4(tr->world, Vec3{0, 0, 0}, out);
    EXPECT(nearEqF(out[0], 1.0f));

    // updateWorld() direto também limpa
    tr->pos = Vec3{2, 0, 0};
    tr->worldDirty = true;
    tr->updateWorld();
    EXPECT(!tr->worldDirty);
}

// ---- serializer round-trip ---------------------------------------------------------

TEST(bodycomp_serializer_roundtrip) {
    Scene a;
    const Handle h = a.create("PlayerBody3D");
    Transform3D* tr = a.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{1.5f, 0.55f, -2.0f};
    tr->updateWorld();
    BodyComp* b = a.get(h)->addComponent<BodyComp>();
    b->type = BodyType::Character;
    b->shape = phys::Capsule{Vec3{0, 0.1f, 0}, 0.35f, 0.4f};
    b->velocity = Vec3{9, 8, 7};   // runtime — NÃO deve persistir
    b->grounded = true;

    const char* path = "/tmp/goni_test_body.goni";
    EXPECT(SceneSerializer::save(a, path));

    Scene c;
    SceneSerializer::LoadCtx ctx;
    EXPECT(SceneSerializer::load(c, path, ctx));
    EXPECT(c.count() == 1u);

    Tic* tic = c.get(c.find("PlayerBody3D"));
    EXPECT(tic != nullptr);
    const BodyComp* lb = tic->getComponent<BodyComp>();
    EXPECT(lb != nullptr);
    EXPECT(lb->type == BodyType::Character);
    EXPECT(lb->shape.index() == 3u);
    const phys::Capsule& cp = std::get<phys::Capsule>(lb->shape);
    EXPECT(nearEqF(cp.radius, 0.35f));
    EXPECT(nearEqF(cp.halfHeight, 0.4f));
    EXPECT(vecNearF(cp.center, Vec3{0, 0.1f, 0}));
    EXPECT(nearEqF(lb->velocity.x, 0.0f) && nearEqF(lb->velocity.z, 0.0f)); // repouso
    EXPECT(!lb->grounded);
    const Transform3D* ltr = tic->getComponent<Transform3D>();
    EXPECT(ltr != nullptr && vecNearF(ltr->pos, Vec3{1.5f, 0.55f, -2.0f}));
}

TEST(bodycomp_serializer_todas_as_formas) {
    struct Case { const char* nome; BodyType tipo; BodyShape sh; u32 idx; };
    Scene a;
    const Handle h0 = a.create("b_static_obb");
    {
        BodyComp* b = a.get(h0)->addComponent<BodyComp>();
        b->type = BodyType::Static;
        phys::OBB ob{};
        ob.halfExtents = Vec3{2, 0.25f, 0.1f};
        ob.rot = Quat::axisAngle(Vec3{0, 1, 0}, 0.5f);
        b->shape = ob;
    }
    const Handle h1 = a.create("b_rigid_sphere");
    {
        BodyComp* b = a.get(h1)->addComponent<BodyComp>();
        b->type = BodyType::Rigid;
        b->shape = phys::Sphere{Vec3{0, 0.2f, 0}, 0.45f};
    }
    const Handle h2 = a.create("b_static_aabb");
    {
        BodyComp* b = a.get(h2)->addComponent<BodyComp>();
        b->type = BodyType::Static;
        b->shape = phys::AABB{Vec3{-4, -1, -4}, Vec3{4, 0, 4}};
    }

    const char* path = "/tmp/goni_test_shapes.goni";
    EXPECT(SceneSerializer::save(a, path));
    Scene c;
    EXPECT(SceneSerializer::load(c, path, SceneSerializer::LoadCtx{}));

    const BodyComp* ob = c.get(c.find("b_static_obb"))->getComponent<BodyComp>();
    EXPECT(ob && ob->type == BodyType::Static && ob->shape.index() == 2u);
    const phys::OBB& o = std::get<phys::OBB>(ob->shape);
    EXPECT(nearEqF(o.halfExtents.x, 2.0f) && nearEqF(o.halfExtents.z, 0.1f));
    EXPECT(nearEqF(o.rot.y, std::sin(0.25f), 1e-4f));   // quat de yaw 0.5

    const BodyComp* es = c.get(c.find("b_rigid_sphere"))->getComponent<BodyComp>();
    EXPECT(es && es->type == BodyType::Rigid && es->shape.index() == 0u);
    EXPECT(nearEqF(std::get<phys::Sphere>(es->shape).r, 0.45f));

    const BodyComp* ax = c.get(c.find("b_static_aabb"))->getComponent<BodyComp>();
    EXPECT(ax && ax->shape.index() == 1u);
    EXPECT(nearEqF(std::get<phys::AABB>(ax->shape).max.x, 4.0f));
}

// ---- PhysicsSystem: Character (F4-B) ----------------------------------------

TEST(character_sem_input_fica_parado_e_cai) {
    Scene s;
    const Handle p = makeBody(s, "player", BodyType::Character,
                              Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, 1.0f / 60.0f);

    const BodyComp* b = bodyOf(s, p);
    EXPECT(nearEqF(b->velocity.x, 0.0f));   // sem fonte → sem input horizontal
    EXPECT(nearEqF(b->velocity.z, 0.0f));
    const Transform3D* tr = s.get(p)->getComponent<Transform3D>();
    EXPECT(nearEqF(tr->pos.x, 0.0f) && nearEqF(tr->pos.z, 0.0f));
    EXPECT(tr->pos.y < 0.55f);              // gravidade aplica-se ao Character
    EXPECT(tr->worldDirty == false);        // writeBack refresca o cache
}

TEST(character_input_move_na_base_da_camara) {
    Scene s;
    const Handle p = makeBody(s, "player", BodyType::Character,
                              Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    FakeSource src;
    s.get(p)->addComponent<InputMap>()->source = &src;
    src.ax = Vec2{1.0f, 0.0f};   // stick para a direita

    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.tick(s, 1.0f / 60.0f);

    const BodyComp* b = bodyOf(s, p);
    EXPECT(nearEqF(b->velocity.x, sys.charSpeed, 1e-3f));
    const Transform3D* tr = s.get(p)->getComponent<Transform3D>();
    EXPECT(nearEqF(tr->pos.x, sys.charSpeed / 60.0f, 1e-4f));   // frame.right=(1,0,0)
}

TEST(character_colide_e_desliza_na_parede_sem_atravessar) {
    Scene s;
    // chão (topo em y=0) + parede em x∈[0.7, 2]
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    makeBody(s, "parede", BodyType::Static, Vec3{1.35f, 1.0f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{0.65f, 1.0f, 1.0f}, Quat::identity()});
    const Handle p = makeBody(s, "player", BodyType::Character,
                              Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    FakeSource src;
    s.get(p)->addComponent<InputMap>()->source = &src;
    src.ax = Vec2{1.0f, 1.0f};   // diagonal: entra na parede E anda em −z

    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.frame.fwd = Vec3{0, 0, -1};
    // 9 ticks: z ≈ −0.75 — ainda DENTRO do vão da parede (z∈[−1,1])
    for (int i = 0; i < 9; ++i) {
        sys.tick(s, 1.0f / 60.0f);
    }

    const Transform3D* tr = s.get(p)->getComponent<Transform3D>();
    // contacto em x = 0.7 − 0.3 (raio) — nunca passa; −z tangencial avança
    EXPECT(tr->pos.x <= 0.4f + 1e-3f);
    EXPECT(tr->pos.x >= 0.35f);
    EXPECT(tr->pos.z < -0.5f);              // deslizou ao longo da parede
    EXPECT(bodyOf(s, p)->grounded);         // assente no chão durante o slide

    // 8 ticks extra: passa o CANTO da parede (z < −1) e o x volta a avançar
    for (int i = 0; i < 8; ++i) {
        sys.tick(s, 1.0f / 60.0f);
    }
    EXPECT(s.get(p)->getComponent<Transform3D>()->pos.x > 0.41f);   // solto do canto
}

TEST(character_ground_jump_e_queda) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    const Handle p = makeBody(s, "player", BodyType::Character,
                              Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    FakeSource src;
    s.get(p)->addComponent<InputMap>()->source = &src;

    phys::PhysicsSystem sys;
    sys.enabled = true;

    sys.tick(s, 1.0f / 60.0f);              // assenta no chão
    EXPECT(bodyOf(s, p)->grounded);
    EXPECT(nearEqF(bodyOf(s, p)->velocity.y, 0.0f));
    EXPECT(nearEqF(s.get(p)->getComponent<Transform3D>()->pos.y, 0.55f, 1e-3f));

    src.jump = true;                        // salta (grounded)
    sys.tick(s, 1.0f / 60.0f);
    EXPECT(!bodyOf(s, p)->grounded);
    EXPECT(s.get(p)->getComponent<Transform3D>()->pos.y > 0.6f);   // subiu
    src.jump = false;
    for (int i = 0; i < 90; ++i) {          // volta ao chão
        sys.tick(s, 1.0f / 60.0f);
    }
    EXPECT(bodyOf(s, p)->grounded);
    EXPECT(s.get(p)->getComponent<Transform3D>()->pos.y <= 0.551f);
}

TEST(characters_sobrepostos_repelem_se_mutuamente) {
    Scene s;
    const phys::Capsule cap{Vec3{0, 0, 0}, 0.3f, 0.25f};
    const Handle a = makeBody(s, "a", BodyType::Character, Vec3{0, 0.55f, 0}, cap);
    const Handle b = makeBody(s, "b", BodyType::Character, Vec3{0.4f, 0.55f, 0}, cap);

    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.gravity = 0.0f;   // isola o repel horizontal
    sys.tick(s, 1.0f / 60.0f);

    const f32 dxa = s.get(a)->getComponent<Transform3D>()->pos.x;
    const f32 dxb = s.get(b)->getComponent<Transform3D>()->pos.x;
    EXPECT(dxb - dxa >= 0.6f - 1e-3f);   // soma dos raios — afastados
    // A (à esquerda, processado primeiro) absorve a separação para −x
    EXPECT(dxa < -0.05f);
    EXPECT(dxb > 0.39f);   // B não é invadido (fica onde estava ou recua)
}

// ---- PhysicsSystem: Rigid (F4-C) -----------------------------------------------

TEST(rigid_cai_para_no_chao_e_nunca_atravessa) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    const Handle b = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 3.0f, 0},
                              phys::Sphere{Vec3{0, 0, 0}, 0.5f});

    phys::PhysicsSystem sys;
    sys.enabled = true;
    f32 minY = 3.0f;
    for (int i = 0; i < 120; ++i) {           // 2 s: cai de 3 e assenta
        sys.tick(s, 1.0f / 60.0f);
        const f32 y = s.get(b)->getComponent<Transform3D>()->pos.y;
        if (y < minY) minY = y;
        EXPECT(y >= 0.499f);                  // fundo da esfera nunca passa y=0
    }
    const BodyComp* bc = bodyOf(s, b);
    EXPECT(bc->grounded);
    EXPECT(nearEqF(bc->velocity.y, 0.0f));
    EXPECT(nearEqF(minY, 0.5f, 5e-3f));       // repousa com o fundo no chão
}

TEST(rigid_lancado_nao_atravessa_parede_fina) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    makeBody(s, "parede", BodyType::Static, Vec3{1.35f, 1.0f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{0.65f, 1.0f, 1.0f}, Quat::identity()});
    const Handle b = makeBody(s, "bala", BodyType::Rigid, Vec3{-5, 0.5f, 0},
                              phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    s.get(b)->getComponent<BodyComp>()->velocity = Vec3{60.0f, 0.0f, 0.0f};   // 1 unidade/tick

    phys::PhysicsSystem sys;
    sys.enabled = true;
    for (int i = 0; i < 30; ++i) {
        sys.tick(s, 1.0f / 60.0f);
        const f32 x = s.get(b)->getComponent<Transform3D>()->pos.x;
        EXPECT(x <= 0.2f + 1e-2f);            // face da parede (0.7) − raio
    }
    EXPECT(bodyOf(s, b)->grounded);
}

TEST(rigid_empurrado_desliza_e_abranda_no_chao) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    const Handle b = makeBody(s, "bola", BodyType::Rigid, Vec3{-2, 0.5f, 0},
                              phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    s.get(b)->getComponent<BodyComp>()->velocity = Vec3{8.0f, 0.0f, 0.0f};    // empurrão

    phys::PhysicsSystem sys;
    sys.enabled = true;
    f32 x0 = -2.0f, maxX = -2.0f, prevVel = 8.0f;
    for (int i = 0; i < 60; ++i) {
        sys.tick(s, 1.0f / 60.0f);
        const f32 x = s.get(b)->getComponent<Transform3D>()->pos.x;
        const f32 vx = bodyOf(s, b)->velocity.x;
        EXPECT(x > x0 - 1e-4f);               // nunca recua
        maxX = x > maxX ? x : maxX;
        EXPECT(vx <= prevVel + 1e-4f);        // amortecimento só abranda
        prevVel = vx;
        x0 = x;
    }
    EXPECT(maxX > -0.8f);                     // deslizou ~1.2+ (8 u/s com damping 6/s)
    EXPECT(prevVel < 0.5f);                   // e abrandou quase a parar
}

// ---- Character ↔ Rigid e PLACEHOLDER de solver (F4-C) --------------------------

TEST(character_nao_atravessa_bola_rigid) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    makeBody(s, "bola", BodyType::Rigid, Vec3{1.5f, 0.5f, 0},
             phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    const Handle p = makeBody(s, "player", BodyType::Character, Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    FakeSource src;
    s.get(p)->addComponent<InputMap>()->source = &src;
    src.ax = Vec2{1.0f, 0.0f};   // anda para +x, contra a bola

    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.gravity = 0.0f;          // isola o bloqueio horizontal
    for (int i = 0; i < 40; ++i) {
        sys.tick(s, 1.0f / 60.0f);
        const f32 x = s.get(p)->getComponent<Transform3D>()->pos.x;
        // contacto: centro da bola (1.5) − raio bola (0.5) − raio cápsula (0.3)
        EXPECT(x <= 0.7f + 1e-3f);
    }
    EXPECT(s.get(p)->getComponent<Transform3D>()->pos.x > 0.6f);   // encostado
}

TEST(dois_rigids_empilhados_intersectam_aceite_placeholder) {
    // PLACEHOLDER DE SOLVER (spec F4-C): sem stacking/resting, o Rigid de
    // cima ATRAVESSA o de baixo e vai ao chão — o teste documenta o comportamento
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    makeBody(s, "base", BodyType::Rigid, Vec3{0, 0.5f, 0},
             phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    const Handle topo = makeBody(s, "topo", BodyType::Rigid, Vec3{0, 1.4f, 0},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.5f});

    phys::PhysicsSystem sys;
    sys.enabled = true;
    for (int i = 0; i < 90; ++i) {
        sys.tick(s, 1.0f / 60.0f);
    }
    // ambos assentam NO CHÃO (o topo atravessou a base — aceite e documentado)
    const BodyComp* bt = bodyOf(s, topo);
    EXPECT(bt->grounded);
    EXPECT(nearEqF(s.get(topo)->getComponent<Transform3D>()->pos.y, 0.5f, 1e-2f));
    EXPECT(bodyOf(s, s.find("base"))->grounded);
}

// ---- TouchControls (F4-D, input GL-free) -------------------------------------

TEST(tc_layout_e_zonas_de_toque) {
    const auto l = TouchControls::layout(1600.0f, 720.0f);
    EXPECT(l.joyCX == 150.0f && l.joyR == 75.0f);
    EXPECT(l.btnX + l.btnW <= 1600.0f);
    EXPECT(l.btnY + l.btnH <= 720.0f - 40.0f);   // respeita a status line

    TouchControls tc;
    // dentro do joystick
    EXPECT(tc.touchBegin(0, l.joyCX, l.joyCY, 1600.0f, 720.0f));
    tc.touchEnd(0);
    // fora de tudo → toque livre (câmara)
    EXPECT(!tc.touchBegin(1, 800.0f, 300.0f, 1600.0f, 720.0f));
    tc.touchEnd(1);
}

TEST(tc_eixo_do_joystick_com_clamp) {
    // 0.7.3: o input usa o layout EDITÁVEL (layoutFor — o default reproduz
    // o fixo no ecrã de referência; nos taps usa-se o MESMO layout)
    TouchControls tc;
    const auto l = tc.layoutFor(1600.0f, 720.0f);
    EXPECT(tc.axis().x == 0.0f && tc.axis().y == 0.0f);   // sem toque

    EXPECT(tc.touchBegin(0, l.joyCX, l.joyCY, 1600.0f, 720.0f));
    EXPECT(tc.axis().x == 0.0f && tc.axis().y == 0.0f);   // no centro

    tc.touchMove(0, l.joyCX + 0.8f * l.joyR, l.joyCY);
    EXPECT(nearEqF(tc.axis().x, 0.8f, 1e-4f));
    EXPECT(nearEqF(tc.axis().y, 0.0f));

    tc.touchMove(0, l.joyCX, l.joyCY - l.joyR);           // cima do ecrã
    EXPECT(nearEqF(tc.axis().y, 1.0f, 1e-4f));            // y+ = CIMA

    tc.touchMove(0, l.joyCX + 3.0f * l.joyR, l.joyCY);    // além do raio
    EXPECT(nearEqF(tc.axis().x, 1.0f, 1e-4f));            // clamp a 1

    tc.touchEnd(0);
    EXPECT(tc.axis().x == 0.0f && tc.axis().y == 0.0f);   // largou
}

TEST(tc_botao_jump_e_acoes_desconhecidas) {
    const auto l = TouchControls::layout(1600.0f, 720.0f);
    TouchControls tc;
    const f32 bx = l.btnX + l.btnW * 0.5f;
    const f32 by = l.btnY + l.btnH * 0.5f;
    EXPECT(!tc.action("jump"));                 // sem toque
    EXPECT(!tc.action("fire"));

    EXPECT(tc.touchBegin(2, bx, by, 1600.0f, 720.0f));
    EXPECT(tc.action("jump"));                  // premido
    EXPECT(!tc.action("fire"));                 // nomes desconhecidos → false

    tc.touchEnd(2);
    EXPECT(!tc.action("jump"));                 // largou
}

TEST(tc_segundo_toque_na_almofada_e_ignorado) {
    const auto l = TouchControls::layout(1600.0f, 720.0f);
    TouchControls tc;
    EXPECT(tc.touchBegin(0, l.joyCX, l.joyCY, 1600.0f, 720.0f));
    // joystick já ocupado → segundo toque lá NÃO é consumido (vai à câmara)
    EXPECT(!tc.touchBegin(1, l.joyCX + 10.0f, l.joyCY, 1600.0f, 720.0f));
    tc.touchEnd(0);
}

// ---- InputMap ← TouchControls irmão + serializer TC (F4-D) ----------------------

TEST(character_com_touchcontrols_irmao_move_e_salta) {
    Scene s;
    makeBody(s, "chao", BodyType::Static, Vec3{0, -0.5f, 0},
             phys::OBB{Vec3{0, 0, 0}, Vec3{10, 0.5f, 10}, Quat::identity()});
    const Handle p = makeBody(s, "player", BodyType::Character, Vec3{0, 0.55f, 0},
                              phys::Capsule{Vec3{0, 0, 0}, 0.3f, 0.25f});
    s.get(p)->addComponent<InputMap>();   // SEM source explícita
    TouchControls* tc = s.get(p)->addComponent<TouchControls>();

    const auto l = TouchControls::layout(1600.0f, 720.0f);
    phys::PhysicsSystem sys;
    sys.enabled = true;
    sys.gravity = 0.0f;

    // sem toque → parado
    sys.tick(s, 1.0f / 60.0f);
    EXPECT(nearEqF(s.get(p)->getComponent<Transform3D>()->pos.x, 0.0f));

    // stick para a direita → move na base da câmara (frame.right)
    EXPECT(tc->touchBegin(0, l.joyCX, l.joyCY, 1600.0f, 720.0f));
    tc->touchMove(0, l.joyCX + l.joyR, l.joyCY);   // eixo x = 1
    sys.tick(s, 1.0f / 60.0f);
    EXPECT(nearEqF(s.get(p)->getComponent<Transform3D>()->pos.x,
                   sys.charSpeed / 60.0f, 1e-4f));
    tc->touchEnd(0);
}

TEST(touchcontrols_serializer_presenca) {
    Scene a;
    const Handle h = a.create("player");
    a.get(h)->addComponent<Transform3D>();
    a.get(h)->addComponent<InputMap>();
    a.get(h)->addComponent<TouchControls>();

    const char* path = "/tmp/goni_test_tc.goni";
    EXPECT(SceneSerializer::save(a, path));
    Scene b;
    EXPECT(SceneSerializer::load(b, path, SceneSerializer::LoadCtx{}));
    Tic* t = b.get(b.find("player"));
    EXPECT(t != nullptr);
    EXPECT(t->getComponent<TouchControls>() != nullptr);
    EXPECT(t->getComponent<InputMap>() != nullptr);
}

// ===========================================================================
// 1.2.6 (ADR-001 FASE A) — COLISORES · RESTITUIÇÃO · TRIGGERS · EVENTOS
// ===========================================================================

// um TIC SÓ com Collider (sem BodyComp) é um alvo estático que BLOQUEIA e
// gera o evento hit() no mover
TEST(collider_estatico_bloca_e_gera_hit) {
    Scene s;
    Handle parede = s.create("parede");
    Transform3D* ptr = s.get(parede)->addComponent<Transform3D>();
    ptr->pos = Vec3{0.0f, 0.0f, -5.0f};
    ptr->updateWorld();
    ColliderComp* col = s.get(parede)->addComponent<ColliderComp>();
    col->shapes.clear();
    ColliderComp::Shape box;   // os defaults: caixa 1×1×1 no (0,0,0)
    box.halfExtents = Vec3{3.0f, 3.0f, 0.5f};
    col->shapes.push_back(box);

    const Handle bola = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 2, 0},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    BodyComp* rb = s.get(bola)->getComponent<BodyComp>();
    rb->velocity = Vec3{0.0f, 0.0f, -8.0f};   // voa para a parede

    phys::PhysicsSystem ps;
    ps.enabled = true;
    for (int i = 0; i < 40; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    const BodyComp* bc = bodyOf(s, bola);
    EXPECT(bc->hitPending);                 // o evento hit() pendente
    EXPECT(bc->lastHitName == "parede");     // com o NOME do TIC tocado
    // a bola NÃO atravessou a parede (frente em z=-4.5 + raio 0.5)
    const f32 z = s.get(bola)->getComponent<Transform3D>()->pos.z;
    EXPECT(z > -4.2f);
    EXPECT(s.count() == 2u);                // o Collider NÃO criou TICs
}

// o Collider do TIC com BodyComp MANDA na forma do corpo (o 1.º sólido)
TEST(collider_substitui_a_forma_do_corpo) {
    Scene s;
    Handle parede = makeBody(s, "parede", BodyType::Static, Vec3{0, 0, -5},
                             phys::AABB{Vec3{-3, -3, -0.5f}, Vec3{3, 3, 0.5f}});
    (void)parede;
    const Handle bola = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 2, 0},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.1f});   // pequena
    // o Collider GRANDE manda (a esfera 0.1 do BodyComp é substituída)
    ColliderComp* col = s.get(bola)->addComponent<ColliderComp>();
    col->shapes.clear();
    ColliderComp::Shape esf;
    esf.form = ColliderComp::Form::Sphere;
    esf.radius = 1.0f;
    col->shapes.push_back(esf);
    BodyComp* rb = s.get(bola)->getComponent<BodyComp>();
    rb->velocity = Vec3{0.0f, 0.0f, -8.0f};

    phys::PhysicsSystem ps;
    ps.enabled = true;
    for (int i = 0; i < 40; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    // com raio 1: para em z=-4.5+1=-3.5 (a forma pequena pararia em -4.4)
    const f32 z = s.get(bola)->getComponent<Transform3D>()->pos.z;
    EXPECT(z > -4.0f && z < -3.0f);
}

// restituição 0.8: quica (vy positiva) e ASSENTA (anti-jitter < 1)
TEST(restituicao_bola_quica_e_assenta) {
    Scene s;
    const Handle chao = makeBody(s, "chao", BodyType::Static, Vec3{0, 0, 0},
                                 phys::AABB{Vec3{-5, -1, -5}, Vec3{5, 0, 5}});
    (void)chao;
    const Handle bola = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 5, 0},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    BodyComp* rb = s.get(bola)->getComponent<BodyComp>();
    rb->restitution = 0.8f;

    phys::PhysicsSystem ps;
    ps.enabled = true;
    bool bounced = false;
    for (int i = 0; i < 600; ++i) {
        ps.tick(s, 1.0f / 60.0f);
        if (s.get(bola)->getComponent<BodyComp>()->velocity.y > 1.0f) {
            bounced = true;
        }
    }
    EXPECT(bounced);   // houve quique REAL (vy refletida acima do limiar)
    const BodyComp* bc = bodyOf(s, bola);
    EXPECT(bc->grounded);                      // assentou no fim
    EXPECT(bc->velocity.y < 1.0f);             // abaixo do limiar (parou)
}

// restituição 0 (default): NUNCA quica — o comportamento de sempre
TEST(restituicao_zero_nunca_quica) {
    Scene s;
    const Handle chao = makeBody(s, "chao", BodyType::Static, Vec3{0, 0, 0},
                                 phys::AABB{Vec3{-5, -1, -5}, Vec3{5, 0, 5}});
    (void)chao;
    const Handle bola = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 5, 0},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.5f});
    phys::PhysicsSystem ps;
    ps.enabled = true;
    bool bounced = false;
    for (int i = 0; i < 120; ++i) {
        ps.tick(s, 1.0f / 60.0f);
        if (s.get(bola)->getComponent<BodyComp>()->velocity.y > 0.5f) {
            bounced = true;
        }
    }
    EXPECT(!bounced);   // cai, toca, assenta — sem quique
    EXPECT(bodyOf(s, bola)->grounded);
}

// trigger: overlap SEM resposta física (atravessa) + enter/exit por diferença
TEST(trigger_deixa_passar_e_gera_enter_exit) {
    Scene s;
    Handle zona = s.create("zona");
    Transform3D* ztr = s.get(zona)->addComponent<Transform3D>();
    ztr->pos = Vec3{0.0f, 0.5f, 0.0f};
    ztr->updateWorld();
    ColliderComp* zc = s.get(zona)->addComponent<ColliderComp>();
    zc->shapes.clear();
    ColliderComp::Shape trg;
    trg.halfExtents = Vec3{2.0f, 2.0f, 2.0f};
    trg.trigger = true;   // TRIGGER: sem resposta física
    zc->shapes.push_back(trg);

    const Handle bola = makeBody(s, "bola", BodyType::Rigid, Vec3{0, 1, 6},
                                 phys::Sphere{Vec3{0, 0, 0}, 0.3f});
    BodyComp* rb = s.get(bola)->getComponent<BodyComp>();
    rb->velocity = Vec3{0.0f, 0.0f, -6.0f};

    phys::PhysicsSystem ps;
    ps.enabled = true;
    ps.gravity = 0.0f;   // flutua: o damping do chão não mata o percurso
    // entra (z: 6 → ~1.7 — DENTRO da zona ±2 com raio 0.3: a sobreposição
    // começa em z < 2.3; 43 ticks × 0.1 = 4.3 de percurso)
    for (int i = 0; i < 43; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    const BodyComp* bc = bodyOf(s, bola);
    EXPECT(bc->enterPending);               // o ENTER registou
    EXPECT(bc->lastEnterName == "zona");
    EXPECT(!bc->exitPending);
    EXPECT(!bc->hitPending);               // trigger não gera hit sólido
    // sai (z: 1.7 → ~-5.3 — passou ATRAVÉS, sem bloqueio do trigger)
    for (int i = 0; i < 70; ++i) {
        ps.tick(s, 1.0f / 60.0f);
    }
    bc = bodyOf(s, bola);
    EXPECT(bc->exitPending);                // o EXIT registou
    EXPECT(bc->lastExitName == "zona");
    const f32 z = s.get(bola)->getComponent<Transform3D>()->pos.z;
    EXPECT(z < -2.5f);                      // atravessou a zona inteira
}

// o round-trip dos NOVOS campos: Collider (não-default) + rest + matf + btn2
TEST(fase_a_serializer_roundtrip_dos_novos_campos) {
    Scene a;
    const Handle h = a.create("alvo");
    Transform3D* tr = a.get(h)->addComponent<Transform3D>();
    tr->pos = Vec3{1.0f, 2.0f, 3.0f};
    tr->updateWorld();
    BodyComp* b = a.get(h)->addComponent<BodyComp>();
    b->type = BodyType::Rigid;
    b->restitution = 0.5f;
    ColliderComp* c = a.get(h)->addComponent<ColliderComp>();
    c->shapes.clear();
    ColliderComp::Shape s1;
    s1.form = ColliderComp::Form::Sphere;
    s1.center = Vec3{0.5f, 0, 0};
    s1.radius = 1.25f;
    c->shapes.push_back(s1);
    ColliderComp::Shape s2;
    s2.form = ColliderComp::Form::Box;
    s2.halfExtents = Vec3{2.0f, 0.5f, 0.5f};
    s2.trigger = true;
    s2.mask = 0x0F;
    c->shapes.push_back(s2);
    MeshRenderer* mr = a.get(h)->addComponent<MeshRenderer>();
    mr->matFactorsOn = true;
    mr->metalFactor = 0.8f;
    mr->roughFactor = 0.3f;
    mr->emissFactor[0] = 0.1f;
    TouchControls* tc = a.get(h)->addComponent<TouchControls>();
    tc->btn2RelX = 0.5f;
    tc->btn2Size = 1.5f;

    const char* p1 = "/tmp/goni_test_faseA_1.goni";
    EXPECT(SceneSerializer::save(a, p1));
    Scene l1;
    EXPECT(SceneSerializer::load(l1, p1, SceneSerializer::LoadCtx{}));
    const char* p2 = "/tmp/goni_test_faseA_2.goni";
    EXPECT(SceneSerializer::save(l1, p2));
    // o CONTRATO: dump == dump(load(dump)) — o idempotente das 3 gerações
    FILE* f1 = std::fopen(p1, "rb");
    FILE* f2 = std::fopen(p2, "rb");
    EXPECT(f1 != nullptr && f2 != nullptr);
    if (f1 && f2) {
        std::string t1, t2, buf(4096, '\0');
        size_t n = 0;
        while ((n = std::fread(&buf[0], 1, buf.size(), f1)) > 0) t1.append(buf, 0, n);
        while ((n = std::fread(&buf[0], 1, buf.size(), f2)) > 0) t2.append(buf, 0, n);
        EXPECT(t1 == t2);
    }
    if (f1) std::fclose(f1);
    if (f2) std::fclose(f2);
    // e os campos voltaram IGUAIS
    Tic* t = l1.get(l1.find("alvo"));
    EXPECT(t != nullptr);
    const BodyComp* lb = t->getComponent<BodyComp>();
    EXPECT(lb != nullptr && nearEqF(lb->restitution, 0.5f));
    const ColliderComp* lc = t->getComponent<ColliderComp>();
    EXPECT(lc != nullptr && lc->shapes.size() == 2);
    if (lc && lc->shapes.size() == 2) {
        EXPECT(lc->shapes[0].form == ColliderComp::Form::Sphere);
        EXPECT(nearEqF(lc->shapes[0].radius, 1.25f));
        EXPECT(lc->shapes[1].trigger);
        EXPECT(lc->shapes[1].mask == 0x0F);
    }
    const MeshRenderer* lm = t->getComponent<MeshRenderer>();
    EXPECT(lm != nullptr && lm->matFactorsOn &&
           nearEqF(lm->metalFactor, 0.8f) &&
           nearEqF(lm->roughFactor, 0.3f));
    const TouchControls* lt = t->getComponent<TouchControls>();
    EXPECT(lt != nullptr && nearEqF(lt->btn2RelX, 0.5f) &&
           nearEqF(lt->btn2Size, 1.5f));
}

// byte-compat: SEM os novos campos, o .goni NÃO os menciona
TEST(fase_a_serializer_defaults_ficam_fora_do_ficheiro) {
    Scene a;
    const Handle h = a.create("simples");
    a.get(h)->addComponent<Transform3D>();
    BodyComp* b = a.get(h)->addComponent<BodyComp>();
    b->type = BodyType::Rigid;   // rest=0, sem Collider, matf OFF, btn2 default
    a.get(h)->addComponent<MeshRenderer>();
    a.get(h)->addComponent<TouchControls>();
    const char* path = "/tmp/goni_test_faseA_def.goni";
    EXPECT(SceneSerializer::save(a, path));
    FILE* f = std::fopen(path, "rb");
    EXPECT(f != nullptr);
    if (f) {
        std::string txt, buf(4096, '\0');
        size_t n = 0;
        while ((n = std::fread(&buf[0], 1, buf.size(), f)) > 0) txt.append(buf, 0, n);
        std::fclose(f);
        EXPECT(txt.find("rest") == std::string::npos);
        EXPECT(txt.find("cols") == std::string::npos);
        EXPECT(txt.find("matf") == std::string::npos);
        EXPECT(txt.find("btn2") == std::string::npos);
    }
}
