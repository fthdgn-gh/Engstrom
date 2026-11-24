// Tests for the body collision geometry (physics/body_collision.h) and the
// .ocd reader, on hand-made shapes.

#include "physics/body_collision.h"
#include "assets/car/collision_shape.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

using core::Vec3;

// A ground triangle at y = 0, large, facing up.
physics::Triangle ground() {
    return {{{-1000, 0, -1000}, {0, 0, 1000}, {1000, 0, -1000}}, {0, 1, 0}};
}

void put(std::vector<uint8_t>& out, uint32_t v) {
    uint8_t b[4];
    std::memcpy(b, &v, 4);
    out.insert(out.end(), b, b + 4);
}
void put(std::vector<uint8_t>& out, float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    put(out, u);
}

} // namespace

int main() {
    // A hull triangle standing up through the ground, 5 cm deep at its lowest.
    const physics::Triangle h = {{{-10, -5, 0}, {10, -5, 0}, {0, 40, 0}}, {0, 0, -1}};
    Vec3 point;
    float depth = 0;
    check(physics::trianglesCross(h, ground(), point, depth), "a triangle through the ground cuts it");
    std::printf("  point (%.2f, %.2f, %.2f), depth %.2f\n", point.x, point.y, point.z, depth);
    check(std::fabs(depth - 5.0f) < 1e-4f, "depth: its lowest corner below the plane");
    check(std::fabs(point.y) < 1e-3f && std::fabs(point.x) < 10.0f, "the point is on the cut, inside both");

    // Clear above, or entirely below: no cut.
    const physics::Triangle above = {{{-10, 5, 0}, {10, 5, 0}, {0, 40, 0}}, {0, 0, -1}};
    const physics::Triangle below = {{{-10, -50, 0}, {10, -50, 0}, {0, -5, 0}}, {0, 0, -1}};
    check(!physics::trianglesCross(above, ground(), point, depth), "above the ground: no cut");
    check(!physics::trianglesCross(below, ground(), point, depth), "entirely below: no cut (as coded)");

    // Beside the ground triangle: the planes cross but the triangles do not meet.
    const physics::Triangle beside = {{{5000, -5, 0}, {5020, -5, 0}, {5010, 40, 0}}, {0, 0, -1}};
    check(!physics::trianglesCross(beside, ground(), point, depth), "beside the triangle: no cut");

    // A long wall whose stretch along the cut is centred 500 m away: the
    // point is still kept on the hull triangle.
    const physics::Triangle wall = {{{-1000, -100000, 100}, {200000, -100000, 100}, {-1000, 100000, 100}}, {0, 0, -1}};
    const physics::Triangle nose = {{{-50, 20, 90}, {50, 20, 90}, {0, 20, 110}}, {0, 1, 0}};
    check(physics::trianglesCross(nose, wall, point, depth), "a hull triangle through a wall cuts it");
    check(std::fabs(point.x) <= 50.0f && std::fabs(point.z - 100.0f) < 1e-2f, "the point is on the hull triangle");
    check(std::fabs(depth - 10.0f) < 1e-3f, "depth: 10 cm through the wall");

    check(physics::sphereTouchesTriangle({0, 10, 0}, 15, ground()), "a sphere over the triangle touches it");
    check(!physics::sphereTouchesTriangle({0, 20, 0}, 15, ground()), "a sphere clear above does not");
    check(physics::sphereTouchesTriangle({0, -50, 0}, 15, ground()), "one below the plane counts (one-sided)");
    check(physics::sphereTouchesTriangle({1005, 5, -1000}, 15, ground()), "one by a corner touches the edge");

    // An .ocd: a one-triangle hull with a root and a leaf.
    std::vector<uint8_t> file;
    put(file, 3u);
    const float pts[3][3] = {{-10, -5, 0}, {10, -5, 0}, {0, 40, 0}};
    for (const auto& p : pts) {
        for (float f : p) put(file, f);
        put(file, 1.0f);
    }
    put(file, 1u);
    for (uint32_t i : {0u, 1u, 2u, 0u}) put(file, i);
    for (float f : {0.0f, 0.0f, -1.0f, 1.0f}) put(file, f);
    put(file, 1u);
    put(file, 0u);
    put(file, 2u);
    for (int node = 0; node < 2; ++node) {
        for (float f : {0.0f, 10.0f, 0.0f, 1.0f, 40.0f, 0.0f, 0.0f, 0.0f}) put(file, f);
        put(file, uint32_t(-1));                   // next
        put(file, node == 0 ? 1u : uint32_t(-1));  // child
        put(file, node == 0 ? 1u : 0u);            // first (inner: end of its range)
        put(file, node == 0 ? 0u : 1u);            // count
    }
    const assets::CollisionShape hull = assets::parseCollisionShape(file, "test.ocd");
    check(hull.points.size() == 3 && hull.triangles.size() == 1 && hull.nodes.size() == 2, "the .ocd parses");
    check(hull.minY == -5.0f, "its lowest point");
    check(hull.nodes[0].child == 1 && hull.nodes[1].count == 1, "its sphere tree");

    std::vector<uint8_t> visited;
    std::vector<physics::HullHit> hits;
    physics::hullAgainstTriangle(hull, ground(), visited, hits);
    check(hits.size() == 1 && std::fabs(hits[0].depth - 5.0f) < 1e-4f, "the hull hits the ground once, 5 cm deep");
    hits.clear();
    const physics::Triangle deep = {{{-1000, -100, -1000}, {0, -100, 1000}, {1000, -100, -1000}}, {0, 1, 0}};
    physics::hullAgainstTriangle(hull, deep, visited, hits);
    check(hits.empty(), "ground below the hull's lowest point is skipped");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
