#include "gfx/block_decode.h"

#include <algorithm>

namespace gfx {

namespace {

struct Colour {
    uint8_t r, g, b, a;
};

Colour fromRgb565(uint16_t c) {
    const uint8_t r = uint8_t((c >> 11) & 31), g = uint8_t((c >> 5) & 63), b = uint8_t(c & 31);
    return {uint8_t((r << 3) | (r >> 2)), uint8_t((g << 2) | (g >> 4)), uint8_t((b << 3) | (b >> 2)), 255};
}

Colour mix(Colour a, Colour b, int wa, int wb, int total) {
    return {uint8_t((a.r * wa + b.r * wb) / total), uint8_t((a.g * wa + b.g * wb) / total),
            uint8_t((a.b * wa + b.b * wb) / total), 255};
}

// The colour block (8 bytes) of any of the three: two RGB565 ends and 2-bit
// indices. BC1 with c0 <= c1 has three colours and transparent black.
void colourBlock(const uint8_t* block, bool bc1, Colour out[16]) {
    const uint16_t c0 = uint16_t(block[0] | (block[1] << 8)), c1 = uint16_t(block[2] | (block[3] << 8));
    Colour palette[4] = {fromRgb565(c0), fromRgb565(c1), {}, {}};
    if (!bc1 || c0 > c1) {
        palette[2] = mix(palette[0], palette[1], 2, 1, 3);
        palette[3] = mix(palette[0], palette[1], 1, 2, 3);
    } else {
        palette[2] = mix(palette[0], palette[1], 1, 1, 2);
        palette[3] = {0, 0, 0, 0};
    }
    const uint32_t indices = uint32_t(block[4] | (block[5] << 8) | (block[6] << 16) | (uint32_t(block[7]) << 24));
    for (int i = 0; i < 16; ++i) out[i] = palette[(indices >> (2 * i)) & 3];
}

// BC2's alpha: 4 bits a pixel.
void explicitAlpha(const uint8_t* block, Colour out[16]) {
    for (int i = 0; i < 16; ++i) {
        const uint8_t nibble = uint8_t((block[i / 2] >> (4 * (i % 2))) & 15);
        out[i].a = uint8_t(nibble * 17);
    }
}

// BC3's alpha: two ends and 3-bit indices (six steps between, or four and
// the ends 0 and 255).
void interpolatedAlpha(const uint8_t* block, Colour out[16]) {
    const int a0 = block[0], a1 = block[1];
    int palette[8] = {a0, a1};
    if (a0 > a1) {
        for (int i = 1; i < 7; ++i) palette[i + 1] = ((7 - i) * a0 + i * a1) / 7;
    } else {
        for (int i = 1; i < 5; ++i) palette[i + 1] = ((5 - i) * a0 + i * a1) / 5;
        palette[6] = 0;
        palette[7] = 255;
    }
    uint64_t indices = 0;
    for (int i = 0; i < 6; ++i) indices |= uint64_t(block[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i) out[i].a = uint8_t(palette[(indices >> (3 * i)) & 7]);
}

} // namespace

std::vector<uint8_t> decodeBlocks(TextureFormat format, uint32_t width, uint32_t height, const uint8_t* data,
                                  size_t size) {
    const size_t blockBytes = format == TextureFormat::BC1 ? 8 : 16;
    const uint32_t blocksX = std::max(1u, (width + 3) / 4), blocksY = std::max(1u, (height + 3) / 4);
    if (size < size_t(blocksX) * blocksY * blockBytes) return {};
    std::vector<uint8_t> rgba(size_t(width) * height * 4);
    Colour pixels[16];
    for (uint32_t by = 0; by < blocksY; ++by) {
        for (uint32_t bx = 0; bx < blocksX; ++bx) {
            const uint8_t* block = data + (size_t(by) * blocksX + bx) * blockBytes;
            if (format == TextureFormat::BC1) {
                colourBlock(block, true, pixels);
            } else {
                colourBlock(block + 8, false, pixels);
                if (format == TextureFormat::BC2) explicitAlpha(block, pixels);
                if (format == TextureFormat::BC3) interpolatedAlpha(block, pixels);
            }
            for (uint32_t y = 0; y < 4 && by * 4 + y < height; ++y) {
                for (uint32_t x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    const Colour& c = pixels[y * 4 + x];
                    uint8_t* out = &rgba[((size_t(by) * 4 + y) * width + bx * 4 + x) * 4];
                    out[0] = c.r, out[1] = c.g, out[2] = c.b, out[3] = c.a;
                }
            }
        }
    }
    return rgba;
}

} // namespace gfx
