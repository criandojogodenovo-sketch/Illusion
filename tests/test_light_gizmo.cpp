#include "TestFramework.h"
#include "ui/LightGizmo.h"

using namespace vv;

TEST(light_gizmo_clip_respects_offset_viewport_and_stroke) {
    const UiRect viewport{220, 92, 720, 560};
    f32 ax = -20, ay = 200, bx = 1500, by = 200;
    ASSERT(lightgizmo::clipLine(ax, ay, bx, by, viewport, 1.0f));
    EXPECT(test::nearEqF(ax, 221.0f));
    EXPECT(test::nearEqF(bx, 939.0f));
    EXPECT(test::nearEqF(ay, 200.0f));
    EXPECT(test::nearEqF(by, 200.0f));
}

TEST(light_gizmo_clip_rejects_offscreen_and_invalid_lines) {
    const UiRect viewport{220, 92, 720, 560};
    f32 ax = 10, ay = 110, bx = 20, by = 300;
    EXPECT(!lightgizmo::clipLine(ax, ay, bx, by, viewport, 1.0f));
    bx = INFINITY;
    EXPECT(!lightgizmo::clipLine(ax, ay, bx, by, viewport, 1.0f));
}
