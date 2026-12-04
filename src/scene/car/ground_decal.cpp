#include "scene/car/ground_decal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr float kLift = 5.0f;          // cm, and the roof margin
constexpr float kMinNormalY = 0.5f;    // slopes under 60 degrees
constexpr size_t kMaxTriangles = 100;  // taken a frame
constexpr size_t kMaxVertices = 300;   // after clipping

struct Point {
    core::Vec3 p;
    float u = 0, v = 0;
};

// Keeps the part of `in` where a*u + b*v > c (Sutherland-Hodgman).
std::vector<Point> clip(const std::vector<Point>& in, float a, float b, float c) {
    std::vector<Point> out;
    for (size_t i = 0; i < in.size(); ++i) {
        const Point& s = in[i];
        const Point& e = in[(i + 1) % in.size()];
        const float ds = a * s.u + b * s.v - c, de = a * e.u + b * e.v - c;
        if (ds > 0) out.push_back(s);
        if ((ds > 0) != (de > 0)) {
            const float t = ds / (ds - de);
            out.push_back({s.p + (e.p - s.p) * t, s.u + (e.u - s.u) * t, s.v + (e.v - s.v) * t});
        }
    }
    return out;
}

} // namespace

GroundDecal::Footprint GroundDecal::shadowFootprint(const core::Vec3& lo, const core::Vec3& hi) {
    constexpr float kWidth = 1.25f;
    constexpr float kLength = 1.1f;
    return {{lo.x * kWidth, lo.y, lo.z * kLength}, {hi.x * kWidth, hi.y, hi.z * kLength}};
}

GroundDecal::Footprint GroundDecal::headlightFootprint(const core::Vec3& lo, const core::Vec3& hi) {
    constexpr float kWidth = 7.0f;
    constexpr float kNear = 0.8f;     // : x the front's z
    constexpr float kLengths = 3.0f;  // : car lengths ahead of the front
    return {{lo.x * kWidth, lo.y, hi.z * kNear}, {hi.x * kWidth, hi.y, hi.z + kLengths * (hi.z - lo.z)}};
}

GroundDecal::GroundDecal(gfx::Device& device, const Footprint& footprint, const gfx::DrawCall& shadow,
                         const gfx::DrawCall& neon, bool flipV)
    : device_(device), min_(footprint.min), max_(footprint.max), flipV_(flipV), shadow_(shadow), neon_(neon) {}

GroundDecal::~GroundDecal() {
    if (mesh_) device_.destroyMesh(mesh_);
}

void GroundDecal::setNeonColour(const float rgba[4]) {
    // Coloured Spec ABlend: texture x light x colour x 2, alpha the
    // texture's alone (its pixel shader), so the colour's alpha (0x80) does
    // not dim it. The decal's vertices carry no normals; the light is taken
    // as 1 (GUESS: the game's vertex shader would light it with the
    // ambient only).
    for (int i = 0; i < 3; ++i) neon_.tint[i] = 2.0f * rgba[i] / 255.0f;
    neon_.tint[3] = rgba[3] > 0.0f ? 1.0f : 0.0f;
}

void GroundDecal::update(const core::Mat4& placement, const GroundQuery& ground) {
    indexCount_ = 0;  // (its stream mesh is refilled below)

    // The car's axes (the placement's columns) and position.
    const float* m = placement.m;
    const core::Vec3 x{m[0], m[4], m[8]}, y{m[1], m[5], m[9]}, z{m[2], m[6], m[10]};
    const core::Vec3 t{m[3], m[7], m[11]};
    // The footprint's axes: the right and forward axes flattened, with the
    // up axis's level part blended in as the car rolls or pitches, so it
    // keeps its size on its side or roof.
    const float hx = std::sqrt(x.x * x.x + x.z * x.z), hz = std::sqrt(z.x * z.x + z.z * z.z);
    const float sx = x.x * y.x + x.z * y.z > 0 ? 1.0f : -1.0f;
    const float sz = z.x * y.x + z.z * y.z > 0 ? 1.0f : -1.0f;
    const core::Vec3 u{hx * x.x + (1 - hx) * sx * y.x, 0, hx * x.z + (1 - hx) * sx * y.z};
    const core::Vec3 w{hz * z.x + (1 - hz) * sz * y.x, 0, hz * z.z + (1 - hz) * sz * y.z};
    const float roof = t.y + max_.y;

    // The footprint P(a, b) = T + U a + W b over the box; its extent in x, z.
    float minX = t.x, maxX = t.x, minZ = t.z, maxZ = t.z;
    for (float a : {min_.x, max_.x}) {
        for (float b : {min_.z, max_.z}) {
            const core::Vec3 p = t + u * a + w * b;
            minX = std::min(minX, p.x), maxX = std::max(maxX, p.x);
            minZ = std::min(minZ, p.z), maxZ = std::max(maxZ, p.z);
        }
    }
    scratch_.clear();
    if (ground) ground(minX, minZ, maxX, maxZ, scratch_);

    const core::Vec3 origin = t + u * min_.x + w * min_.z;
    const core::Vec3 eu = u * (max_.x - min_.x), ev = w * (max_.z - min_.z);
    const float euLength = core::dot(eu, eu), evLength = core::dot(ev, ev);
    if (euLength <= 0 || evLength <= 0) return;

    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    size_t taken = 0;
    for (const Triangle& tri : scratch_) {
        if (taken >= kMaxTriangles || vertices.size() + 3 > kMaxVertices) break;
        if (tri.normalY <= kMinNormalY) continue;
        bool belowRoof = false;
        for (const core::Vec3& c : tri.corners) belowRoof = belowRoof || c.y + kLift < roof;
        if (!belowRoof) continue;
        ++taken;
        std::vector<Point> poly;
        for (const core::Vec3& c : tri.corners) {
            const core::Vec3 p{c.x, c.y + kLift, c.z};
            const core::Vec3 d = p - origin;
            poly.push_back({p, core::dot(d, eu) / euLength, core::dot(d, ev) / evLength});
        }
        // Against u > 0, u < 1, v > 0, v < 1.
        poly = clip(poly, 1, 0, 0);
        poly = clip(poly, -1, 0, -1);
        poly = clip(poly, 0, 1, 0);
        poly = clip(poly, 0, -1, -1);
        if (poly.size() < 3) continue;
        const uint16_t first = uint16_t(vertices.size());
        for (const Point& q : poly) {
            gfx::Vertex v{};
            v.position[0] = q.p.x, v.position[1] = q.p.y, v.position[2] = q.p.z;
            v.normal[1] = 1;
            v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 255;
            v.uv[0] = q.u, v.uv[1] = flipV_ ? 1.0f - q.v : q.v;
            vertices.push_back(v);
        }
        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            indices.insert(indices.end(), {first, uint16_t(first + k), uint16_t(first + k + 1)});
        }
    }
    if (indices.empty()) return;
    if (!mesh_) mesh_ = device_.createStreamMesh();
    device_.updateStreamMesh(mesh_, vertices, indices);
    indexCount_ = uint32_t(indices.size());
}

void GroundDecal::draw(gfx::Device& device) const {
    if (!mesh_ || !indexCount_) return;
    // Shadow first, then the neon, as the game draws them.
    gfx::DrawCall call = shadow_;
    call.mesh = mesh_;
    call.indexCount = indexCount_;
    if (shadow_.texture) device.draw(call);
    if (neon_.texture && neon_.tint[3] > 0.0f) {
        call = neon_;
        call.mesh = mesh_;
        call.indexCount = indexCount_;
        device.draw(call);
    }
}

} // namespace scene
