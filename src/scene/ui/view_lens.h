#pragma once

// The lens of a UI window's 3D view (Begin3d; the race list's car and map):
// the game sets a horizontal angle of 0.35 pi x the view's zoom and a fixed
// shape, 4:3 (with its widescreen option: the angle x 4/3, 16:9, and the
// vertical angle x 1.15), whatever the element's rectangle; the picture is
// then stretched into the rectangle. docs/formats/ui-windows.md, "3D views".

#include <cmath>

namespace scene {

struct ViewLens {
    float horizontal = 0, vertical = 0;  // radians across, top to bottom
};

inline ViewLens viewLens(float zoom, bool widescreen) {
    constexpr float kPi = 3.14159265f;
    ViewLens lens;
    lens.horizontal = 0.35f * zoom * kPi * (widescreen ? 4.0f / 3.0f : 1.0f);
    const float shape = widescreen ? 0.5625f : 0.75f;  // height over width
    lens.vertical = 2.0f * std::atan(std::tan(lens.horizontal * 0.5f) * shape) * (widescreen ? 1.15f : 1.0f);
    return lens;
}

} // namespace scene
