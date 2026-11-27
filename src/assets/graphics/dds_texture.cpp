#include "assets/graphics/dds_texture.h"

#include "core/byte_reader.h"

#include <algorithm>
#include <cstdint>

namespace assets {

namespace {

constexpr uint32_t kPixelFormatAlpha = 0x1;   // DDPF_ALPHAPIXELS
constexpr uint32_t kPixelFormatFourCC = 0x4;  // DDPF_FOURCC
constexpr uint32_t kPixelFormatRgb = 0x40;    // DDPF_RGB
constexpr uint32_t kCaps2CubeMap = 0x200;     // DDSCAPS2_CUBEMAP
constexpr uint32_t kCaps2AllFaces = 0xfc00;   // DDSCAPS2_CUBEMAP_POSITIVEX ... NEGATIVEZ

uint32_t fourCC(const char (&s)[5]) {
    return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 |
           uint32_t(uint8_t(s[3])) << 24;
}

} // namespace

DdsTexture parseDds(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    if (r.u32() != fourCC("DDS ")) r.fail("not a DDS file");
    if (r.u32() != 124) r.fail("unexpected header size");
    r.skip(4);  // flags
    DdsTexture t;
    t.height = r.u32();
    t.width = r.u32();
    r.skip(8);  // pitch or linear size, depth
    const uint32_t mipCount = std::max(1u, r.u32());
    r.skip(44);  // reserved
    r.skip(4);   // pixel format size
    const uint32_t pixelFlags = r.u32();
    const uint32_t code = r.u32();
    const uint32_t bits = r.u32();
    const uint32_t redMask = r.u32(), greenMask = r.u32(), blueMask = r.u32();
    r.skip(4);  // alpha mask
    r.skip(4);  // caps
    const uint32_t caps2 = r.u32();
    r.skip(12);  // caps3, caps4, reserved

    if (pixelFlags & kPixelFormatFourCC) {
        if (code == fourCC("DXT1")) {
            t.format = DdtFormat::Dxt1;
        } else if (code == fourCC("DXT3")) {
            t.format = DdtFormat::Dxt3;
        } else if (code == fourCC("DXT4") || code == fourCC("DXT5")) {
            t.format = DdtFormat::Dxt5;
        }
    } else if ((pixelFlags & kPixelFormatRgb) && bits == 32 && redMask == 0xff0000 && greenMask == 0xff00 &&
               blueMask == 0xff) {
        t.format = (pixelFlags & kPixelFormatAlpha) ? DdtFormat::A8R8G8B8 : DdtFormat::X8R8G8B8;
    }
    if (t.format == DdtFormat::Unsupported) return t;
    auto levelSize = [&](uint32_t w, uint32_t h) {
        if (t.format == DdtFormat::A8R8G8B8 || t.format == DdtFormat::X8R8G8B8) return size_t(w) * h * 4;
        const size_t blockBytes = t.format == DdtFormat::Dxt1 ? 8 : 16;
        return size_t(std::max(1u, (w + 3) / 4)) * std::max(1u, (h + 3) / 4) * blockBytes;
    };

    const bool cube = (caps2 & kCaps2CubeMap) && (caps2 & kCaps2AllFaces) == kCaps2AllFaces;
    t.faces.resize(cube ? 6 : 1);
    for (auto& face : t.faces) {
        uint32_t w = t.width, h = t.height;
        for (uint32_t i = 0; i < mipCount; ++i) {
            face.push_back({w, h, r.bytes(levelSize(w, h))});
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }
    }
    return t;
}

} // namespace assets
