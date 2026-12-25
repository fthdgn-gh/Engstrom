#pragma once

// Free roam (docs/port/free-roam.md): a track object's mesh as the separate
// things in it (a billboard, a truck, a length of guard rail), to leave out
// whole those that stand in the way.

#include "assets/track/district.h"
#include "core/math.h"
#include "gfx/device.h"

#include <array>
#include <cstdint>
#include <vector>

namespace scene {

struct RoadsidePiece {
    struct Face {                      // a triangle, or a line
        size_t first = 0;              // its first index
        std::array<int, 9> corners{};  // its places in the world, whole cm, sorted: the same face elsewhere is equal
        bool inTheWay = false;         // of a race route's road
        bool inTheStreet = false;      // of a city street (District::blocksStreet)
    };
    std::vector<Face> faces;
    core::Vec3 min{1e30f, 1e30f, 1e30f}, max{-1e30f, -1e30f, -1e30f};  // its box in the world
    bool inTheWay = false;                                             // some of its faces are
    bool inTheStreet = false;                                          // some are

    // Too long to go whole: a rail beside the road that at its end crosses another.
    bool isLong() const { return max.x - min.x > 2500.0f || max.z - min.z > 2500.0f; }
    // Whether the other's middle is in this one's box, or just beside it.
    bool holds(const RoadsidePiece& other) const;
};

// `corners`: 3 for a triangle list, 2 for a line list. Faces that share a
// corner's place are one piece.
std::vector<RoadsidePiece> roadsidePieces(const std::vector<gfx::Vertex>& vertices,
                                          const std::vector<uint16_t>& indices, size_t corners, const core::Mat4& model,
                                          const assets::District& district);

} // namespace scene
