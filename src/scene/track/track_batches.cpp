#include "scene/track/track_batches.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace scene {

namespace {

// The neighbourhoods members are ordered by: 32 m squares along a
// Z-order curve, so that what a view shows lies in few runs.
constexpr float kCell = 3200.0f;  // cm
constexpr size_t kMaxVertices = size_t(std::numeric_limits<uint16_t>::max()) + 1;

// The low 16 bits of `v` on the even bits.
uint32_t spread(uint32_t v) {
    uint32_t out = 0;
    for (int bit = 0; bit < 16; ++bit) out |= ((v >> bit) & 1u) << (2 * bit);
    return out;
}

uint32_t cellOrder(const core::Vec3& p) {
    const auto cell = [](float v) { return uint32_t(std::clamp(std::floor(v / kCell) + 32768.0f, 0.0f, 65535.0f)); };
    return spread(cell(p.x)) | (spread(cell(p.z)) << 1);
}

} // namespace

TrackBatches::~TrackBatches() {
    for (const Batch& b : batches_) device_.destroyMesh(b.call.mesh);
}

void TrackBatches::build(std::vector<Member> members, const std::vector<gfx::DrawCall>& calls, size_t draws) {
    batchOf_.assign(draws, -1);
    std::stable_sort(members.begin(), members.end(), [](const Member& a, const Member& b) {
        if (a.group != b.group) return a.group < b.group;
        return cellOrder(a.centre) < cellOrder(b.centre);
    });
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    Batch batch;
    const auto finish = [&] {
        if (batch.members.size() >= 2) {
            batch.call.mesh = device_.createMesh(vertices, indices);
            batch.call.model = core::Mat4::identity();
            batch.call.firstIndex = 0;
            batch.call.indexCount = uint32_t(indices.size());
            for (const Placed& p : batch.members) batchOf_[p.draw] = int(batches_.size());
            merged_ += batch.members.size();
            vertices_ += vertices.size();
            batches_.push_back(std::move(batch));
        }
        batch = {};
        vertices.clear();
        indices.clear();
    };
    for (size_t i = 0; i < members.size(); ++i) {
        const Member& m = members[i];
        const size_t count = m.source->vertices.size();
        if (count == 0 || count > kMaxVertices) continue;
        if (!batch.members.empty() && (members[i - 1].group != m.group || vertices.size() + count > kMaxVertices))
            finish();
        if (batch.members.empty()) batch.call = calls[m.group];
        // The vertices in the world, as the vertex shaders place them: the
        // position by the model matrix, the normal by its 3 x 3 part.
        const uint32_t base = uint32_t(vertices.size());
        const float* a = m.model.m;
        for (gfx::Vertex v : m.source->vertices) {
            const float p[3] = {v.position[0], v.position[1], v.position[2]};
            const float n[3] = {v.normal[0], v.normal[1], v.normal[2]};
            for (int r = 0; r < 3; ++r) {
                v.position[r] = a[r * 4] * p[0] + a[r * 4 + 1] * p[1] + a[r * 4 + 2] * p[2] + a[r * 4 + 3];
                v.normal[r] = a[r * 4] * n[0] + a[r * 4 + 1] * n[1] + a[r * 4 + 2] * n[2];
            }
            for (int k = 0; k < 2; ++k) v.uv2[k] = v.uv2[k] * m.uv2Scale[k] + m.uv2Offset[k];
            vertices.push_back(v);
        }
        const uint32_t first = uint32_t(indices.size());
        for (uint16_t index : m.source->indices) indices.push_back(uint16_t(base + index));
        batch.members.push_back({m.draw, first, uint32_t(m.source->indices.size())});
    }
    if (!batch.members.empty()) finish();
}

} // namespace scene
