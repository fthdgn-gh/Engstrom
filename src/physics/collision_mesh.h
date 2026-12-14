#pragma once

// A track's collision (assets::TrackCollision): its ground triangles and its
// walls, with ray casts and box queries through a uniform grid over the
// ground plane built at load. The game has its own quadtree in the .cld
// file; the queries find the same triangles and walls, and gatherInOrder
// walks the quadtree itself where the game's order matters.
// Units: centimetres, as the track.

#include "assets/track/track_collision.h"

#include <array>
#include <cstdint>
#include <vector>

namespace physics {

struct RayHit {
    float distance = 0;  // along the ray, cm
    float point[3]{};
    float normal[3]{};     // the triangle's, facing the ray's origin
    uint32_t surface = 0;  // TrackCollision::surfaces index
    uint32_t triangle = 0;
};

// A wall segment from the .cld edges: vertical, between two points, facing
// the road. It spans from y + surface.low to y + surface.high at each end.
struct Wall {
    std::array<float, 3> from{}, to{};
    std::array<float, 3> normal{};  // horizontal, unit
    uint32_t surface = 0;
};

class CollisionMesh {
public:
    explicit CollisionMesh(assets::TrackCollision collision, float cellSize = 1000.0f);

    // The nearest triangle the segment from `origin` along `direction` (unit)
    // hits within `maxDistance`; both faces count.
    bool raycast(const float origin[3], const float direction[3], float maxDistance, RayHit& hit) const;

    // The nearest wall the segment from `origin` to `end` passes through from
    // its front (road) side, each wall spanning low..high about its points as
    // the physics sees it; walls the origin is behind do not count (the
    // game's test for the chase camera). `hit.triangle` is the wall's index.
    bool raycastWalls(const float origin[3], const float end[3], RayHit& hit) const;

    // Height of the ground below (x, z) searched from `fromY` down `depth` cm.
    // The game's own ground query starts at y = 1e6 and looks
    // 2e6 down: the topmost surface (a bridge over a road, a tunnel's roof).
    bool groundHeight(float x, float z, float fromY, float& y, float depth = 100000.0f) const;

    // The triangles and walls whose extent on the ground plane overlaps the
    // box, each once (indices into data().triangles and walls()).
    void gather(float minX, float minZ, float maxX, float maxZ, std::vector<uint32_t>& triangles,
                std::vector<uint32_t>& walls) const;

    // The game's own gather (docs/formats/track.md, "Collision (.cld)"): the
    // triangles over the box in the order its quadtree walk meets them, each
    // once, as the game tests a body against the track. Each body keeps
    // where its last walk could start (the deepest node holding its box);
    // the next walk starts there if the box is still inside, else at the
    // root. `seen` is scratch, one byte a triangle, left all zero.
    struct GatherStart {
        const CollisionMesh* mesh = nullptr;  // whose node it is
        bool valid = false;
        uint32_t node = 0;
        float minX = 0, minZ = 0, maxX = 0, maxZ = 0;
    };
    bool hasIndex() const { return !c_.index.nodes.empty(); }
    void gatherInOrder(float minX, float minZ, float maxX, float maxZ, GatherStart& start,
                       std::vector<uint32_t>& triangles, std::vector<uint8_t>& seen) const;
    // Whether the segment from `from` to `to` crosses the triangle (either
    // face) with its depth (the length left past the triangle, along the
    // segment) still positive once the surface's ground offset is added:
    // what the game reports as a hit.
    bool segmentCrosses(uint32_t triangle, const float from[3], const float to[3]) const;

    const assets::TrackCollision& data() const { return c_; }
    const std::vector<Wall>& walls() const { return walls_; }
    // A triangle's or wall's surface; the default surface for a bad index.
    const assets::CollisionSurface& surface(uint32_t index) const;

private:
    void cellRange(float minX, float minZ, float maxX, float maxZ, int& x0, int& z0, int& x1, int& z1) const;

    assets::TrackCollision c_;
    float cell_;
    float minX_ = 0, minZ_ = 0;
    int columns_ = 0, rows_ = 0;
    std::vector<std::vector<uint32_t>> cells_;  // triangle indices per cell
    std::vector<Wall> walls_;
    std::vector<std::vector<uint32_t>> wallCells_;  // wall indices per cell
};

// A flat floor at y = 0 reaching `halfSize` cm each way from the origin (the
// front end's car scenes: the dynamometer, the test drive's cut scene).
CollisionMesh flatGround(float halfSize = 20000.0f);

} // namespace physics
