#include "physics/body_collision.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace physics {

namespace {

using core::Vec3;

constexpr float kEpsilon = 1.1920929e-7f;

Vec3 toVec(const std::array<float, 3>& a) {
    return {a[0], a[1], a[2]};
}

// Whether the segment a-b passes within `radius` of `c`.
bool segmentTouchesSphere(Vec3 a, Vec3 b, Vec3 c, float radius) {
    const Vec3 ab = b - a;
    const float len2 = core::dot(ab, ab);
    const float t = len2 > 0.0f ? std::clamp(core::dot(c - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    const Vec3 d = c - (a + ab * t);
    return core::dot(d, d) <= radius * radius;
}

// Where a triangle crosses the other's plane, as an interval along the line
// direction (positions `p`, signed distances `d` from that plane). The corner
// alone on its side is found from the signs, as the game finds it; `cross`, if
// given, receives the crossing point on the first edge. False when an edge
// is parallel to the plane.
bool interval(const float p[3], const float d[3], const Vec3 v[3], float& a0, float& a1, Vec3* cross) {
    // Edges (i -> j) and (k -> j) cross; j is the lone corner.
    int i, j, k;
    if (d[0] * d[1] < 0.0f) {
        if (d[2] * d[1] < 0.0f) {
            i = 0, j = 1, k = 2;
        } else {
            i = 1, j = 0, k = 2;
        }
    } else {
        i = 0, j = 2, k = 1;
    }
    if (d[i] == d[j] || d[k] == d[j]) return false;
    const float t = d[i] / (d[i] - d[j]);
    a0 = p[i] + (p[j] - p[i]) * t;
    a1 = p[k] + (p[j] - p[k]) * (d[k] / (d[k] - d[j]));
    if (cross) *cross = v[i] + (v[j] - v[i]) * t;
    return true;
}

// Mixed signs: some corner strictly in front, some strictly behind.
bool straddles(const float d[3]) {
    const bool allFront = d[0] >= 0.0f && d[1] >= 0.0f && d[2] >= 0.0f;
    const bool allBack = d[0] <= 0.0f && d[1] <= 0.0f && d[2] <= 0.0f;
    return !allFront && !allBack;
}

void walk(const assets::CollisionShape& hull, int node, const Triangle& t, std::vector<uint8_t>& visited,
          std::vector<HullHit>& hits) {
    const assets::CollisionShapeNode& n = hull.nodes[size_t(node)];
    for (int c = n.child; c != -1; c = hull.nodes[size_t(c)].next) {
        const assets::CollisionShapeNode& child = hull.nodes[size_t(c)];
        if (sphereTouchesTriangle(toVec(child.centre), child.radius, t)) walk(hull, c, t, visited, hits);
    }
    for (int32_t e = n.first; e < n.first + n.count; ++e) {
        const uint32_t index = hull.indices[size_t(e)];
        if (visited[index]) continue;
        visited[index] = 1;
        HullHit hit;
        if (trianglesCross(shapeTriangle(hull, index), t, hit.point, hit.depth)) hits.push_back(hit);
    }
}

} // namespace

bool insideTriangle(const Triangle& t, Vec3 p) {
    const Vec3& n = t.normal;
    return core::dot(core::cross(t.v[1] - t.v[0], p - t.v[0]), n) > 0.0f &&
           core::dot(core::cross(t.v[2] - t.v[1], p - t.v[1]), n) > 0.0f &&
           core::dot(core::cross(t.v[0] - t.v[2], p - t.v[2]), n) > 0.0f;
}

bool sphereTouchesTriangle(Vec3 c, float radius, const Triangle& t) {
    const float s = core::dot(c - t.v[0], t.normal);
    if (s > radius) return false;
    if (insideTriangle(t, c - t.normal * s)) return true;
    return segmentTouchesSphere(t.v[0], t.v[1], c, radius) || segmentTouchesSphere(t.v[1], t.v[2], c, radius) ||
           segmentTouchesSphere(t.v[2], t.v[0], c, radius);
}

bool trianglesCross(const Triangle& h, const Triangle& t, Vec3& point, float& depth) {
    float dh[3], dt[3];
    for (int i = 0; i < 3; ++i) {
        dh[i] = core::dot(h.v[i] - t.v[0], t.normal);
        dt[i] = core::dot(t.v[i] - h.v[0], h.normal);
    }
    if (!straddles(dh) || !straddles(dt)) return false;

    // The line where the planes meet, and each triangle's stretch of it.
    Vec3 dir = core::cross(h.normal, t.normal);
    dir = dir * (1.0f / (std::sqrt(core::dot(dir, dir)) + kEpsilon));
    float ph[3], pt[3];
    for (int i = 0; i < 3; ++i) {
        ph[i] = core::dot(dir, h.v[i]);
        pt[i] = core::dot(dir, t.v[i]);
    }
    float a0, a1, b0, b1;
    Vec3 cross;
    if (!interval(ph, dh, h.v, a0, a1, &cross) || !interval(pt, dt, t.v, b0, b1, nullptr)) return false;
    if (a1 < a0) std::swap(a0, a1);
    if (b1 < b0) std::swap(b0, b1);
    if (b0 > a1 || a0 > b1) return false;

    // The middle of t's stretch, kept within h's, as the game takes it.
    const float m = std::clamp((b0 + b1) * 0.5f, a0, a1);
    point = cross + dir * (m - core::dot(dir, cross));
    depth = -std::min({dh[0], dh[1], dh[2]});
    return true;
}

void hullAgainstTriangle(const assets::CollisionShape& hull, const Triangle& t, std::vector<uint8_t>& visited,
                         std::vector<HullHit>& hits) {
    if (hull.nodes.empty()) return;
    if (t.v[0].y < hull.minY && t.v[1].y < hull.minY && t.v[2].y < hull.minY) return;
    visited.assign(hull.triangles.size(), 0);
    walk(hull, 0, t, visited, hits);
}

Triangle shapeTriangle(const assets::CollisionShape& shape, uint32_t index) {
    const assets::CollisionShapeTriangle& s = shape.triangles[index];
    Triangle t;
    for (int i = 0; i < 3; ++i) t.v[i] = toVec(shape.points[s.vertices[size_t(i)]]);
    t.normal = toVec(s.normal);
    return t;
}

} // namespace physics
