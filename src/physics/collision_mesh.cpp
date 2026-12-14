#include "physics/collision_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace physics {

namespace {

// Möller-Trumbore ray / triangle intersection; returns the distance or -1.
float intersect(const float o[3], const float d[3], const float a[3], const float b[3], const float c[3]) {
    const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const float p[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]};
    const float det = e1[0] * p[0] + e1[1] * p[1] + e1[2] * p[2];
    if (std::fabs(det) < 1e-9f) return -1.0f;
    const float inv = 1.0f / det;
    const float s[3] = {o[0] - a[0], o[1] - a[1], o[2] - a[2]};
    const float u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) * inv;
    if (u < 0.0f || u > 1.0f) return -1.0f;
    const float q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]};
    const float v = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) * inv;
    if (v < 0.0f || u + v > 1.0f) return -1.0f;
    return (e2[0] * q[0] + e2[1] * q[1] + e2[2] * q[2]) * inv;
}

} // namespace

CollisionMesh::CollisionMesh(assets::TrackCollision collision, float cellSize)
    : c_(std::move(collision)), cell_(cellSize) {
    if (c_.vertices.empty()) return;
    float maxX = c_.vertices[0][0], maxZ = c_.vertices[0][2];
    minX_ = maxX;
    minZ_ = maxZ;
    for (const auto& v : c_.vertices) {
        minX_ = std::min(minX_, v[0]);
        minZ_ = std::min(minZ_, v[2]);
        maxX = std::max(maxX, v[0]);
        maxZ = std::max(maxZ, v[2]);
    }
    columns_ = int((maxX - minX_) / cell_) + 1;
    rows_ = int((maxZ - minZ_) / cell_) + 1;
    cells_.resize(size_t(columns_) * size_t(rows_));
    for (uint32_t t = 0; t < c_.triangles.size(); ++t) {
        const auto& tri = c_.triangles[t].vertices;
        float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
        for (uint32_t i : tri) {
            lo[0] = std::min(lo[0], c_.vertices[i][0]);
            lo[1] = std::min(lo[1], c_.vertices[i][2]);
            hi[0] = std::max(hi[0], c_.vertices[i][0]);
            hi[1] = std::max(hi[1], c_.vertices[i][2]);
        }
        int x0, z0, x1, z1;
        cellRange(lo[0], lo[1], hi[0], hi[1], x0, z0, x1, z1);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) cells_[size_t(z) * size_t(columns_) + size_t(x)].push_back(t);
        }
    }

    // Walls: every edge that does not end its chain runs to the next edge.
    wallCells_.resize(cells_.size());
    for (size_t i = 0; i + 1 < c_.edges.size(); ++i) {
        const assets::CollisionEdge& e = c_.edges[i];
        if (e.endsChain()) continue;
        const auto& next = c_.edges[i + 1].point;
        Wall w;
        w.from = {e.point[0], e.point[1], e.point[2]};
        w.to = {next[0], next[1], next[2]};
        w.normal = {e.normal[0], e.normal[1], e.normal[2]};
        w.surface = e.surface;
        const uint32_t index = uint32_t(walls_.size());
        walls_.push_back(w);
        int x0, z0, x1, z1;
        cellRange(std::min(w.from[0], w.to[0]), std::min(w.from[2], w.to[2]), std::max(w.from[0], w.to[0]),
                  std::max(w.from[2], w.to[2]), x0, z0, x1, z1);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) wallCells_[size_t(z) * size_t(columns_) + size_t(x)].push_back(index);
        }
    }
}

const assets::CollisionSurface& CollisionMesh::surface(uint32_t index) const {
    static const assets::CollisionSurface fallback;
    return index < c_.surfaces.size() ? c_.surfaces[index] : fallback;
}

void CollisionMesh::gather(float minX, float minZ, float maxX, float maxZ, std::vector<uint32_t>& triangles,
                           std::vector<uint32_t>& walls) const {
    triangles.clear();
    walls.clear();
    if (cells_.empty()) return;
    int x0, z0, x1, z1;
    cellRange(minX, minZ, maxX, maxZ, x0, z0, x1, z1);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            const size_t cell = size_t(z) * size_t(columns_) + size_t(x);
            for (uint32_t t : cells_[cell]) {
                float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
                for (uint32_t i : c_.triangles[t].vertices) {
                    lo[0] = std::min(lo[0], c_.vertices[i][0]);
                    lo[1] = std::min(lo[1], c_.vertices[i][2]);
                    hi[0] = std::max(hi[0], c_.vertices[i][0]);
                    hi[1] = std::max(hi[1], c_.vertices[i][2]);
                }
                if (hi[0] >= minX && lo[0] <= maxX && hi[1] >= minZ && lo[1] <= maxZ) triangles.push_back(t);
            }
            for (uint32_t w : wallCells_[cell]) {
                const Wall& wall = walls_[w];
                if (std::max(wall.from[0], wall.to[0]) >= minX && std::min(wall.from[0], wall.to[0]) <= maxX &&
                    std::max(wall.from[2], wall.to[2]) >= minZ && std::min(wall.from[2], wall.to[2]) <= maxZ) {
                    walls.push_back(w);
                }
            }
        }
    }
    for (auto* list : {&triangles, &walls}) {
        std::sort(list->begin(), list->end());
        list->erase(std::unique(list->begin(), list->end()), list->end());
    }
}

void CollisionMesh::cellRange(float minX, float minZ, float maxX, float maxZ, int& x0, int& z0, int& x1,
                              int& z1) const {
    x0 = std::clamp(int((minX - minX_) / cell_), 0, columns_ - 1);
    z0 = std::clamp(int((minZ - minZ_) / cell_), 0, rows_ - 1);
    x1 = std::clamp(int((maxX - minX_) / cell_), 0, columns_ - 1);
    z1 = std::clamp(int((maxZ - minZ_) / cell_), 0, rows_ - 1);
}

bool CollisionMesh::raycast(const float o[3], const float d[3], float maxDistance, RayHit& hit) const {
    if (cells_.empty()) return false;
    const float e[3] = {o[0] + d[0] * maxDistance, o[1] + d[1] * maxDistance, o[2] + d[2] * maxDistance};
    int x0, z0, x1, z1;
    cellRange(std::min(o[0], e[0]), std::min(o[2], e[2]), std::max(o[0], e[0]), std::max(o[2], e[2]), x0, z0, x1, z1);
    bool found = false;
    float best = maxDistance;
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            for (uint32_t t : cells_[size_t(z) * size_t(columns_) + size_t(x)]) {
                const auto& tri = c_.triangles[t];
                const float distance =
                    intersect(o, d, c_.vertices[tri.vertices[0]].data(), c_.vertices[tri.vertices[1]].data(),
                              c_.vertices[tri.vertices[2]].data());
                if (distance < 0.0f || distance > best) continue;
                best = distance;
                found = true;
                hit.distance = distance;
                hit.triangle = t;
                hit.surface = tri.surface;
                float n[3] = {tri.normal[0], tri.normal[1], tri.normal[2]};
                if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0.0f) {
                    for (float& f : n) f = -f;
                }
                for (int i = 0; i < 3; ++i) {
                    hit.point[i] = o[i] + d[i] * distance;
                    hit.normal[i] = n[i];
                }
            }
        }
    }
    return found;
}

void CollisionMesh::gatherInOrder(float minX, float minZ, float maxX, float maxZ, GatherStart& start,
                                  std::vector<uint32_t>& triangles, std::vector<uint8_t>& seen) const {
    triangles.clear();
    if (!hasIndex()) return;
    const assets::CollisionIndex& index = c_.index;
    if (seen.size() < c_.triangles.size()) seen.assign(c_.triangles.size(), 0);
    struct Box {
        float minX, minZ, maxX, maxZ;
    };
    // A walk from the remembered node only while the box is strictly inside it.
    uint32_t from = 0;
    Box fromBox{index.minX, index.minZ, index.maxX, index.maxZ};
    if (start.mesh != this) start = {};
    start.mesh = this;
    if (start.valid && minZ > start.minZ && start.maxZ > maxZ && minX > start.minX && start.maxX > maxX) {
        from = start.node;
        fromBox = {start.minX, start.minZ, start.maxX, start.maxZ};
    } else {
        start.valid = false;
    }
    const auto walk = [&](const auto& self, uint32_t n, Box b) -> void {
        if (!(minZ <= b.maxZ && b.minZ <= maxZ && minX <= b.maxX && b.minX <= maxX)) return;
        if (b.minZ < minZ && maxZ < b.maxZ && b.minX < minX && maxX < b.maxX) start = {this, true, n, b.minX, b.minZ, b.maxX, b.maxZ};
        const assets::CollisionQuadNode& node = index.nodes[n];
        if (!node.leaf) {
            const float sx = node.splitX, sz = node.splitZ;
            self(self, node.children[0], {b.minX, b.minZ, sx, sz});
            self(self, node.children[1], {sx, b.minZ, b.maxX, sz});
            self(self, node.children[2], {b.minX, sz, sx, b.maxZ});
            self(self, node.children[3], {sx, sz, b.maxX, b.maxZ});
            return;
        }
        // A triangle over the box (strictly, by its corners), the first time.
        for (uint32_t k = 0; k < node.triangleCount; ++k) {
            const uint32_t t = index.triangles[node.firstTriangle + k];
            if (seen[t]) continue;
            const auto& v = c_.triangles[t].vertices;
            const auto& a = c_.vertices[v[0]];
            const auto& b2 = c_.vertices[v[1]];
            const auto& c = c_.vertices[v[2]];
            if ((minX < a[0] || minX < b2[0] || minX < c[0]) && (a[0] < maxX || b2[0] < maxX || c[0] < maxX) &&
                (minZ < a[2] || minZ < b2[2] || minZ < c[2]) && (a[2] < maxZ || b2[2] < maxZ || c[2] < maxZ)) {
                triangles.push_back(t);
                seen[t] = 1;
            }
        }
    };
    walk(walk, from, fromBox);
    for (uint32_t t : triangles) seen[t] = 0;
}

bool CollisionMesh::segmentCrosses(uint32_t triangle, const float from[3], const float to[3]) const {
    const float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (len <= 0.0f) return false;
    const float dir[3] = {d[0] / len, d[1] / len, d[2] / len};
    const assets::CollisionTriangle& tri = c_.triangles[triangle];
    const auto& v = tri.vertices;
    const float t =
        intersect(from, dir, c_.vertices[v[0]].data(), c_.vertices[v[1]].data(), c_.vertices[v[2]].data());
    if (t < 0.0f || t > len) return false;
    return (len - t) + surface(tri.surface).groundOffset() > 0.0f;
}

bool CollisionMesh::raycastWalls(const float o[3], const float e[3], RayHit& hit) const {
    if (wallCells_.empty()) return false;
    int x0, z0, x1, z1;
    cellRange(std::min(o[0], e[0]), std::min(o[2], e[2]), std::max(o[0], e[0]), std::max(o[2], e[2]), x0, z0, x1, z1);
    const float d[3] = {e[0] - o[0], e[1] - o[1], e[2] - o[2]};
    bool found = false;
    float best = 1.0f;  // along the segment, 0..1
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            for (uint32_t index : wallCells_[size_t(z) * size_t(columns_) + size_t(x)]) {
                const Wall& w = walls_[index];
                const auto& n = w.normal;
                const float front = (o[0] - w.from[0]) * n[0] + (o[1] - w.from[1]) * n[1] + (o[2] - w.from[2]) * n[2];
                const float towards = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
                if (front < 0.0f || towards >= 0.0f) continue;  // from behind, or not into it
                const float t = -front / towards;
                if (t > best) continue;
                const float p[3] = {o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t};
                // Between the wall's ends, and within low..high of its height there.
                const float run[3] = {w.to[0] - w.from[0], w.to[1] - w.from[1], w.to[2] - w.from[2]};
                const float runSq = run[0] * run[0] + run[2] * run[2];
                if (runSq <= 0.0f) continue;
                const float along = ((p[0] - w.from[0]) * run[0] + (p[2] - w.from[2]) * run[2]) / runSq;
                if (along < 0.0f || along > 1.0f) continue;
                const assets::CollisionSurface& s = surface(w.surface);
                const float y = w.from[1] + run[1] * along;
                if (p[1] < y + s.low || p[1] > y + s.high) continue;
                best = t;
                found = true;
                hit.distance = t * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                hit.triangle = index;
                hit.surface = w.surface;
                for (int i = 0; i < 3; ++i) {
                    hit.point[i] = p[i];
                    hit.normal[i] = n[size_t(i)];
                }
            }
        }
    }
    return found;
}

bool CollisionMesh::groundHeight(float x, float z, float fromY, float& y, float depth) const {
    const float origin[3] = {x, fromY, z};
    const float down[3] = {0.0f, -1.0f, 0.0f};
    RayHit hit;
    if (!raycast(origin, down, depth, hit)) return false;
    y = hit.point[1];
    return true;
}

CollisionMesh flatGround(float halfSize) {
    assets::TrackCollision c;
    c.surfaces.resize(1);
    const float h = halfSize;
    c.vertices = {{-h, 0, -h}, {h, 0, -h}, {h, 0, h}, {-h, 0, h}};
    assets::CollisionTriangle a, b;
    a.vertices = {0, 2, 1};
    b.vertices = {0, 3, 2};
    a.normal = b.normal = {0, 1, 0};
    c.triangles = {a, b};
    return CollisionMesh(c, halfSize);
}

} // namespace physics
