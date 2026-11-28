// Tests for gfx::decodeBlocks on hand-made blocks: BC1's four- and
// three-colour modes, BC2's explicit alpha, BC3's interpolated alpha, and a
// size that is not a multiple of four.

#include "gfx/block_decode.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool pixel(const std::vector<uint8_t>& rgba, uint32_t width, uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b,
           uint8_t a) {
    const uint8_t* p = &rgba[(size_t(y) * width + x) * 4];
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

} // namespace

int main() {
    using gfx::TextureFormat;

    // BC1, four colours (c0 > c1): red and blue; row 0 indices 0,1,2,3.
    const uint8_t fourColours[8] = {0x00, 0xF8, 0x1F, 0x00, 0xE4, 0x00, 0x00, 0x00};
    auto rgba = gfx::decodeBlocks(TextureFormat::BC1, 4, 4, fourColours, sizeof fourColours);
    check(rgba.size() == 64, "BC1: 4x4 pixels");
    check(pixel(rgba, 4, 0, 0, 255, 0, 0, 255), "BC1: index 0 is c0 (red)");
    check(pixel(rgba, 4, 1, 0, 0, 0, 255, 255), "BC1: index 1 is c1 (blue)");
    check(pixel(rgba, 4, 2, 0, 170, 0, 85, 255), "BC1: index 2 is 2/3 c0 + 1/3 c1");
    check(pixel(rgba, 4, 3, 0, 85, 0, 170, 255), "BC1: index 3 is 1/3 c0 + 2/3 c1");
    check(pixel(rgba, 4, 0, 1, 255, 0, 0, 255), "BC1: row 1 (indices 0) is c0");

    // BC1, three colours and transparent (c0 <= c1): index 3 is clear black.
    const uint8_t threeColours[8] = {0x1F, 0x00, 0x00, 0xF8, 0xFF, 0x00, 0x00, 0x00};
    rgba = gfx::decodeBlocks(TextureFormat::BC1, 4, 4, threeColours, sizeof threeColours);
    check(pixel(rgba, 4, 0, 0, 0, 0, 0, 0), "BC1 three-colour: index 3 is transparent black");
    check(pixel(rgba, 4, 0, 1, 0, 0, 255, 255), "BC1 three-colour: index 0 is c0 (blue)");

    // BC2: alpha nibbles 0..15 across the block, white colour.
    uint8_t bc2[16] = {0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    rgba = gfx::decodeBlocks(TextureFormat::BC2, 4, 4, bc2, sizeof bc2);
    check(pixel(rgba, 4, 0, 0, 255, 255, 255, 0), "BC2: first pixel's alpha 0");
    check(pixel(rgba, 4, 1, 0, 255, 255, 255, 17), "BC2: second pixel's alpha 1 x 17");
    check(pixel(rgba, 4, 3, 3, 255, 255, 255, 255), "BC2: last pixel's alpha 15 x 17");

    // BC3: alpha ends 255 and 0 (eight steps), index 1 for the first pixel.
    uint8_t bc3[16] = {255, 0, 0x01, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    rgba = gfx::decodeBlocks(TextureFormat::BC3, 4, 4, bc3, sizeof bc3);
    check(pixel(rgba, 4, 0, 0, 255, 255, 255, 0), "BC3: index 1 is alpha1 (0)");
    check(pixel(rgba, 4, 1, 0, 255, 255, 255, 255), "BC3: index 0 is alpha0 (255)");

    // A 6 x 2 BC1 texture: two blocks across, cut to the size.
    const uint8_t twoBlocks[16] = {0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0, 0x1F, 0x00, 0x1F, 0x00, 0, 0, 0, 0};
    rgba = gfx::decodeBlocks(TextureFormat::BC1, 6, 2, twoBlocks, sizeof twoBlocks);
    check(rgba.size() == 6 * 2 * 4, "BC1 6x2: 12 pixels");
    check(pixel(rgba, 6, 3, 1, 255, 0, 0, 255) && pixel(rgba, 6, 4, 1, 0, 0, 255, 255),
          "BC1 6x2: the second block starts at x = 4");
    check(gfx::decodeBlocks(TextureFormat::BC1, 8, 8, twoBlocks, sizeof twoBlocks).empty(), "too short: empty");

    return failures ? 1 : 0;
}
