#pragma once

// The sides of a camera's view, to skip what cannot show in it. Only the
// four side planes: near and far are the distance ranges' business.

#include "core/math.h"

#include <cmath>

namespace scene {

class Frustum {
public:
    Frustum() = default;  // shows everything

    // From a world-to-clip matrix (projection x view, column vectors; the
    // planes as Gribb and Hartmann take them from its rows).
    explicit Frustum(const core::Mat4& viewProjection) {
        const float* m = viewProjection.m;
        const float signs[4][2] = {{0, 1}, {0, -1}, {1, 1}, {1, -1}};  // left, right, bottom, top
        for (int i = 0; i < 4; ++i) {
            const int row = int(signs[i][0]);
            const float s = signs[i][1];
            float p[4];
            for (int k = 0; k < 4; ++k) p[k] = m[12 + k] + s * m[row * 4 + k];
            const float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
            for (int k = 0; k < 4; ++k) planes_[i][k] = length > 0.0f ? p[k] / length : 0.0f;
        }
        on_ = true;
    }

    // Whether a sphere may show: not wholly outside a side.
    bool mayShow(const core::Vec3& centre, float radius) const {
        if (!on_) return true;
        for (const auto& p : planes_) {
            if (p[0] * centre.x + p[1] * centre.y + p[2] * centre.z + p[3] < -radius) return false;
        }
        return true;
    }

private:
    float planes_[4][4] = {};
    bool on_ = false;
};

} // namespace scene
