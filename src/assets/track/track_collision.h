#pragma once

// Track collision (<track>_<world>.cld in the track archive): the ground and
// walls cars drive on, as triangles with their planes.
// Format: docs/formats/track.md, "Collision (.cld)".

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace assets {

// A surface record. Collision reads mu, restitution,
// low and high in its track queries; `type` and `unknown` are not read there.
struct CollisionSurface {
    uint32_t type = 0;  // 0, 1, 2 seen
    float mu = 1.0f;    // grip, multiplies the contact's Mu (1.0 road, 0.8-0.9 others)
    float restitution = 1.0f;
    float unknown = 0;  // always 0
    // Ground triangles: a `low` of -100 or more lowers the surface by -low cm
    // (wheels sink into grass and gravel). Walls on this surface span
    // low..high cm about their points' height.
    float low = -10000.0f, high = 10000.0f;

    // How far hits on a ground triangle of this surface move along its normal, cm.
    float groundOffset() const { return low < -100.0f ? 0.0f : low; }
};

struct CollisionTriangle {
    std::array<uint32_t, 3> vertices{};
    std::array<float, 3> normal{};  // unit, from the vertices' winding (mostly up for the ground)
    uint8_t surface = 0;            // index into TrackCollision::surfaces
};

// Walls, as polylines: edge i runs from its point to edge i + 1's point,
// unless it ends a chain (normal w is not 1). The normal is horizontal,
// facing the road. 32 bytes each, then a surface byte per edge.
struct CollisionEdge {
    std::array<float, 4> point{}, normal{};
    uint8_t surface = 0;  // index into TrackCollision::surfaces (always 0 in the shipped tracks)

    bool endsChain() const { return normal[3] < 0.9999f || normal[3] > 1.0001f; }
};

struct TrackCollision {
    std::vector<CollisionSurface> surfaces;
    std::vector<std::array<float, 3>> vertices;  // cm, track space
    std::vector<CollisionTriangle> triangles;
    std::vector<CollisionEdge> edges;
    // The game's spatial index follows (about 1 MB); not decoded, the port
    // builds its own.
};

TrackCollision parseTrackCollision(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
