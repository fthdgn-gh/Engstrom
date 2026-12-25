// A district joined from its routes (docs/port/free-roam.md): on a ground of
// a crossroads' size, two routes that each wall the other's road off.

#include "assets/track/district.h"

#include <cstdio>

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    if (!ok) ++failures;
}

// A square of ground, 100 m a side, its corner at the origin.
assets::TrackCollision ground() {
    assets::TrackCollision c;
    c.surfaces.resize(1);
    c.vertices = {{0, 0, 0}, {10000, 0, 0}, {10000, 0, 10000}, {0, 0, 10000}};
    assets::CollisionTriangle a, b;
    a.vertices = {0, 2, 1};
    b.vertices = {0, 3, 2};
    a.normal = b.normal = {0, 1, 0};
    c.triangles = {a, b};
    return c;
}

void wall(assets::TrackCollision& c, float x0, float z0, float x1, float z1, float nx, float nz) {
    assets::CollisionEdge e;
    e.point = {x0, 0, z0, 1};
    e.normal = {nx, 0, nz, 1};
    c.edges.push_back(e);
    e.point = {x1, 0, z1, 1};
    e.normal = {nx, 0, nz, 0};
    c.edges.push_back(e);
}

assets::SplinePoint at(float x, float z) {
    assets::SplinePoint p;
    p.position[0] = x;
    p.position[2] = z;
    return p;
}

} // namespace

int main() {
    // One road along x, one along z, both 20 m wide, crossing in the middle.
    assets::DistrictRoute east{ground(), {}}, north{ground(), {}};
    wall(east.collision, 0, 4000, 10000, 4000, 0, 1);
    wall(east.collision, 0, 6000, 10000, 6000, 0, -1);
    east.spline.splines["CENTRE"] = {at(500, 5000), at(5000, 5000), at(9500, 5000)};
    wall(north.collision, 4000, 0, 4000, 10000, 1, 0);
    wall(north.collision, 6000, 0, 6000, 10000, -1, 0);
    north.spline.splines["CENTRE"] = {at(5000, 500), at(5000, 5000), at(5000, 9500)};

    const assets::District d({east, north});
    check(d.open(5000, 5000) && d.open(1000, 5000) && d.open(5000, 1000), "both roads are open");
    check(!d.open(2000, 2000) && !d.open(8000, 8000), "the blocks between them are not");
    check(!d.open(-500, 5000) && !d.open(5000, 20000), "nor what lies off the ground");
    check(d.inTheWay(5000, 4000) && !d.inTheWay(2000, 4000), "a barrier across a road is in the way, one beside not");
    check(d.openArea() > 1.6f * d.firstRouteArea(), "there is more to drive than one route");
    check(d.roads().size() == 4, "the roads' points, with a way along each");
    size_t runs = 0;
    for (const auto& line : d.roadLines()) runs += line.size() == 3;
    check(runs == 2, "a line to map for each road, unbroken");
    assets::DistrictRoute loop = east;
    loop.spline.splines["CENTRE"] = {at(500, 5000), at(3000, 5000), at(3000, 5500), at(500, 5500)};
    const auto closed = assets::District({loop}).roadLines();
    check(closed.size() == 1 && closed[0].size() == 5 && closed[0].front() == closed[0].back(), "a loop's line closes");

    // No wall crosses either road; the blocks keep theirs.
    bool across = false;
    size_t beside = 0;
    const auto& edges = d.collision().edges;
    for (size_t i = 0; i + 1 < edges.size(); i += 2) {
        for (float t = 0.05f; t < 1; t += 0.1f) {
            const float x = edges[i].point[0] + (edges[i + 1].point[0] - edges[i].point[0]) * t;
            const float z = edges[i].point[2] + (edges[i + 1].point[2] - edges[i].point[2]) * t;
            const bool inX = x > 4500 && x < 5500, inZ = z > 4500 && z < 5500;
            const bool atEnd = x < 10 || x > 9990 || z < 10 || z > 9990;
            across = across || ((inX || inZ) && !atEnd);
        }
        beside += edges[i].point[0] != edges[i + 1].point[0] || edges[i].point[2] != edges[i + 1].point[2];
    }
    check(!across && beside >= 8, "the walls across the roads are gone, those beside them stay");
    const assets::District::Reach reach = d.reach(east);
    check(reach.outside == 0 && reach.area > 0.95f * d.openArea(), "all of it is reached, and nothing else");

    check(assets::isReverseRoute("campbell_R1_rev") && assets::isReverseRoute("Downtown_P2P_REV") &&
              !assets::isReverseRoute("Engstrom_Cruise01"),
          "reverse routes by their names");
    return failures ? 1 : 0;
}
