#pragma once

// Something the viewer can draw and frame: a car or a track.

#include "core/math.h"
#include "gfx/device.h"

namespace scene {

class Model {
public:
    virtual ~Model() = default;

    // Opaque and alpha-tested parts first, then blended ones.
    virtual void draw(gfx::Device& device) const = 0;

    // Axis-aligned bounds of everything drawn, in world space (centimetres).
    virtual core::Vec3 boundsMin() const = 0;
    virtual core::Vec3 boundsMax() const = 0;

    // Lets the model set frame-wide state it owns (a track's sky colour,
    // lights and fog). The default leaves the viewer's settings.
    virtual void setupFrame(gfx::FrameParams& /*frame*/) const {}

    // Advances animations (scrolling and animated textures) to `seconds`
    // since the model was shown. The default has none.
    virtual void update(double /*seconds*/) {}
};

} // namespace scene
