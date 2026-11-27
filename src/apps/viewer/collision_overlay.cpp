#include "collision_overlay.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <utility>

namespace viewer {

namespace {

constexpr float kWallLine = 100.0f;  // cm above the wall's foot: about bumper height
constexpr float kRed[4] = {1.0f, 0.15f, 0.1f, 1.0f};
constexpr float kYellow[4] = {1.0f, 0.9f, 0.1f, 1.0f};
constexpr float kCyan[4] = {0.1f, 0.9f, 1.0f, 1.0f};

gfx::Vertex vertex(float x, float y, float z) {
    gfx::Vertex v{};
    v.position[0] = x;
    v.position[1] = y;
    v.position[2] = z;
    v.normal[1] = 1.0f;
    std::fill(std::begin(v.colour), std::end(v.colour), uint8_t(255));
    return v;
}

} // namespace

CollisionOverlay::CollisionOverlay(gfx::Device& device, const physics::CollisionMesh& track) : device_(device) {
    // Each wall: its foot, the line above it, and its two ends (4 vertices, 4 lines).
    constexpr size_t kWallsPerChunk = 65536 / 4;
    const std::vector<physics::Wall>& walls = track.walls();
    for (size_t first = 0; first < walls.size(); first += kWallsPerChunk) {
        std::vector<gfx::Vertex> vertices;
        std::vector<uint16_t> indices;
        for (size_t i = first; i < std::min(walls.size(), first + kWallsPerChunk); ++i) {
            const physics::Wall& w = walls[i];
            const auto base = uint16_t(vertices.size());
            vertices.push_back(vertex(w.from[0], w.from[1], w.from[2]));
            vertices.push_back(vertex(w.to[0], w.to[1], w.to[2]));
            vertices.push_back(vertex(w.from[0], w.from[1] + kWallLine, w.from[2]));
            vertices.push_back(vertex(w.to[0], w.to[1] + kWallLine, w.to[2]));
            for (int a : {0, 1, 2, 3, 0, 2, 1, 3}) indices.push_back(uint16_t(base + a));
        }
        walls_.push_back({device_.createMesh(vertices, indices), uint32_t(indices.size())});
    }
}

CollisionOverlay::~CollisionOverlay() {
    for (const Lines& l : walls_) device_.destroyMesh(l.mesh);
    for (const auto& s : shapes_) device_.destroyMesh(s.second.mesh);
}

void CollisionOverlay::drawTrack(gfx::Device& device) const {
    for (const Lines& l : walls_) draw(device, l, core::Mat4::identity(), kRed);
}

void CollisionOverlay::drawCar(gfx::Device& device, const assets::CollisionShape& hull,
                               const assets::CollisionShape& collidee, const core::Mat4& placement) {
    if (!hull.empty()) draw(device, shapeLines(hull), placement, kYellow);
    if (!collidee.empty()) draw(device, shapeLines(collidee), placement, kCyan);
}

const CollisionOverlay::Lines& CollisionOverlay::shapeLines(const assets::CollisionShape& shape) {
    for (const auto& s : shapes_) {
        if (s.first == &shape) return s.second;
    }
    std::vector<gfx::Vertex> vertices;
    for (const auto& p : shape.points) vertices.push_back(vertex(p[0], p[1], p[2]));
    std::set<std::pair<uint32_t, uint32_t>> edges;  // each shared edge once
    for (const assets::CollisionShapeTriangle& t : shape.triangles) {
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t a = t.vertices[k], b = t.vertices[(k + 1) % 3];
            edges.insert({std::min(a, b), std::max(a, b)});
        }
    }
    std::vector<uint16_t> indices;
    for (const auto& e : edges) indices.insert(indices.end(), {uint16_t(e.first), uint16_t(e.second)});
    shapes_.push_back({&shape, {device_.createMesh(vertices, indices), uint32_t(indices.size())}});
    return shapes_.back().second;
}

void CollisionOverlay::draw(gfx::Device& device, const Lines& lines, const core::Mat4& model, const float colour[4]) {
    if (!lines.mesh || !lines.indexCount) return;
    gfx::DrawCall call;
    call.mesh = lines.mesh;
    call.indexCount = lines.indexCount;
    call.lines = true;
    call.shading = gfx::Shading::Unlit;
    call.fog = false;
    call.model = model;
    std::copy(colour, colour + 4, call.tint);
    device.draw(call);
}

} // namespace viewer
