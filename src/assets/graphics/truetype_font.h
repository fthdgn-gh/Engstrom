#pragma once

// TrueType and OpenType fonts for the UI windows (a mod's, docs/port/
// modding.md, "Menus and HUD"): a font file baked at one pixel size into
// the bitmap-font model the game's .d8f fonts load into, so the windows'
// text draws them as it draws the game's, at the screen's own size.

#include "assets/graphics/d8f_font.h"

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

// The glyphs of `file` (a .ttf or .otf's bytes) `pixels` tall (the font's
// ascent to descent), on one page: ASCII, Latin-1 and Latin Extended-A,
// Cyrillic and general punctuation (the game's languages), plus the minus
// sign. White with the glyphs' coverage as alpha; the fallback glyph is
// '?'. Throws core::ParseError when the file is not a font it can read.
D8fFont bakeTrueType(const std::vector<uint8_t>& file, float pixels, const std::string& name);

} // namespace assets
