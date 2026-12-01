#include "TestFramework.h"
#include "components/Light.h"
#include "core/Scene.h"
#include "core/TransformSystem.h"
#include "render/Material.h"
#include <GLES3/gl3.h>

using namespace vv;
using test::nearEqF;

namespace {
Tic& addLight(Scene& scene, Light::Kind kind, i32 parent = -1) {
    Tic& tic = *scene.get(scene.create("light", parent));
    tic.addComponent<Transform3D>();
    tic.addComponent<Light>()->kind = kind;
    return tic;
}
}

TEST(light_render_fallback_is_distinct_from_authored_darkness) {
    Scene scene;
    EXPECT(authored_lighting::collect(scene).count == -1);
    Tic& tic = addLight(scene, Light::Kind::Point);
    Light* light = tic.getComponent<Light>();
    EXPECT(authored_lighting::collect(scene).count == 1);
    light->enabled = false;
    EXPECT(authored_lighting::collect(scene).count == 0);
    light->enabled = true;
    tic.visible = false;
    EXPECT(authored_lighting::collect(scene).count == 0);
    tic.visible = true;
    light->intensity = 0;
    EXPECT(authored_lighting::collect(scene).count == 0);
    light->intensity = 1;
    tic.removeComponent<Transform3D>();
    EXPECT(authored_lighting::collect(scene).count == 0);
    const auto oldHandle = tic.handle;
    scene.clear();
    const auto newHandle = scene.create("without light");
    EXPECT(oldHandle.index == newHandle.index && oldHandle != newHandle);
    EXPECT(authored_lighting::collect(scene).count == -1);
}

TEST(light_render_first_four_eligible_slots_survive_swap_remove) {
    Scene scene;
    Handle ids[6];
    // Attach in reverse to force storage order != stable Scene slot order.
    for (auto& h : ids) h = scene.create("light");
    for (int i = 5; i >= 0; --i) {
        auto* tic = scene.get(ids[i]);
        tic->addComponent<Light>();
        auto* tr = tic->addComponent<Transform3D>();
        tr->pos.x = static_cast<f32>(i);
        tr->updateWorld();
    }
    auto lights = authored_lighting::collect(scene);
    EXPECT(lights.count == static_cast<i32>(authored_lighting::kMaxLights));
    for (u32 i = 0; i < authored_lighting::kMaxLights; ++i) {
        EXPECT(lights.positionOrToLightInner[i * 4] == i);
    }
    EXPECT(scene.destroy(ids[0]));
    scene.get(ids[2])->visible = false;
    lights = authored_lighting::collect(scene);
    EXPECT(lights.count == 4 && lights.positionOrToLightInner[0] == 1 &&
           lights.positionOrToLightInner[4] == 3 &&
           lights.positionOrToLightInner[8] == 4 &&
           lights.positionOrToLightInner[12] == 5);
}

TEST(light_render_world_axis_range_and_cone_packing) {
    Scene scene;
    const auto parent = scene.create("parent");
    auto* parentTr = scene.get(parent)->addComponent<Transform3D>();
    parentTr->pos = {5, 7, 9};
    parentTr->scale = {2, 3, 4};
    parentTr->rot = Quat::axisAngle(Vec3{0, 1, 0}, 1.57079632679f);
    auto& tic = addLight(scene, Light::Kind::Spot, static_cast<i32>(parent.index));
    auto* tr = tic.getComponent<Transform3D>();
    tr->pos = {0, 0, 2};
    auto* light = tic.getComponent<Light>();
    light->range = 8;
    light->color[0] = 0.25f;
    light->intensity = 2;
    light->innerAngleDeg = 30;
    light->outerAngleDeg = 60;
    TransformSystem{}.tick(scene, 0);

    auto packet = authored_lighting::collect(scene);
    ASSERT(packet.count == 1);
    EXPECT(nearEqF(packet.positionOrToLightInner[0], 13) &&
           nearEqF(packet.positionOrToLightInner[1], 7) &&
           nearEqF(packet.positionOrToLightInner[2], 9));
    EXPECT(nearEqF(packet.positionOrToLightInner[3], 0.8660254f));
    EXPECT(nearEqF(packet.radianceInvRange[0], 0.5f) &&
           nearEqF(packet.radianceInvRange[3], 0.125f));
    EXPECT(nearEqF(packet.forwardOuter[0], -1) && nearEqF(packet.forwardOuter[3], 0.5f));

    light->innerAngleDeg = light->outerAngleDeg;
    packet = authored_lighting::collect(scene);
    EXPECT(packet.positionOrToLightInner[3] == packet.forwardOuter[3]);

    light->kind = Light::Kind::Directional;
    packet = authored_lighting::collect(scene);
    EXPECT(packet.positionOrToLightInner[3] == -2 &&
           nearEqF(packet.positionOrToLightInner[0], 1));
    tr->scale.z = 0;
    TransformSystem{}.tick(scene, 0);
    EXPECT(authored_lighting::collect(scene).count == 0);
    light->kind = Light::Kind::Point; // position remains valid
    packet = authored_lighting::collect(scene);
    EXPECT(packet.count == 1 && packet.positionOrToLightInner[3] == -1);
}

TEST(light_render_submission_always_writes_mode_and_caps_arrays) {
    LitMaterial material;
    ASSERT(material.init());
    material.use();
    authored_lighting::FrameLights packet;
    const auto before = glstub::stats.uniform4fvCalls;
    packet.count = 19;   // setter protects even a malformed client packet
    material.setSceneLights(packet);
    EXPECT(glstub::stats.lastUniform1i == 5);
    EXPECT(glstub::stats.uniform4fvCalls == before + 3);
    EXPECT(glstub::stats.lastUniform4fvCount == 4);
    packet.count = 0;
    material.setSceneLights(packet);
    EXPECT(glstub::stats.lastUniform1i == 1);
    EXPECT(glstub::stats.uniform4fvCalls == before + 3);
    packet.count = -1;
    material.setSceneLights(packet);
    EXPECT(glstub::stats.lastUniform1i == 0);
    EXPECT(glstub::stats.uniform4fvCalls == before + 3);
    material.destroy();
}
