#include "assets/track/byte_map.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace assets {

namespace {

constexpr int kTile = 64;       // texels across a tile
constexpr int kBlock = 8;       // ... and across a leaf block
constexpr uint32_t kRef = 255;  // children from here on refer to nodes or blocks

} // namespace

ByteMap::ByteMap(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    width_ = r.i32();
    height_ = r.i32();
    base_ = r.i32();
    r.i32();  // unused by the sampler (255)
    divisor_ = r.f32();
    for (float& v : min_) v = r.f32();
    r.f32();
    for (float& v : max_) v = r.f32();
    r.f32();
    const int32_t nodeCount = r.i32(), blockCount = r.i32();
    if (width_ <= 0 || height_ <= 0 || width_ % kTile || height_ % kTile || nodeCount < 0 || blockCount < 0 ||
        divisor_ <= 0.0f) {
        r.fail("not a byte map");
    }
    tileRoots_.resize(size_t(width_ / kTile) * size_t(height_ / kTile));
    for (uint32_t& t : tileRoots_) t = r.u32();
    nodes_.resize(size_t(nodeCount));
    for (auto& n : nodes_) {
        for (uint16_t& c : n) c = r.u16();
    }
    blocks_.resize(size_t(blockCount));
    for (auto& b : blocks_) {
        for (uint16_t& row : b) row = r.u16();
    }
}

int ByteMap::code(int i, int j) const {
    // The decoder: down the tile's quadtree, a quadrant at
    // a time, to a uniform quadrant or an 8 x 8 block.
    uint32_t child = tileRoots_[size_t(j / kTile) * size_t(width_ / kTile) + size_t(i / kTile)];
    int x = i % kTile, z = j % kTile, size = kTile;
    while (child >= kRef) {
        if (size == kBlock) {
            if (child - kRef >= blocks_.size()) return 0;
            return (blocks_[child - kRef][size_t(z)] >> (2 * x)) & 3;
        }
        if (child - kRef >= nodes_.size()) return 0;
        const auto& node = nodes_[child - kRef];
        const int half = size / 2;
        const int k = (x >= half ? 1 : 0) + (z >= half ? 2 : 0);
        if (x >= half) x -= half;
        if (z >= half) z -= half;
        child = node[size_t(k)];
        size = half;
    }
    return int(child);
}

float ByteMap::sample(float x, float z) const {
    // Texel centres on the cell grid; z runs from the top row (max z) down.
    const float cellX = (max_[0] - min_[0]) / float(width_), cellZ = (max_[2] - min_[2]) / float(height_);
    const int i = std::clamp(int((x - min_[0]) / cellX + 0.5f), 0, width_ - 1);
    const int j = std::clamp(int(float(height_) - (z - min_[2]) / cellZ + 0.5f), 0, height_ - 1);
    const int value = int(std::lround(float(code(i, j)) / divisor_)) + base_;
    return float(std::clamp(value, 0, 255)) / 255.0f;
}

} // namespace assets
