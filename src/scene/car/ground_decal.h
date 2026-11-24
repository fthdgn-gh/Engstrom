#pragma once

// A car's ground decal: the drop shadow and the neon underglow (one per
// car), or at night the headlights' pool of light ahead of it
// (docs/formats/effects.md, "Car shadow and neon"). Every
// frame it takes the track's collision triangles under its footprint
// (normal.y > 0.5, not wholly above the car's roof), lifts them 5 cm, maps
// them to the footprint (u left to right, v rear to front, or front to rear
// when flipped) and clips them to it, then draws them with the shadow
// texture (if any) and with the second texture added in its colour (the
// neon, or the headlights' beam). The footprint is flat on the ground and
// turned with the car's heading only.
// Docs: docs/formats/effects.md, "Car shadow and neon".

#include "core/math.h"
#include "gfx/device.h"

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace scene {

class GroundDecal {
public:
    // A ground triangle in world space (cm) and its normal's y.
    struct Triangle {
        std::array<core::Vec3, 3> corners;
        float normalY = 1;
    };
    // The triangles whose extent on the ground overlaps the box (x, z).
    using GroundQuery = std::function<void(float minX, float minZ, float maxX, float maxZ, std::vector<Triangle>& out)>;

    // A box in the car's space (cm), its y range only used for the roof.
    struct Footprint {
        core::Vec3 min, max;
    };
    // The shadow's: the car's bounds 1.25 x wider and 1.1 x longer about
    // the model's origin.
    static Footprint shadowFootprint(const core::Vec3& boundsMin, const core::Vec3& boundsMax);
    // The headlights' beam: 7 x the car's width, from 0.8 x its front to
    // three car lengths ahead (the game also scales x by 1.2
    // first, a value it never uses).
    static Footprint headlightFootprint(const core::Vec3& boundsMin, const core::Vec3& boundsMax);

    // `shadow` and `neon`: draw call templates (texture, blend...); a
    // texture of 0 leaves that pass out. `flipV`: v runs front to rear
    // (a flag the game sets with the texture).
    GroundDecal(gfx::Device& device, const Footprint& footprint, const gfx::DrawCall& shadow, const gfx::DrawCall& neon,
                bool flipV = false);
    ~GroundDecal();
    GroundDecal(const GroundDecal&) = delete;
    GroundDecal& operator=(const GroundDecal&) = delete;

    // Rebuilds the geometry under a car placed at `placement`.
    void update(const core::Mat4& placement, const GroundQuery& ground);
    // The second texture's colour this frame, RGBA 0..255 (the neon's);
    // alpha 0: off.
    void setNeonColour(const float rgba[4]);
    bool hasNeon() const { return neon_.texture != 0; }
    void draw(gfx::Device& device) const;

private:
    gfx::Device& device_;
    core::Vec3 min_, max_;
    bool flipV_ = false;
    gfx::DrawCall shadow_, neon_;
    gfx::MeshId mesh_ = 0;
    uint32_t indexCount_ = 0;
    std::vector<Triangle> scratch_;
};

} // namespace scene
