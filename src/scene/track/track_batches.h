#pragma once

// The track's static objects that share all their drawing state, merged
// (docs/formats/track.md, "Merged draws"): each group's objects, their
// vertices placed in the world, in one mesh (or a few, 16-bit indices), in
// an order that keeps neighbours together. Each object keeps its own tests
// (distance, view); a pass draws the shown ones of a group as runs, one
// draw per run of neighbours, where it would have drawn the group's first.
// The picture is the same: the vertex shaders place a vertex and turn its
// normal by the model matrix, which is now in the vertex (the trees, tree
// sprites and crowds, which use the object's own origin, stay out).

#include "core/math.h"
#include "gfx/device.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace scene {

class TrackBatches {
public:
    // An object's mesh as it was made (kept until the batches are built).
    struct Source {
        std::vector<gfx::Vertex> vertices;
        std::vector<uint16_t> indices;
    };
    // An object to merge: its draw (the track's index), its group (the
    // same state), where it is and how it is placed, and where its second
    // UVs go (its shadow map's place in a ShadowAtlas page).
    struct Member {
        size_t draw = 0;
        size_t group = 0;
        core::Vec3 centre;
        core::Mat4 model;
        const Source* source = nullptr;
        float uv2Scale[2] = {1.0f, 1.0f};
        float uv2Offset[2] = {0.0f, 0.0f};
    };

    explicit TrackBatches(gfx::Device& device) : device_(device) {}
    ~TrackBatches();
    TrackBatches(const TrackBatches&) = delete;
    TrackBatches& operator=(const TrackBatches&) = delete;

    // Merges `members` (a group of one is left as it is). `calls[group]`:
    // the group's state (its mesh, indices and model are replaced). `draws`:
    // how many draws the track has.
    void build(std::vector<Member> members, const std::vector<gfx::DrawCall>& calls, size_t draws);

    // The batch draw `draw` is in, or -1.
    int batchOf(size_t draw) const { return draw < batchOf_.size() ? batchOf_[draw] : -1; }
    // How many draws went into batches, and the batches.
    size_t merged() const { return merged_; }
    size_t count() const { return batches_.size(); }
    size_t vertices() const { return vertices_; }

    // A pass begins: no batch drawn yet.
    void beginPass() const { drawn_.assign(batches_.size(), 0); }
    // Batch `b`, unless this pass drew it already: the runs of its members
    // for which `shown(draw)` holds, each handed to `emit(call)`.
    template <class Shown, class Emit>
    void draw(int b, Shown&& shown, Emit&& emit) const {
        if (drawn_[size_t(b)]) return;
        drawn_[size_t(b)] = 1;
        const Batch& batch = batches_[size_t(b)];
        gfx::DrawCall call = batch.call;
        uint32_t first = 0, count = 0;
        for (const Placed& m : batch.members) {
            if (!shown(m.draw)) continue;
            if (count && first + count == m.firstIndex) {
                count += m.indexCount;
                continue;
            }
            if (count) {
                call.firstIndex = first, call.indexCount = count;
                emit(call);
            }
            first = m.firstIndex, count = m.indexCount;
        }
        if (count) {
            call.firstIndex = first, call.indexCount = count;
            emit(call);
        }
    }

private:
    struct Placed {
        size_t draw;
        uint32_t firstIndex, indexCount;
    };
    struct Batch {
        gfx::DrawCall call;
        std::vector<Placed> members;
    };
    gfx::Device& device_;
    std::vector<Batch> batches_;
    std::vector<int> batchOf_;
    size_t merged_ = 0, vertices_ = 0;
    mutable std::vector<uint8_t> drawn_;
};

} // namespace scene
