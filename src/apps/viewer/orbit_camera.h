#pragma once

// The viewer's own camera: it orbits a target (drag turns it, the wheel
// zooms, right-drag pans).

#include "core/math.h"
#include "scene/model.h"

#include <algorithm>
#include <cmath>

namespace viewer {

constexpr float kPi = 3.14159265f;

struct OrbitCamera {
    core::Vec3 target;
    float distance = 600.0f;
    float yaw = 0.6f;     // radians around the vertical axis
    float pitch = 0.25f;  // radians above the horizon

    void frame(const scene::Model& model) {
        const core::Vec3 lo = model.boundsMin(), hi = model.boundsMax();
        target = (lo + hi) * 0.5f;
        const core::Vec3 size = hi - lo;
        distance = std::max({size.x, size.y, size.z}) * 1.4f + 100.0f;
    }

    core::Vec3 eye() const {
        const core::Vec3 offset = {std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
        return target + offset * distance;
    }

    core::Mat4 view() const { return core::Mat4::lookAt(eye(), target, {0, 1, 0}); }

    // Moves the target in the view plane: x along the camera's right, y up.
    void pan(float x, float y) {
        const core::Vec3 right = {std::cos(yaw), 0.0f, -std::sin(yaw)};
        target = target + right * (x * distance * 0.002f);
        target.y += y * distance * 0.002f;
    }
};

} // namespace viewer
