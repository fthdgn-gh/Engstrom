#pragma once

// Geometry of body collisions, as the game's collision code does it: a
// body's hull (assets::CollisionShape) against one triangle of the track, a
// wall or another car's box. Everything is in one frame, in centimetres; the
// game works in the querying body's model frame. Decoding:
// docs/formats/car-dynamics.md, "Collisions".

#include "assets/car/collision_shape.h"
#include "core/math.h"

#include <cstdint>
#include <vector>

namespace physics {

struct Triangle {
    core::Vec3 v[3];
    core::Vec3 normal;  // unit, the front face
};

// Whether `p`, on the triangle's plane, is inside it (the game's edge test for rays).
bool insideTriangle(const Triangle& t, core::Vec3 p);

// Whether a sphere touches a triangle. One-sided as the game tests it: a
// sphere entirely behind the plane counts if it is over the triangle.
bool sphereTouchesTriangle(core::Vec3 centre, float radius, const Triangle& t);

// Whether hull triangle `h` cuts triangle `t` (a Möller interval
// test). On a cut: `point` on the line where the two planes meet, inside both
// triangles, and `depth` = how far h's deepest corner is behind t's plane.
bool trianglesCross(const Triangle& h, const Triangle& t, core::Vec3& point, float& depth);

struct HullHit {
    core::Vec3 point;  // where the hull cuts the triangle
    float depth = 0;   // > 0 when the hull reaches behind the triangle
};

// Every triangle of `hull` that cuts `t`, each
// tested once, found through the hull's sphere tree. Nothing when the hull
// has no tree, or when `t` lies entirely below the hull's lowest point.
// `visited` is scratch space kept between calls.
void hullAgainstTriangle(const assets::CollisionShape& hull, const Triangle& t, std::vector<uint8_t>& visited,
                         std::vector<HullHit>& hits);

// A hull or box triangle as a Triangle, in the shape's own frame.
Triangle shapeTriangle(const assets::CollisionShape& shape, uint32_t index);

} // namespace physics
