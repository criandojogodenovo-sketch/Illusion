#pragma once

#include "core/Component.h"

#include <algorithm>
#include <cmath>

namespace vv {

// A standalone scene light. The owning Transform3D supplies the world position
// and its world rotation maps local -Z to the emission direction.
struct Light : Component {
    enum class Kind : u8 { Directional = 0, Point = 1, Spot = 2 };

    Kind kind = Kind::Point;
    bool enabled = true;
    f32 color[3] = {1.0f, 1.0f, 1.0f}; // linear RGB
    f32 intensity = 1.0f;             // unitless multiplier
    f32 range = 10.0f;                 // world units (Point and Spot)
    f32 innerAngleDeg = 20.0f;         // half-cone degrees (Spot)
    f32 outerAngleDeg = 35.0f;

    static constexpr f32 kMaxIntensity = 100.0f;
    static constexpr f32 kMinRange = 0.01f;
    static constexpr f32 kMaxRange = 1000.0f;
    static constexpr f32 kMinOuterAngleDeg = 1.0f;
    static constexpr f32 kMaxOuterAngleDeg = 89.0f;

    void clampFields() {
        if (kind != Kind::Directional && kind != Kind::Point && kind != Kind::Spot) {
            kind = Kind::Point;
        }
        const auto bounded = [](f32 v, f32 def, f32 lo, f32 hi) {
            return std::clamp(std::isfinite(v) ? v : def, lo, hi);
        };
        for (f32& channel : color) {
            channel = bounded(channel, 1.0f, 0.0f, 1.0f);
        }
        intensity = bounded(intensity, 1.0f, 0.0f, kMaxIntensity);
        range = bounded(range, 10.0f, kMinRange, kMaxRange);
        outerAngleDeg = bounded(outerAngleDeg, 35.0f, kMinOuterAngleDeg, kMaxOuterAngleDeg);
        innerAngleDeg = bounded(innerAngleDeg, 20.0f, 0.0f, outerAngleDeg);
    }
};

} // namespace vv
