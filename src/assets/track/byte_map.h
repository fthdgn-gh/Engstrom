#pragma once

// A track's byte map (docs/formats/track.md, "Byte maps"): a
// raster over the track's ground plane, quadtree-compressed with 2 bits a
// texel. The game has two per time of day: <track>_<n>.pqh, the puddles
// (0, 1/3, 2/3, 1 over the puddle layer), read by the wheel spray and the
// wet-road sound; and <track>_<n>.sqh, the light map. Format:
// docs/formats/track.md, "Byte maps".

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace assets {

class ByteMap {
public:
    // Throws core::ParseError on a malformed file.
    ByteMap(const std::vector<uint8_t>& data, const std::string& name);

    // The value at world (x, z), 0..1 (the texel's byte / 255); the edge
    // texels beyond the map's bounds.
    float sample(float x, float z) const;

    int width() const { return width_; }
    int height() const { return height_; }

private:
    int code(int i, int j) const;  // the texel's 2-bit code

    int width_ = 0, height_ = 0;
    int base_ = 0;          // added to the value
    float divisor_ = 1.0f;  // the code over this is the value
    float min_[3] = {}, max_[3] = {};
    std::vector<uint32_t> tileRoots_;              // per 64 x 64 tile, row-major by z
    std::vector<std::array<uint16_t, 4>> nodes_;   // children; < 255 a code, else a node or block + 255
    std::vector<std::array<uint16_t, 8>> blocks_;  // 8 x 8 leaves: a row of 2-bit texels each
};

} // namespace assets
