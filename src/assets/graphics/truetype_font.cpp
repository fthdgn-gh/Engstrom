#include "assets/graphics/truetype_font.h"

#include "core/byte_reader.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include <cmath>

namespace assets {

namespace {

struct Range {
    int first, count;
};
// ASCII, Latin-1 and Latin Extended-A, Cyrillic (Russian), general
// punctuation (dashes, quotes, the ellipsis), the minus sign.
constexpr Range kRanges[] = {{0x20, 0x5f}, {0xa0, 0xe0}, {0x400, 0x60}, {0x2010, 0x17}, {0x2212, 1}};
constexpr int kRangeCount = int(sizeof kRanges / sizeof kRanges[0]);

} // namespace

D8fFont bakeTrueType(const std::vector<uint8_t>& file, float pixels, const std::string& name) {
    if (file.empty() || stbtt_GetFontOffsetForIndex(file.data(), 0) < 0) {
        throw core::ParseError(name + ": not a TrueType or OpenType font");
    }
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, file.data(), stbtt_GetFontOffsetForIndex(file.data(), 0))) {
        throw core::ParseError(name + ": not a TrueType or OpenType font");
    }
    std::vector<stbtt_packedchar> chars[kRangeCount];
    stbtt_pack_range ranges[kRangeCount];
    for (int r = 0; r < kRangeCount; ++r) {
        chars[r].assign(size_t(kRanges[r].count), {});
        ranges[r] = {};
        ranges[r].font_size = pixels;
        ranges[r].first_unicode_codepoint_in_range = kRanges[r].first;
        ranges[r].num_chars = kRanges[r].count;
        ranges[r].chardata_for_range = chars[r].data();
    }
    // The smallest square-ish page they fit on (the glyphs' area grows with
    // the size squared).
    D8fPage page;
    bool packed = false;
    for (int side = 256; side <= 4096 && !packed; side *= 2) {
        for (int height : {side / 2, side}) {
            page.width = uint32_t(side), page.height = uint32_t(height);
            page.indices.assign(size_t(side) * size_t(height), 0);
            stbtt_pack_context pc;
            if (!stbtt_PackBegin(&pc, page.indices.data(), side, height, 0, 1, nullptr)) continue;
            stbtt_PackSetOversampling(&pc, 1, 1);
            packed = stbtt_PackFontRanges(&pc, file.data(), 0, ranges, kRangeCount) != 0;
            stbtt_PackEnd(&pc);
            if (packed) break;
        }
    }
    if (!packed) throw core::ParseError(name + ": its glyphs do not fit a 4096 page at " + std::to_string(pixels));

    D8fFont font;
    // White, the coverage as alpha (as the game's plain fonts' palette).
    for (int i = 0; i < 256; ++i) font.palette[size_t(i)] = {255, 255, 255, uint8_t(i)};
    const float w = float(page.width), h = float(page.height);
    for (int r = 0; r < kRangeCount; ++r) {
        for (int i = 0; i < kRanges[r].count; ++i) {
            const stbtt_packedchar& c = chars[r][size_t(i)];
            D8fGlyph g;
            g.code = uint32_t(kRanges[r].first + i);
            g.width = int(c.x1) - int(c.x0);
            g.height = int(c.y1) - int(c.y0);
            g.xOffset = int(std::lround(c.xoff));
            g.yOffset = int(std::lround(c.yoff));
            g.advance = int(std::lround(c.xadvance));
            g.u0 = float(c.x0) / w, g.v0 = float(c.y0) / h, g.u1 = float(c.x1) / w, g.v1 = float(c.y1) / h;
            if (g.code == ' ') font.spaceWidth = g.advance;
            // A codepoint the font lacks packs as its missing-glyph box:
            // left out, so the fallback (or a base letter) stands in.
            if (g.code != ' ' && stbtt_FindGlyphIndex(&info, int(g.code)) == 0) continue;
            font.glyphs.push_back(g);
        }
    }
    // The fallback: '?' as the game's code 65535.
    for (const D8fGlyph& g : font.glyphs) {
        if (g.code == '?') {
            D8fGlyph f = g;
            f.code = 65535;
            font.fallbackIndex = uint32_t(font.glyphs.size());
            font.glyphs.push_back(f);
            break;
        }
    }
    font.pages.push_back(std::move(page));
    return font;
}

} // namespace assets
