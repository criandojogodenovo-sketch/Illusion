#pragma once

#include <algorithm>
#include <cmath>

namespace vv::scene_scale {

// Positive values are percentages; negative values identify fixed-height
// presets. Keep the wire values aligned with AppSettings.kt.
inline bool valid(double mode) {
    return mode == 50 || mode == 75 || mode == 100 || mode == 125 ||
           mode == 150 || mode == 200 || mode == -1080 || mode == -1440;
}

struct Size {
    int width = 0, height = 0;
    bool operator==(Size rhs) const { return width == rhs.width && height == rhs.height; }
    bool operator!=(Size rhs) const { return !(*this == rhs); }
};

struct Plan {
    Size size;
    bool limited = false;
};

// Bound both attachments together (RGBA8 + depth24, ~64 MiB at 4K),
// independently of what a driver advertises. Preserve the viewport aspect.
constexpr double kMaxPixels = 3840.0 * 2160.0;
inline Plan plan(Size viewport, int mode, int maxDimension) {
    if (viewport.width < 1 || viewport.height < 1 || maxDimension < 1 || !valid(mode)) {
        return {};
    }
    const double factor = mode < 0 ? -double(mode) / viewport.height : mode / 100.0;
    const double w = viewport.width * factor;
    const double h = viewport.height * factor;
    double cap = std::min({1.0, maxDimension / w, maxDimension / h,
                          std::sqrt(kMaxPixels / (w * h))});
    const auto pixels = [&cap](double px) {
        // Round requested sizes; round DOWN at limits to preserve the budget.
        return std::max(1, int(cap < 1.0 ? std::floor(px * cap) : std::round(px)));
    };
    Size effective{pixels(w), pixels(h)};
    if (double(effective.width) * effective.height > kMaxPixels) {
        // Rounding a request that barely fits the unrounded cap can exceed
        // the cap by a row or column. Also handle an extremely thin aspect.
        cap = std::min(cap, std::sqrt(kMaxPixels / (double(effective.width) * effective.height)));
        effective = {pixels(w), pixels(h)};
        if (double(effective.width) * effective.height > kMaxPixels) {
            if (effective.width > effective.height) effective.width = int(kMaxPixels / effective.height);
            else effective.height = int(kMaxPixels / effective.width);
        }
    }
    return {effective, cap < 1.0};
}

struct Sample {
    int mode = 100;
    Size viewport, rendered;
    bool offscreen = false, limited = false, fallback = false;
    bool operator==(const Sample& rhs) const {
        return mode == rhs.mode && viewport == rhs.viewport && rendered == rhs.rendered &&
               offscreen == rhs.offscreen && limited == rhs.limited && fallback == rhs.fallback;
    }
};

struct Meter {
    Sample frame;                // Candidate; only published after a successful swap.
    Sample presented;
    float fps = 0.0f;
    float baseline = 0.0f;

    void reset() { *this = {}; }
    void present(double now) {
        if (frame.rendered.width <= 0) {
            reset();
            return;
        }
        const double dt = now - previous_;
        if (!(frame == presented) || !(dt > 0.0) || dt > 1.0) {
            if (dt > 1.0 || frame.viewport != presented.viewport) {
                baseline = 0.0f;
            }
            presented = frame;
            fps = 0.0f;
            elapsed_ = 0.0;
            frames_ = 0;
        } else {
            elapsed_ += dt;
            ++frames_;
            if (elapsed_ >= 0.5) {
                fps = float(frames_ / elapsed_);
                elapsed_ = 0.0;
                frames_ = 0;
                if (frame.mode == 100 && !frame.fallback) {
                    baseline = fps;
                    baselineTime_ = now;
                }
            }
        }
        if (now - baselineTime_ > 30.0) baseline = 0.0f;
        previous_ = now;
    }

private:
    double previous_ = 0.0, elapsed_ = 0.0, baselineTime_ = 0.0;
    unsigned frames_ = 0;
};

} // namespace vv::scene_scale
