#pragma once

// Free roam's whole map (docs/port/free-roam.md): all the district's roads
// over the drive, the car an arrow on them. It keeps still, its longer side
// across the screen; the race map (RaceMap) is the one that turns.

#include "core/math.h"
#include "gfx/device.h"

#include <array>
#include <cstdint>
#include <vector>

namespace scene {

using RoadLines = std::vector<std::vector<std::array<float, 3>>>;  // assets::District::roadLines

// White ribbons along the roads, `half` cm to each side, flat at y = 0.
void roadRibbons(const RoadLines& roads, float half, std::vector<gfx::Vertex>& vertices,
                 std::vector<uint16_t>& indices);

class DistrictMap {
public:
    // Throws std::runtime_error when there are no roads.
    DistrictMap(gfx::Device& device, const RoadLines& roads);
    ~DistrictMap();
    DistrictMap(const DistrictMap&) = delete;
    DistrictMap& operator=(const DistrictMap&) = delete;

    // Over the layout area, `width` x `height` pixels, the roads fitted in
    // `room` of it (left, top, right, bottom: 0..1). The car is at `position`
    // (cm), facing `forward` (only x and z count), in `colour`.
    void draw(gfx::Device& device, float width, float height, const float room[4], core::Vec3 position,
              core::Vec3 forward, const float colour[3]) const;

private:
    struct Mesh {
        gfx::MeshId id = 0;
        uint32_t indexCount = 0;
    };
    Mesh ribbons(const RoadLines& roads, float half);

    gfx::Device& device_;
    Mesh roads_, edges_, arrow_, square_;
    core::Vec3 middle_{0, 0, 0};
    float across_ = 0, down_ = 0;  // the roads' extent on the screen, half of it, cm
    bool turned_ = false;          // x runs down the screen, not across
};

} // namespace scene
