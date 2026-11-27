#pragma once

// A car's projected shadow, drawn with the SHADOWS option on (by day: the
// sun's; docs/formats/effects.md, "Car shadow and neon"). Each frame the
// car's shadow casters (its dedicated low-detail groups, scene::CarModel::
// drawSilhouette) are drawn white into a 256-square texture by an
// orthographic camera looking along the light from just behind the car's
// bounding sphere; the track's collision triangles around the car get that
// texture projected onto them along the light, and are drawn darkened by
// it at a quarter strength.

#include "core/math.h"
#include "gfx/device.h"
#include "scene/car/car_model.h"
#include "scene/car/ground_decal.h"

#include <cstdint>
#include <vector>

namespace scene {

class ProjectedShadow {
public:
    explicit ProjectedShadow(gfx::Device& device);
    ~ProjectedShadow();
    ProjectedShadow(const ProjectedShadow&) = delete;
    ProjectedShadow& operator=(const ProjectedShadow&) = delete;

    // Outside a frame: the silhouette of `car` (as placed now) seen along
    // `light` (the way the light travels, LightDirection1), and the ground
    // under it. `strength` 0..1 (the car's light level; 0: nothing).
    // `widescreen`: the game's camera is 1.333 x wider then while the
    // texture's mapping is not, which narrows the shadow across.
    void update(const CarModel& car, const core::Vec3& light, float strength, bool widescreen,
                const GroundDecal::GroundQuery& ground);
    // Whether it is near enough to `eye` to be drawn (the game's ~100 m).
    bool inRange(const CarModel& car, const core::Vec3& eye);
    void clear() { indexCount_ = 0; }
    // In the frame, before the car's decal shadow.
    void draw(gfx::Device& device) const;

private:
    void centre(const CarModel& car, core::Vec3& c, float& r);

    gfx::Device& device_;
    gfx::TextureId target_ = 0;
    gfx::MeshId mesh_ = 0;
    uint32_t indexCount_ = 0;
    bool haveOffset_ = false;
    core::Vec3 offset_;  // the sphere's centre from the car's position, in world axes as first placed
    std::vector<GroundDecal::Triangle> scratch_;
};

} // namespace scene
