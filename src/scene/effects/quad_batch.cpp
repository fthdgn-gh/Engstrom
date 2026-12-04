#include "scene/effects/quad_batch.h"

#include <cmath>
#include <cstdint>
#include <limits>

namespace scene {

namespace {

gfx::Vertex vertex(const core::Vec3& p, const uint8_t colour[4], float u, float v) {
    gfx::Vertex out{};
    out.position[0] = p.x;
    out.position[1] = p.y;
    out.position[2] = p.z;
    out.normal[1] = 1.0f;
    for (int i = 0; i < 4; ++i) out.colour[i] = colour[i];
    out.uv[0] = u;
    out.uv[1] = v;
    return out;
}

// 16-bit indices: at most this many quads in one batch.
constexpr size_t kMaxQuads = (std::numeric_limits<uint16_t>::max() + 1) / 4;

} // namespace

QuadBatch::~QuadBatch() {
    if (mesh_) device_.destroyMesh(mesh_);
}

void QuadBatch::begin() {
    vertices_.clear();
    indices_.clear();
    filled_ = false;
}

void QuadBatch::add(const core::Vec3& bottomLeft, const core::Vec3& topLeft, const core::Vec3& bottomRight,
                    const core::Vec3& topRight, const uint8_t colour[4], float u0, float v0, float u1, float v1) {
    if (size() >= kMaxQuads) return;
    filled_ = false;
    const size_t first = vertices_.size();
    vertices_.push_back(vertex(bottomLeft, colour, u0, v1));
    vertices_.push_back(vertex(topLeft, colour, u0, v0));
    vertices_.push_back(vertex(bottomRight, colour, u1, v1));
    vertices_.push_back(vertex(topRight, colour, u1, v0));
    for (int k : {0, 1, 2, 2, 1, 3}) indices_.push_back(uint16_t(first + size_t(k)));
}

void QuadBatch::setLastUvs(float u0, float v0, float u1, float v1, float u2, float v2, float u3, float v3) {
    if (vertices_.size() < 4) return;
    filled_ = false;
    gfx::Vertex* q = &vertices_[vertices_.size() - 4];
    const float uv[4][2] = {{u0, v0}, {u1, v1}, {u2, v2}, {u3, v3}};
    for (int i = 0; i < 4; ++i) {
        q[i].uv[0] = uv[i][0];
        q[i].uv[1] = uv[i][1];
    }
}

void QuadBatch::addFacing(const core::Vec3& centre, float halfSize, float angle, const core::Vec3& right,
                          const core::Vec3& up, const uint8_t colour[4], float u0, float v0, float u1, float v1) {
    const float c = std::cos(angle) * halfSize, s = std::sin(angle) * halfSize;
    const core::Vec3 x = right * c + up * s;  // the quad's right edge direction
    const core::Vec3 y = up * c - right * s;  // and its up
    add(centre - x - y, centre - x + y, centre + x - y, centre + x + y, colour, u0, v0, u1, v1);
}

void QuadBatch::draw(gfx::Device& device, gfx::DrawCall call) {
    if (indices_.empty()) return;
    if (!mesh_) mesh_ = device_.createStreamMesh();
    if (!filled_) device_.updateStreamMesh(mesh_, vertices_, indices_);
    filled_ = true;
    call.mesh = mesh_;
    call.firstIndex = 0;
    call.indexCount = uint32_t(indices_.size());
    device.draw(call);
}

} // namespace scene
