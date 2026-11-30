#pragma once

#include "components/Transform3D.h"
#include "core/Handle.h"
#include "core/Json.h"
#include <optional>
#include <vector>

namespace vv {
struct Tic;
class Scene;
class AnimationPlayer;
namespace bridge {
struct Host;
namespace animation {

struct State {
    Handle owner;
    i32 clip = -1;
    f32 time = 0.0f;
    i32 direction = 1;
    bool playing = false;
};

struct Result {
    bool changed = false;  // scene data (not preview clock)
    const char* error = nullptr;
};

// Handles are validated by EditorBridge; all state and poses are engine-thread only.
Result command(const Host& host, State& state, Handle owner, const Json& cmd,
               bool overlay);
void tick(const Host& host, State& state, f32 dt, bool overlay);
Json snapshot(const Host& host, const State& state);

// Samples the actual player in the 3D draw only. Restores every touched local
// pose and derived world matrix before autosave, scripts or input see them.
class DrawPose {
public:
    DrawPose() = default;
    DrawPose(const Host& host, const State& state);
    ~DrawPose();
    DrawPose(const DrawPose&) = delete;
    DrawPose& operator=(const DrawPose&) = delete;

private:
    struct World { Handle owner; Mat4 matrix; bool dirty; };
    struct Joint { u32 index; Vec3 pos; Quat rot; Vec3 scale; };
    Scene* scene_ = nullptr;
    Handle owner_;
    std::optional<Transform3D> transform_;
    std::vector<World> worlds_;
    std::vector<Joint> joints_;
};

} // namespace animation
} // namespace bridge
} // namespace vv
