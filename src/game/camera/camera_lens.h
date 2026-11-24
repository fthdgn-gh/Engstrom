#pragma once

// The game's field of view (docs/formats/cameras.md, "Field of view").
// Cameras give a scale (the chase camera 1.0, the intro shots their keys'
// value, the pre-start sweep 0.5); 1.0 is 1.16235 rad (66.6 degrees) across
// at 4:3. The projection takes the horizontal and the vertical angle
// separately, and the "widescreen" option (registry) widens
// both: then the picture is not square-pixel. Docs: docs/formats/cameras.md.

#include <cmath>

namespace game {

struct CameraLens {
    float horizontal = 0, vertical = 0;  // radians

    static constexpr float kScaleToRadians = 1.16235f;
    static constexpr float kWideHorizontal = 1.333f;
    static constexpr float kWideVertical = 1.15f;

    // `scale`: the camera's FOV scale; `width`, `height`: the screen.
    static CameraLens of(float scale, float width, float height, bool widescreen) {
        CameraLens l;
        l.horizontal = scale * kScaleToRadians * (widescreen ? kWideHorizontal : 1.0f);
        l.vertical = 2.0f * std::atan(std::tan(l.horizontal * 0.5f) * height / width);
        if (widescreen) l.vertical *= kWideVertical;
        return l;
    }
};

} // namespace game
