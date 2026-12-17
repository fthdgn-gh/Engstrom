#include "play/text_font.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace play {

namespace embedded {
// data/fonts/NotoSans-Regular.ttf (cmake/EmbedFile.cmake).
extern const unsigned char notoSans[];
extern const std::size_t notoSansSize;
} // namespace embedded

namespace {

// The codepoints baked: ASCII, Latin-1 and Latin Extended-A (the accents of
// the game's languages and Czech's and Polish), Cyrillic (Russian), and
// general punctuation (dashes, quotes, the ellipsis).
struct Range {
    char32_t first, last;
};
constexpr Range kRanges[] = {{0x20, 0x7e}, {0xa0, 0x17f}, {0x400, 0x45f}, {0x2010, 0x2026}};

} // namespace

std::vector<char32_t> TextFont::codepoints(const std::string& utf8) {
    std::vector<char32_t> out;
    size_t i = 0;
    while (i < utf8.size()) {
        const auto c = static_cast<unsigned char>(utf8[i]);
        size_t extra = 0;
        char32_t cp = c;
        if (c >= 0x80) {
            if ((c & 0xe0) == 0xc0) {
                extra = 1, cp = c & 0x1f;
            } else if ((c & 0xf0) == 0xe0) {
                extra = 2, cp = c & 0x0f;
            } else if ((c & 0xf8) == 0xf0) {
                extra = 3, cp = c & 0x07;
            } else {
                out.push_back(0xfffd);  // a stray continuation or a bad lead byte
                ++i;
                continue;
            }
        }
        bool ok = i + extra < utf8.size();
        for (size_t k = 1; ok && k <= extra; ++k) {
            const auto next = static_cast<unsigned char>(utf8[i + k]);
            ok = (next & 0xc0) == 0x80;
            cp = (cp << 6) | (next & 0x3f);
        }
        out.push_back(ok ? cp : char32_t(0xfffd));
        i += ok ? extra + 1 : 1;
    }
    return out;
}

bool TextFont::covers(char32_t codepoint) {
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, embedded::notoSans, stbtt_GetFontOffsetForIndex(embedded::notoSans, 0))) return false;
    bool inRange = false;
    for (const Range& r : kRanges) inRange = inRange || (codepoint >= r.first && codepoint <= r.last);
    return inRange && stbtt_FindGlyphIndex(&info, int(codepoint)) != 0;
}

TextFont::TextFont(gfx::Device& device, float pixelHeight) : device_(device) {
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, embedded::notoSans, stbtt_GetFontOffsetForIndex(embedded::notoSans, 0)))
        throw std::runtime_error("Engstrom's font cannot be read");
    // The em at `pixelHeight`; the line from the font's own metrics.
    const float scale = stbtt_ScaleForMappingEmToPixels(&info, pixelHeight);
    int asc = 0, desc = 0, gap = 0;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    ascent_ = std::ceil(float(asc) * scale);
    lineHeight_ = std::ceil(float(asc - desc + gap) * scale);

    // The atlas: large enough for every glyph at this size.
    atlasSize_ = pixelHeight <= 40 ? 1024 : pixelHeight <= 80 ? 2048 : 4096;
    std::vector<uint8_t> coverage(size_t(atlasSize_) * size_t(atlasSize_), 0);
    stbtt_pack_context pack;
    if (!stbtt_PackBegin(&pack, coverage.data(), atlasSize_, atlasSize_, 0, 1, nullptr))
        throw std::runtime_error("Engstrom's font: no atlas");
    std::vector<std::vector<stbtt_packedchar>> chars;
    std::vector<stbtt_pack_range> ranges;
    for (const Range& r : kRanges) {
        chars.emplace_back(size_t(r.last - r.first + 1));
        stbtt_pack_range p{};
        p.font_size = STBTT_POINT_SIZE(pixelHeight);
        p.first_unicode_codepoint_in_range = int(r.first);
        p.num_chars = int(r.last - r.first + 1);
        p.chardata_for_range = chars.back().data();
        ranges.push_back(p);
    }
    const bool packed = stbtt_PackFontRanges(&pack, embedded::notoSans, 0, ranges.data(), int(ranges.size())) != 0;
    stbtt_PackEnd(&pack);
    if (!packed) throw std::runtime_error("Engstrom's font does not fit its atlas");

    const float inv = 1.0f / float(atlasSize_);
    for (size_t k = 0; k < ranges.size(); ++k) {
        std::vector<Glyph> glyphs;
        for (const stbtt_packedchar& c : chars[k]) {
            Glyph g;
            g.u0 = float(c.x0) * inv, g.v0 = float(c.y0) * inv, g.u1 = float(c.x1) * inv, g.v1 = float(c.y1) * inv;
            g.x0 = c.xoff, g.y0 = c.yoff, g.x1 = c.xoff2, g.y1 = c.yoff2;
            g.advance = c.xadvance;
            glyphs.push_back(g);
        }
        ranges_.push_back({kRanges[k].first, std::move(glyphs)});
    }

    // White, the coverage as alpha (straight alpha, as the overlays blend).
    std::vector<uint8_t> rgba(coverage.size() * 4);
    for (size_t i = 0; i < coverage.size(); ++i) {
        rgba[i * 4 + 0] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 255;
        rgba[i * 4 + 3] = coverage[i];
    }
    atlas_ = device.createTexture(gfx::TextureFormat::RGBA8,
                                  {{uint32_t(atlasSize_), uint32_t(atlasSize_), rgba.data(), rgba.size()}});

    // A unit quad; each glyph scales it and picks its part of the atlas.
    std::vector<gfx::Vertex> v(4);
    const float corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i) {
        v[size_t(i)] = gfx::Vertex{};
        v[size_t(i)].position[0] = corners[i][0];
        v[size_t(i)].position[1] = corners[i][1];
        v[size_t(i)].uv[0] = corners[i][0];
        v[size_t(i)].uv[1] = corners[i][1];
        std::memset(v[size_t(i)].colour, 255, sizeof v[size_t(i)].colour);
    }
    quad_ = device.createMesh(v, {0, 1, 2, 0, 2, 3});
}

TextFont::~TextFont() {
    device_.destroyMesh(quad_);
    device_.destroyTexture(atlas_);
}

const TextFont::Glyph* TextFont::glyph(char32_t codepoint) const {
    for (const auto& [first, glyphs] : ranges_) {
        if (codepoint >= first && codepoint < first + glyphs.size()) return &glyphs[codepoint - first];
    }
    return nullptr;
}

float TextFont::width(const std::string& utf8) const {
    float w = 0;
    const Glyph* blank = glyph(U'?');
    for (char32_t c : codepoints(utf8)) {
        const Glyph* g = glyph(c);
        w += (g ? g : blank)->advance;
    }
    return w;
}

void TextFont::draw(gfx::Device& device, const std::string& utf8, float x, float y, const float colour[4],
                    float frameWidth, float frameHeight) const {
    const float sx = 2.0f / frameWidth, sy = 2.0f / frameHeight;
    float pen = std::round(x);
    const float baseline = std::round(y + ascent_);
    for (char32_t c : codepoints(utf8)) {
        const Glyph* g = glyph(c);
        if (!g) g = glyph(U'?');
        if (!g) continue;
        if (g->x1 > g->x0) {
            const float x0 = pen + g->x0, y0 = baseline + g->y0;
            const float w = g->x1 - g->x0, h = g->y1 - g->y0;
            gfx::DrawCall call;
            call.mesh = quad_;
            call.indexCount = 6;
            call.texture = atlas_;
            call.sampler = {gfx::Filter::Nearest, gfx::Filter::Nearest, gfx::Filter::Nearest, gfx::AddressMode::Clamp,
                            gfx::AddressMode::Clamp};
            call.shading = gfx::Shading::Unlit;
            call.blend = gfx::BlendMode::AlphaBlend;
            call.overlay = true;
            call.fog = false;
            call.uvScale[0] = g->u1 - g->u0;
            call.uvScale[1] = g->v1 - g->v0;
            call.uvOffset[0] = g->u0;
            call.uvOffset[1] = g->v0;
            std::memcpy(call.tint, colour, sizeof call.tint);
            call.model = core::Mat4::identity();
            call.model.m[0] = w * sx;
            call.model.m[3] = x0 * sx - 1.0f;
            call.model.m[5] = -h * sy;
            call.model.m[7] = 1.0f - y0 * sy;
            device.draw(call);
        }
        pen += g->advance;
    }
}

std::vector<uint8_t> TextFont::fileBytes() {
    return std::vector<uint8_t>(embedded::notoSans, embedded::notoSans + embedded::notoSansSize);
}

} // namespace play
