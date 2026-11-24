#pragma once

// .ddt textures. Format: docs/formats/ddt-texture.md

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

enum class DdtFormat {
    Dxt1,      // BC1
    Dxt5,      // BC3
    Dxt3,      // BC2; only in .dds files
    A8R8G8B8,  // 32-bit, stored as B, G, R, A bytes
    X8R8G8B8,  // as A8R8G8B8 with alpha ignored
    Unsupported,
};

struct DdtLevel {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> data;
};

struct DdtTexture {
    DdtFormat format = DdtFormat::Unsupported;
    uint32_t formatCode = 0;  // raw value of the format field, for messages
    uint32_t width = 0;
    uint32_t height = 0;
    // Direct3D 9 sampler settings stored in the header.
    uint32_t minFilter = 0;   // 1 point, 2 linear
    uint32_t magFilter = 0;
    uint32_t mipFilter = 0;
    uint32_t addressU = 0;    // 1 wrap, 3 clamp
    uint32_t addressV = 0;
    float lodBias = 0.0f;
    // Levels actually present in the file (some store only the top level).
    std::vector<DdtLevel> levels;
};

// Parses a .ddt file. Throws core::ParseError on malformed data.
DdtTexture parseDdt(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
