#pragma once

// Letters a .d8f font lacks, made from the ones it has: a language a mod
// adds (docs/port/modding.md, "Languages") may need letters the game's
// fonts were never drawn with, such as Turkish's. Each is its base letter,
// at its size and place, with the mark drawn in the font's own weight
// (and black ring, in the outlined fonts) or, the cedilla, cut from its Ç.

#include "assets/graphics/d8f_font.h"

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

// Adds those of `letters` (UTF-8) that `font` lacks and that can be made
// (a breve, a dot above, a diaeresis, a double acute, a cedilla or comma
// below, the dotless i), on a page
// of their own. The font's line height stays as it was. In a font whose
// small letters are its capitals (the italic title fonts) a missing small
// letter is its capital. Those
// of another alphabet (Cyrillic) come from `other`, a TrueType font, at this
// font's height, lean and ring. The rest keep the base letter (D8fFont::find).
void addLetters(D8fFont& font, const std::string& letters, const std::vector<uint8_t>& other = {});

} // namespace assets
