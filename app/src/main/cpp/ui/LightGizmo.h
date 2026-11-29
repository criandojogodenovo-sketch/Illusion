#pragma once

#include <algorithm>
#include <cmath>

#include "components/Light.h"
#include "core/Scene.h"
#include "render/Material.h"
#include "ui/Gizmo.h"
#include "ui/Theme.h"
#include "ui/UiContext.h"

namespace vv::lightgizmo {

// Parametric screen-space line clipping. drawLine itself has no clip;
// inset by half the stroke so the drawn quad stays inside the viewport.
inline bool clipLine(f32& ax, f32& ay, f32& bx, f32& by,
                     const UiRect& rect, f32 pad) {
    const f32 dx = bx - ax, dy = by - ay;
    if (!std::isfinite(dx) || !std::isfinite(dy)) return false;
    f32 from = 0.0f, to = 1.0f;
    auto bound = [&](f32 p, f32 q) {
        if (p == 0.0f) return q >= 0.0f;
        const f32 t = q / p;
        if (p < 0.0f) from = std::max(from, t);
        else to = std::min(to, t);
        return from <= to;
    };
    if (!bound(-dx, ax - rect.x - pad) ||
        !bound(dx, rect.x + rect.w - pad - ax) ||
        !bound(-dy, ay - rect.y - pad) ||
        !bound(dy, rect.y + rect.h - pad - ay)) return false;
    bx = ax + dx * to;
    by = ay + dy * to;
    ax += dx * from;
    ay += dy * from;
    return true;
}

// Selected light only: the transform gizmo still owns interaction.
inline void draw(UiContext& ui, const Scene& scene, Handle selected,
                 const Mat4& vp, const UiRect& rect, const Vec3& eye,
                 bool play, bool uiMode) {
    if (play || uiMode || rect.w <= 1.0f || rect.h <= 1.0f) return;
    const Tic* tic = scene.get(selected);
    if (!tic || !tic->visible) return;
    const auto* transform = tic->getComponent<Transform3D>();
    const auto* light = tic->getComponent<Light>();
    if (!transform || !light) return;

    Vec3 origin, forward;
    const bool directed = authored_lighting::lightPose(transform->world, origin, forward);
    if (!directed && light->kind != Light::Kind::Point) return;
    const f32 distance = length(origin - eye);
    if (!std::isfinite(distance)) return;
    const f32 cap = std::clamp(distance * 0.17f, 0.1f, 500.0f);
    // Matches the Compose sapphireSoft token in the C++ viewport.
    const f32 color[] = {169.0f / 255.0f, 196.0f / 255.0f, 1.0f,
                         light->enabled ? 0.9f : 0.45f};
    const f32 stroke = theme::dp(0.85f);
    auto edge = [&](const Vec3& a, const Vec3& b) {
        f32 ax, ay, bx, by;
        if (gizmo::projectPoint(vp, a, rect.w, rect.h, ax, ay, rect.x, rect.y) &&
            gizmo::projectPoint(vp, b, rect.w, rect.h, bx, by, rect.x, rect.y) &&
            clipLine(ax, ay, bx, by, rect, stroke * 0.5f)) {
            ui.drawLine(ax, ay, bx, by, stroke, color);
        }
    };
    auto ring = [&](const Vec3& center, const Vec3& u, const Vec3& v, f32 radius) {
        if (!std::isfinite(radius) || radius <= 0.0f) return;
        constexpr int segments = 24;
        const auto sample = [&](int i) {
            const f32 a = 6.28318530718f * static_cast<f32>(i) / segments;
            return center + (u * std::cos(a) + v * std::sin(a)) * radius;
        };
        Vec3 prev = sample(0);
        for (int i = 1; i <= segments; ++i) {
            const Vec3 next = sample(i);
            edge(prev, next);
            prev = next;
        }
    };

    if (light->kind == Light::Kind::Point) {
        const f32 radius = std::min(light->range, cap);
        ring(origin, {1, 0, 0}, {0, 1, 0}, radius);
        ring(origin, {1, 0, 0}, {0, 0, 1}, radius);
        ring(origin, {0, 1, 0}, {0, 0, 1}, radius);
        return;
    }

    const Vec3 basis = std::abs(forward.y) > 0.95f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    const Vec3 u = normalized(cross(forward, basis));
    const Vec3 v = cross(forward, u);
    if (light->kind == Light::Kind::Directional) {
        const Vec3 tip = origin + forward * cap;
        auto arrow = [&](const Vec3& offset) {
            const Vec3 head = tip + offset;
            const Vec3 back = head - forward * (cap * 0.26f);
            edge(origin + offset, head);
            edge(head, back + u * (cap * 0.12f));
            edge(head, back - u * (cap * 0.12f));
        };
        arrow({});
        arrow(u * (cap * 0.35f));
        arrow(u * (-cap * 0.35f));
        return;
    }
    if (light->kind != Light::Kind::Spot) return;
    // Range is radial in the shader, not the length along the cone axis.
    // Cap the preview for readability; Inspector always shows the real range.
    const f32 radius = std::min(light->range, cap);
    constexpr f32 deg = 0.01745329252f;
    const f32 angle = light->outerAngleDeg * deg;
    const Vec3 base = origin + forward * (radius * std::cos(angle));
    const f32 rim = radius * std::sin(angle);
    ring(base, u, v, rim);
    for (const Vec3& side : {u, -u, v, -v}) edge(origin, base + side * rim);
    if (light->innerAngleDeg < light->outerAngleDeg) {
        const f32 inner = light->innerAngleDeg * deg;
        ring(origin + forward * (radius * std::cos(inner)), u, v, radius * std::sin(inner));
    }
}

} // namespace vv::lightgizmo
