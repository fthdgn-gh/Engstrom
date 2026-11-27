#include "assets/graphics/ddt_texture.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstdint>

namespace assets {

namespace {

constexpr uint32_t fourCC(char a, char b, char c, char d) {
    return uint32_t(uint8_t(a)) | (uint32_t(uint8_t(b)) << 8) | (uint32_t(uint8_t(c)) << 16) |
           (uint32_t(uint8_t(d)) << 24);
}

DdtFormat formatFromCode(uint32_t code) {
    switch (code) {
    case fourCC('D', 'X', 'T', '1'): return DdtFormat::Dxt1;
    case fourCC('D', 'X', 'T', '5'): return DdtFormat::Dxt5;
    case 21: return DdtFormat::A8R8G8B8;  // D3DFMT_A8R8G8B8
    case 22: return DdtFormat::X8R8G8B8;  // D3DFMT_X8R8G8B8
    default: return DdtFormat::Unsupported;
    }
}

size_t levelSize(DdtFormat format, uint32_t width, uint32_t height) {
    const size_t blocks = size_t(std::max(1u, (width + 3) / 4)) * std::max(1u, (height + 3) / 4);
    switch (format) {
    case DdtFormat::Dxt1: return blocks * 8;
    case DdtFormat::Dxt5:
    case DdtFormat::Dxt3: return blocks * 16;
    case DdtFormat::A8R8G8B8:
    case DdtFormat::X8R8G8B8: return size_t(width) * height * 4;
    default: return 0;
    }
}

} // namespace

DdtTexture parseDdt(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    DdtTexture t;
    t.formatCode = r.u32();
    t.format = formatFromCode(t.formatCode);
    t.width = r.u32();
    t.height = r.u32();
    const uint32_t mipCount = r.u32();
    t.minFilter = r.u32();
    t.magFilter = r.u32();
    t.mipFilter = r.u32();
    t.addressU = r.u32();
    t.addressV = r.u32();
    t.lodBias = r.f32();
    r.skip(4);  // unknown, 0 in PC textures

    if (t.format == DdtFormat::Unsupported || t.width == 0 || t.height == 0) {
        return t;  // caller decides what to do with an unusable texture
    }

    // Take levels while data remains: a few files store only the top level
    // although mipCount says more. Trailing padding is ignored.
    uint32_t w = t.width, h = t.height;
    for (uint32_t i = 0; i < mipCount; ++i) {
        const size_t size = levelSize(t.format, w, h);
        if (size > r.remaining()) {
            break;
        }
        t.levels.push_back({w, h, r.bytes(size)});
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    if (t.levels.empty()) {
        r.fail("no complete mip level");
    }
    return t;
}

} // namespace assets
