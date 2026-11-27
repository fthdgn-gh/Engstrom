#pragma once

// --show-collision: what the physics touches, drawn over the track as lines,
// to compare with what the track and cars look like. The .cld walls in red
// (their foot and a line 1 m up; the physics makes them ±100 m tall), the
// cars' hulls in yellow and their boxes in cyan. Lines are depth-tested, so
// a wall line hidden behind a drawn barrier means the barrier stands in
// front of the wall the cars hit.

#include "assets/car/collision_shape.h"
#include "gfx/device.h"
#include "physics/collision_mesh.h"

#include <cstdint>
#include <vector>

namespace viewer {

class CollisionOverlay {
public:
    CollisionOverlay(gfx::Device& device, const physics::CollisionMesh& track);
    ~CollisionOverlay();
    CollisionOverlay(const CollisionOverlay&) = delete;
    CollisionOverlay& operator=(const CollisionOverlay&) = delete;

    void drawTrack(gfx::Device& device) const;
    // One car: `placement` maps its model frame (cm) to the track (Vehicle::placement).
    void drawCar(gfx::Device& device, const assets::CollisionShape& hull, const assets::CollisionShape& collidee,
                 const core::Mat4& placement);

private:
    struct Lines {
        gfx::MeshId mesh = 0;
        uint32_t indexCount = 0;
    };
    // The edges of a shape's triangles, made once per shape.
    const Lines& shapeLines(const assets::CollisionShape& shape);
    static void draw(gfx::Device& device, const Lines& lines, const core::Mat4& model, const float colour[4]);

    gfx::Device& device_;
    std::vector<Lines> walls_;  // in chunks: indices are 16-bit
    std::vector<std::pair<const assets::CollisionShape*, Lines>> shapes_;
};

} // namespace viewer
