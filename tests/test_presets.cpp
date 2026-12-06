// tests/test_presets.cpp — F3: presets do diálogo "+".
// Verifica receita de componentes, nomes únicos e transform default.
// (A parte visual — criar via "+", ver o cubo mover — é teste no device,
// não no CI, conforme a spec.)
#include "TestFramework.h"
#include <cstring>
#include "components/BodyComp.h"
#include "components/InputMap.h"
#include "components/MeshRenderer.h"
#include "components/Transform3D.h"
#include "core/Presets.h"
#include "core/Scene.h"

using namespace vv;
using ::test::nearEqF;

TEST(preset_nomes_canonicos) {
    EXPECT(std::strcmp(presetName(PresetKind::PlayerBody3D), "PlayerBody3D") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::CharacterBody3D), "CharacterBody3D") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::StaticBody3D), "StaticBody3D") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::RigidBody3D), "RigidBody3D") == 0);
}

TEST(lights_presets_are_standalone_and_uniquely_named) {
    Scene scene;
    const struct { PresetKind preset; Light::Kind kind; const char* name; } cases[] = {
        {PresetKind::DirectionalLight, Light::Kind::Directional, "DirectionalLight"},
        {PresetKind::PointLight, Light::Kind::Point, "PointLight"},
        {PresetKind::SpotLight, Light::Kind::Spot, "SpotLight"},
    };
    for (const auto& c : cases) {
        const Handle a = createTicFromPreset(scene, c.preset, nullptr, nullptr);
        const Handle b = createTicFromPreset(scene, c.preset, nullptr, nullptr);
        const Tic* t = scene.get(a);
        ASSERT(t != nullptr);
        EXPECT(t->name == c.name);
        EXPECT(scene.get(b) && scene.get(b)->name == std::string(c.name) + ".001");
        const Light* light = t->getComponent<Light>();
        EXPECT(light && light->owner == t && light->kind == c.kind && light->enabled);
        const Transform3D* tr = t->getComponent<Transform3D>();
        ASSERT(tr != nullptr);
        EXPECT(tr->pos.y > 0.0f);
        if (c.kind != Light::Kind::Point) {
            EXPECT(tr->rot.rotate(Vec3{0.0f, 0.0f, -1.0f}).y < -0.8f);
        }
        EXPECT(!t->getComponent<MeshRenderer>());
        EXPECT(!t->getComponent<BodyComp>());
        EXPECT(!t->getComponent<InputMap>());
    }
}

TEST(preset_player_tem_inputmap_outros_nao) {
    Scene s;
    const Handle p = createTicFromPreset(s, PresetKind::PlayerBody3D, nullptr, nullptr);
    const Handle c = createTicFromPreset(s, PresetKind::CharacterBody3D, nullptr, nullptr);
    const Handle st = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);

    EXPECT(s.alive(p) && s.alive(c) && s.alive(st));

    Tic* tp = s.get(p);
    EXPECT(tp->getComponent<Transform3D>() != nullptr);
    EXPECT(tp->getComponent<MeshRenderer>() != nullptr);
    EXPECT(tp->getComponent<InputMap>() != nullptr);       // exclusivo do Player

    Tic* tc = s.get(c);
    EXPECT(tc->getComponent<Transform3D>() != nullptr);
    EXPECT(tc->getComponent<MeshRenderer>() != nullptr);
    EXPECT(tc->getComponent<InputMap>() == nullptr);

    Tic* ts = s.get(st);
    EXPECT(ts->getComponent<Transform3D>() != nullptr);
    EXPECT(ts->getComponent<MeshRenderer>() != nullptr);
    EXPECT(ts->getComponent<InputMap>() == nullptr);

    EXPECT(s.count() == 3u);
}

TEST(preset_materiais_e_mesh_ligados) {
    Scene s;
    MeshRenderer captura{};   // ponteiros não-donos de teste
    static Mesh* fakeMesh = reinterpret_cast<Mesh*>(0x1);      // sentinelas
    static Material* fakeMat = reinterpret_cast<Material*>(0x2);

    const Handle h = createTicFromPreset(s, PresetKind::CharacterBody3D, fakeMesh, fakeMat);
    MeshRenderer* mr = s.get(h)->getComponent<MeshRenderer>();
    EXPECT(mr != nullptr);
    EXPECT(mr->mesh == fakeMesh);
    EXPECT(mr->material == fakeMat);
    (void)captura;
}

TEST(preset_nomes_unicos_com_sufixo) {
    Scene s;
    const Handle a = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);
    const Handle b = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);
    const Handle c = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);
    EXPECT(s.get(a)->name == "StaticBody3D");
    EXPECT(s.get(b)->name == "StaticBody3D.001");
    EXPECT(s.get(c)->name == "StaticBody3D.002");

    // destruir o do meio → o próximo reusa o sufixo liberado (find não o vê)
    EXPECT(s.destroy(b));
    const Handle d = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);
    EXPECT(s.get(d)->name == "StaticBody3D.001");
}

TEST(preset_transform_default_assente_no_grid) {
    Scene s;
    const Handle h = createTicFromPreset(s, PresetKind::PlayerBody3D, nullptr, nullptr);
    Transform3D* tr = s.get(h)->getComponent<Transform3D>();
    EXPECT(tr != nullptr);
    EXPECT(nearEqF(tr->pos.x, 0.0f));
    EXPECT(nearEqF(tr->pos.y, 0.55f));   // cápsula (0.3+0.25) assente no chão
    EXPECT(nearEqF(tr->pos.z, 0.0f));
    EXPECT(tr->rot.x == 0.0f && tr->rot.y == 0.0f && tr->rot.z == 0.0f && tr->rot.w == 1.0f);
    EXPECT(nearEqF(tr->scale.x, 1.0f) && nearEqF(tr->scale.y, 1.0f) && nearEqF(tr->scale.z, 1.0f));

    // world cache já atualizada → o primeiro draw já nasce posicionado
    f32 out[4];
    Mat4::transformPoint4(tr->world, Vec3{0.0f, -0.5f, 0.0f}, out);
    EXPECT(nearEqF(out[1], 0.05f, 1e-5f));   // base do cubo a 5 cm do chão
}

// ---- F4: corpos dos presets --------------------------------------------------

TEST(preset_corpos_f4_por_receita) {
    Scene s;
    const Handle p = createTicFromPreset(s, PresetKind::PlayerBody3D, nullptr, nullptr);
    const Handle c = createTicFromPreset(s, PresetKind::CharacterBody3D, nullptr, nullptr);
    const Handle st = createTicFromPreset(s, PresetKind::StaticBody3D, nullptr, nullptr);
    const Handle rb = createTicFromPreset(s, PresetKind::RigidBody3D, nullptr, nullptr);

    // Player: Character + cápsula 0.3/0.25
    const BodyComp* bp = s.get(p)->getComponent<BodyComp>();
    EXPECT(bp != nullptr && bp->type == BodyType::Character);
    EXPECT(bp->shape.index() == 3u);
    EXPECT(nearEqF(std::get<phys::Capsule>(bp->shape).radius, 0.3f));
    EXPECT(nearEqF(std::get<phys::Capsule>(bp->shape).halfHeight, 0.25f));

    // CharacterBody: igual sem InputMap
    const BodyComp* bc = s.get(c)->getComponent<BodyComp>();
    EXPECT(bc != nullptr && bc->type == BodyType::Character);
    EXPECT(s.get(c)->getComponent<InputMap>() == nullptr);

    // Static: OBB 0.5³
    const BodyComp* bs = s.get(st)->getComponent<BodyComp>();
    EXPECT(bs != nullptr && bs->type == BodyType::Static);
    EXPECT(bs->shape.index() == 2u);
    EXPECT(nearEqF(std::get<phys::OBB>(bs->shape).halfExtents.x, 0.5f));

    // Rigid: esfera r 0.5
    const BodyComp* br = s.get(rb)->getComponent<BodyComp>();
    EXPECT(br != nullptr && br->type == BodyType::Rigid);
    EXPECT(br->shape.index() == 0u);
    EXPECT(nearEqF(std::get<phys::Sphere>(br->shape).r, 0.5f));
    EXPECT(s.get(rb)->getComponent<InputMap>() == nullptr);

    // Nenhum preset nasce com TouchControls (adicionável via Inspector)
    EXPECT(s.get(p)->getComponent<TouchControls>() == nullptr);
    EXPECT(s.get(c)->getComponent<TouchControls>() == nullptr);
}

// ---------------------------------------------------------------------------
// 1.2.20 (Bloco A · os prints do C33 1.2.19): O TIC NASCE À FRENTE DA
// CÂMARA (o XZ do birthPos; o Y de sempre do preset) E O NPC TEM CORPO
// ---------------------------------------------------------------------------

TEST(preset_1220_nasce_a_frente_da_camara) {
    Scene s;
    // o birthPos aponta AO LADO da origem (o alvo da órbita movido — o
    // print do dono: os TICs nasciam na origem e ficavam FORA do
    // enquadramento da câmara)
    const Vec3 birth{7.25f, 0.0f, -3.5f};
    const Handle h = createTicFromPreset(s, PresetKind::PlayerBody3D,
                                         nullptr, nullptr, &birth);
    const Transform3D* tr = s.get(h)->getComponent<Transform3D>();
    EXPECT(tr != nullptr);
    // o XZ é o do birthPos (à frente da câmara)
    EXPECT(nearEqF(tr->pos.x, 7.25f));
    EXPECT(nearEqF(tr->pos.z, -3.5f));
    // o Y CONTINUA o do preset (assente no chão — o contrato da casa)
    EXPECT(nearEqF(tr->pos.y, 0.55f));

    // a ÁGUA: idem (o Y de sempre dela é 0 — a superfície)
    const Handle ha = createTicFromPreset(s, PresetKind::Agua, nullptr,
                                          nullptr, &birth);
    const Transform3D* ta = s.get(ha)->getComponent<Transform3D>();
    EXPECT(nearEqF(ta->pos.x, 7.25f));
    EXPECT(nearEqF(ta->pos.z, -3.5f));
    EXPECT(nearEqF(ta->pos.y, 0.5f));   // o Y histórico da casa (baseY — a superfície a 0.5)
    EXPECT(nearEqF(ta->scale.x, 4.0f) && nearEqF(ta->scale.z, 4.0f));

    // a CORDA: o prego anda em XZ, o Y do prego (2.0) fica
    const Handle hr = createTicFromPreset(s, PresetKind::Rope, nullptr,
                                          nullptr, &birth);
    const Transform3D* trr = s.get(hr)->getComponent<Transform3D>();
    EXPECT(nearEqF(trr->pos.x, 7.25f));
    EXPECT(nearEqF(trr->pos.y, 2.0f));
    EXPECT(nearEqF(trr->pos.z, -3.5f));

    // a LUZ DIRECIONAL: idem (o tr->pos.y = 2 é dela; o XZ nasce à frente)
    const Handle hl = createTicFromPreset(s, PresetKind::DirectionalLight,
                                          nullptr, nullptr, &birth);
    const Transform3D* tl = s.get(hl)->getComponent<Transform3D>();
    EXPECT(nearEqF(tl->pos.x, 7.25f));
    EXPECT(nearEqF(tl->pos.z, -3.5f));

    // nullptr = A ORIGEM DE SEMPRE (byte a byte — o populateStarter e os
    // pins antigos não mudam um byte)
    const Handle ho = createTicFromPreset(s, PresetKind::PlayerBody3D,
                                          nullptr, nullptr);
    const Transform3D* to = s.get(ho)->getComponent<Transform3D>();
    EXPECT(nearEqF(to->pos.x, 0.0f) && nearEqF(to->pos.y, 0.55f) &&
           nearEqF(to->pos.z, 0.0f));
}

TEST(preset_1220_o_npc_tem_corpo_visivel) {
    Scene s;
    // ANTES do Bloco A: o preset Npc era Transform+NpcComp+Collider — NADA
    // a desenhar (o print do dono: «NPC … draws 0, nada se vê» era o
    // desenho BY DESIGN). AGORA tem o MeshRenderer do cubo (o MESMO
    // contrato visual do PlayerBody3D).
    const Handle h = createTicFromPreset(s, PresetKind::Npc, nullptr,
                                         nullptr);
    const MeshRenderer* mr = s.get(h)->getComponent<MeshRenderer>();
    EXPECT(mr != nullptr);   // o corpo visível existe
    // com mesh nullptr o TIC nasce SEM draw (o fluxo do loader de sempre —
    // o main passa o cubo real); a lógica segue INTACTA:
    EXPECT(s.get(h)->getComponent<NpcComp>() != nullptr);
    const ColliderComp* col = s.get(h)->getComponent<ColliderComp>();
    EXPECT(col != nullptr && !col->shapes.empty() &&
           col->shapes[0].trigger);   // a área de deteção de sempre
    EXPECT(s.get(h)->getComponent<BodyComp>() == nullptr);   // sem física
}


// ---------------------------------------------------------------------------
// 1.2.24 (Bloco E · o pedido do dono: «os TICs novos com nomes em inglês»):
// os CINCO nomes PT viram INGLÊS — os KINDS e a ORDEM seguem INTACTOS (a
// ABI de sempre; os projectos antigos mantêm os nomes gravados no .goni)
// ---------------------------------------------------------------------------
TEST(preset_1224_os_cinco_nomes_ingles) {
    EXPECT(std::strcmp(presetName(PresetKind::Terreno), "Terrain") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::Rope), "Rope") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::Agua), "Water") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::Vegetacao), "Vegetation") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::Dialogo), "Dialog") == 0);
    // os que JÁ eram ingleses seguem byte a byte
    EXPECT(std::strcmp(presetName(PresetKind::Npc), "Npc") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::PlayerBody3D), "PlayerBody3D") == 0);
    EXPECT(std::strcmp(presetName(PresetKind::WorldEnvironment),
                       "WorldEnvironment") == 0);
    // a ORDEM dos kinds NÃO mexeu (a ABI — o menu e o índice são o contrato)
    EXPECT(static_cast<int>(PresetKind::Terreno) == 13);
    EXPECT(static_cast<int>(PresetKind::Rope) == 17);
    EXPECT(static_cast<int>(PresetKind::Agua) == 18);
    EXPECT(static_cast<int>(PresetKind::Vegetacao) == 19);
    EXPECT(static_cast<int>(PresetKind::Dialogo) == 20);
}
