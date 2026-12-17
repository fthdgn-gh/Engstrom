#pragma once

// .d8f bitmap fonts (ui.dat fonts\<name>_<width>.d8f, one file per screen
// width: 640, 800, 1024, 1280, 1600). Format: docs/formats/ui-windows.md.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct D8fGlyph {
    uint32_t code = 0;  // character (UTF-16 code unit; 65535: the fallback glyph)
    int width = 0, height = 0;
    int xOffset = 0, yOffset = 0;          // from the pen to the glyph's top left (y < 0: above the baseline)
    int advance = 0;                       // pen movement, pixels
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;  // on its page
    uint32_t page = 0;
};

struct D8fPage {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> indices;  // width x height, into the font's palette
};

struct D8fFont {
    // R, G, B, A by index. Two palettes occur: white with alpha = index
    // (plain fonts), and the outlined fonts' black with alpha 2 x index up
    // to 127, then opaque grey to white from 128 (the glyphs' 2-pixel ring
    // is 127: a black outline).
    std::array<std::array<uint8_t, 4>, 256> palette{};
    int spaceWidth = 0;          // a space's advance, pixels (nothing is drawn)
    uint32_t fallbackIndex = 0;  // the glyph drawn for a character the font lacks
    std::vector<D8fGlyph> glyphs;
    std::vector<D8fPage> pages;
    size_t gameGlyphs = 0;  // how many are the file's own, letters having been added (addLetters); 0: all

    const D8fGlyph* find(uint32_t code) const;  // the fallback glyph for an unknown one, or null
    // How far `code` moves the pen as the game measures text:
    // a space its width, '_' nothing, others their glyph's advance.
    int advance(uint32_t code) const;
    // A page as R, G, B, A pixels, through the palette (as the game builds
    // its font textures).
    std::vector<uint8_t> rgba(const D8fPage& page) const;
    // The game's line height: the glyphs' largest ascent
    // (-yOffset) plus their largest descent (yOffset + height), pixels.
    int lineHeight() const;
};

// Throws core::ParseError on a malformed file.
D8fFont parseD8f(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
