// Tests for physics::CollisionMesh ray casts, walls and box queries on a
// small hand-made track.

#include "physics/collision_mesh.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

} // namespace

int main() {
    // A 40 m x 40 m flat road at y = 100 cm, and a 2 m high step beyond x = 2000.
    assets::TrackCollision c;
    c.surfaces.resize(2);
    c.vertices = {{0, 100, 0},    {2000, 100, 0}, {2000, 100, 4000}, {0, 100, 4000},
                  {2000, 300, 0}, {4000, 300, 0}, {4000, 300, 4000}, {2000, 300, 4000}};
    auto add = [&](uint32_t a, uint32_t b, uint32_t d, uint8_t surface) {
        assets::CollisionTriangle t;
        t.vertices = {a, b, d};
        t.normal = {0, 1, 0};
        t.surface = surface;
        c.triangles.push_back(t);
    };
    add(0, 2, 1, 0);
    add(0, 3, 2, 0);
    add(4, 6, 5, 1);
    add(4, 7, 6, 1);
    const physics::CollisionMesh mesh(c, 500.0f);

    float y = 0.0f;
    check(mesh.groundHeight(1000, 1000, 500, y) && std::fabs(y - 100) < 1e-3f, "flat road at 100 cm");
    check(mesh.groundHeight(3000, 3000, 500, y) && std::fabs(y - 300) < 1e-3f, "the step at 300 cm");
    check(!mesh.groundHeight(5000, 1000, 500, y), "off the track: no ground");
    check(!mesh.groundHeight(1000, 1000, 50, y), "below the road: nothing further down");

    physics::RayHit hit;
    const float origin[3] = {3000, 1000, 2000}, down[3] = {0, -1, 0};
    check(mesh.raycast(origin, down, 2000, hit) && hit.surface == 1 && std::fabs(hit.distance - 700) < 1e-3f,
          "ray hits the step's surface 7 m down");
    check(hit.normal[1] > 0.99f, "normal faces up, towards the ray");
    check(!mesh.raycast(origin, down, 500, hit), "a short ray stops before the ground");

    // Walls: two chains of edges. A chain's last edge has normal w != 1 and
    // makes no wall to the next chain's first point.
    auto edge = [](float x, float z, float w) {
        assets::CollisionEdge e;
        e.point = {x, 100, z, 1};
        e.normal = {0, 0, 1, w};
        return e;
    };
    c.edges = {edge(0, 100, 1), edge(1000, 100, 1), edge(2000, 100, 0.25f),  // chain 1: two walls
               edge(0, 3900, 1), edge(4000, 3900, 0.5f)};                    // chain 2: one wall
    const physics::CollisionMesh walled(c, 500.0f);
    check(walled.walls().size() == 3, "three walls from two chains of edges");
    check(walled.walls()[1].from[0] == 1000 && walled.walls()[1].to[0] == 2000, "a wall runs to the next edge");
    std::vector<uint32_t> tris, walls;
    walled.gather(1400, 0, 1600, 200, tris, walls);
    check(walls.size() == 1 && walls[0] == 1, "a box query finds the wall it crosses, once");
    check(tris.size() == 2, "and the road triangles under it");
    walled.gather(2100, 2000, 2200, 2100, tris, walls);
    check(walls.empty(), "no wall between the chains");
    check(walled.surface(1).mu == 1.0f && walled.surface(200).low == -10000.0f, "surfaces, with a default");

    // The chase camera's wall test: walls facing +z at z = 100 and z = 3900.
    const float inFront[3] = {500, 150, 1000}, behind[3] = {500, 150, -500};
    check(walled.raycastWalls(inFront, behind, hit) && hit.triangle == 0 && std::fabs(hit.point[2] - 100) < 1e-3f &&
              std::fabs(hit.distance - 900) < 1e-2f,
          "a segment from the road through a wall hits it");
    check(!walled.raycastWalls(behind, inFront, hit), "from behind a wall: no hit");
    const float alongA[3] = {500, 150, 1000}, alongB[3] = {1500, 150, 1200};
    check(!walled.raycastWalls(alongA, alongB, hit), "a segment that stays in front: no hit");
    const float between[3] = {500, 150, 3000}, beyond[3] = {500, 150, 5000};
    check(!walled.raycastWalls(between, beyond, hit), "the far wall faces away from the segment: no hit");
    const float past[3] = {2500, 150, 1000}, pastEnd[3] = {2500, 150, -500};
    check(!walled.raycastWalls(past, pastEnd, hit), "beyond a chain's last point: no wall");

    // The game's quadtree gather: a root split at (2000, 2000) over four
    // leaves, which list the road's triangles 1, 0 and the step's 3, 2 (and
    // again in the far leaves). The walk meets them in the tree's order,
    // each once, and remembers the deepest node holding a small box.
    {
        assets::TrackCollision q = c;
        q.index.minX = q.index.minZ = 0;
        q.index.maxX = q.index.maxZ = 4000;
        q.index.nodes.resize(5);
        q.index.nodes[0].splitX = q.index.nodes[0].splitZ = 2000;
        q.index.nodes[0].children = {1, 2, 3, 4};
        const std::vector<std::vector<uint32_t>> leaves = {{1, 0}, {3, 2}, {0, 1}, {2, 3}};
        for (size_t i = 0; i < 4; ++i) {
            assets::CollisionQuadNode& leaf = q.index.nodes[i + 1];
            leaf.leaf = true;
            leaf.firstTriangle = uint32_t(q.index.triangles.size());
            leaf.triangleCount = uint32_t(leaves[i].size());
            q.index.triangles.insert(q.index.triangles.end(), leaves[i].begin(), leaves[i].end());
        }
        const physics::CollisionMesh indexed(q, 500.0f);
        physics::CollisionMesh::GatherStart start;
        std::vector<uint32_t> found;
        std::vector<uint8_t> seen;
        indexed.gatherInOrder(-10, -10, 4010, 4010, start, found, seen);
        check(found == std::vector<uint32_t>{1, 0, 3, 2}, "quadtree gather: the tree's order, each triangle once");
        check(!start.valid, "quadtree gather: a box over the whole tree starts at the root next time");
        indexed.gatherInOrder(100, 100, 500, 500, start, found, seen);
        check(found == std::vector<uint32_t>{1, 0} && start.valid && start.node == 1,
              "quadtree gather: a box inside the first leaf is remembered there");
        indexed.gatherInOrder(100, 2500, 500, 2900, start, found, seen);
        check(found == std::vector<uint32_t>{0, 1} && start.valid && start.node == 3,
              "quadtree gather: a box outside the remembered node walks from the root");
        bool clear = true;
        for (uint8_t s : seen) clear = clear && s == 0;
        check(clear, "quadtree gather: the scratch marks are cleared");
        const float from[3] = {500, 500, 3000}, to[3] = {500, -500, 3000};
        check(indexed.segmentCrosses(1, from, to) && !indexed.segmentCrosses(0, from, to),
              "a wheel ray crosses the triangle under it only");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
