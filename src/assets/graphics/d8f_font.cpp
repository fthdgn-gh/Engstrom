#include "assets/graphics/d8f_font.h"

#include "core/byte_reader.h"

#include <algorithm>

namespace assets {

const D8fGlyph* D8fFont::find(uint32_t code) const {
    // The game keeps the glyphs in a map by code.
    for (const D8fGlyph& g : glyphs) {
        if (g.code == code) return &g;
    }
    return fallbackIndex < glyphs.size() ? &glyphs[fallbackIndex] : nullptr;
}

int D8fFont::advance(uint32_t code) const {
    if (code == ' ') return spaceWidth;
    if (code == '_') return 0;
    const D8fGlyph* g = find(code);
    return g ? g->advance : 0;
}

std::vector<uint8_t> D8fFont::rgba(const D8fPage& page) const {
    std::vector<uint8_t> out(page.indices.size() * 4);
    for (size_t i = 0; i < page.indices.size(); ++i) {
        const auto& c = palette[page.indices[i]];
        for (int k = 0; k < 4; ++k) out[i * 4 + size_t(k)] = c[size_t(k)];
    }
    return out;
}

int D8fFont::lineHeight() const {
    int ascent = 0, descent = 0;
    for (const D8fGlyph& g : glyphs) {
        ascent = std::max(ascent, -g.yOffset);
        descent = std::max(descent, g.yOffset + g.height);
    }
    return ascent + descent;
}

D8fFont parseD8f(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    D8fFont font;
    for (auto& c : font.palette) {  // stored B, G, R, A
        const uint8_t b = r.u8(), g = r.u8(), red = r.u8(), a = r.u8();
        c = {red, g, b, a};
    }
    const uint32_t count = r.u32();
    font.fallbackIndex = r.u32();  // the last glyph in every file (code 65535)
    font.spaceWidth = r.i32();
    if (count > 4096) throw core::ParseError(name + ": " + std::to_string(count) + " glyphs");
    font.glyphs.resize(count);
    for (D8fGlyph& g : font.glyphs) {
        g.code = r.u16();
        r.u16();  // 36 or 65535 (meaning not known)
        g.width = r.i32();
        g.height = r.i32();
        g.xOffset = r.i32();
        g.yOffset = r.i32();
        g.advance = r.i32();
        r.i32();  // 0
        g.u0 = r.f32();
        g.v0 = r.f32();
        g.u1 = r.f32();
        g.v1 = r.f32();
        g.page = r.u32();
    }
    const uint32_t pages = r.u32();
    if (pages > 256) throw core::ParseError(name + ": " + std::to_string(pages) + " pages");
    font.pages.resize(pages);
    for (D8fPage& p : font.pages) {
        p.width = r.u32();
        p.height = r.u32();
        if (p.width > 4096 || p.height > 4096) throw core::ParseError(name + ": page size");
        p.indices = r.bytes(size_t(p.width) * p.height);
    }
    if (!r.atEnd()) throw core::ParseError(name + ": " + std::to_string(r.remaining()) + " bytes left over");
    for (const D8fGlyph& g : font.glyphs) {
        if (g.page >= pages) throw core::ParseError(name + ": a glyph on a page past the last");
    }
    return font;
}

} // namespace assets
