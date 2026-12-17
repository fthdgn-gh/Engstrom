// Tests for assets::bakeTrueType (docs/port/modding.md, "Menus and HUD"):
// a TrueType font baked into the bitmap-font model the UI windows draw.

#include "assets/graphics/truetype_font.h"
#include "assets/graphics/letter_marks.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

} // namespace

int main() {
    std::ifstream in(ENGSTROM_FONT_FILE, std::ios::binary);
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    check(!file.empty(), "the font file reads");

    const assets::D8fFont small = assets::bakeTrueType(file, 16.0f, "noto");
    const assets::D8fFont big = assets::bakeTrueType(file, 64.0f, "noto");
    const assets::D8fGlyph* a = small.find('A');
    const assets::D8fGlyph* bigA = big.find('A');
    check(a && a->width > 0 && a->height > 0 && a->yOffset < 0, "'A' is baked, above the baseline");
    check(a && bigA && bigA->height >= 3 * a->height, "four times the size: about four times as tall");
    check(small.spaceWidth > 0 && small.advance(' ') == small.spaceWidth, "a space advances");
    check(small.find(0x416) != nullptr, "Cyrillic is in (Russian)");
    check(small.find(0x2212) != nullptr, "the minus sign is in");
    check(small.find(0xe000) == &small.glyphs[small.fallbackIndex], "an unknown character: the fallback");
    check(small.pages.size() == 1 &&
              small.pages[0].indices.size() == size_t(small.pages[0].width) * small.pages[0].height,
          "one page");
    check(small.palette[200][3] == 200 && small.palette[200][0] == 255, "white, the coverage as alpha");
    std::printf("line height at 16: %d\n", small.lineHeight());
    check(small.lineHeight() >= 14 && small.lineHeight() < 32, "its line about its size");

    // Letters a font lacks, made from its own (assets::addLetters).
    assets::D8fFont lacking = big;
    const auto isTurkish = [](const assets::D8fGlyph& g) {
        return g.code == 0x11e || g.code == 0x11f || g.code == 0x130 || g.code == 0x131 || g.code == 0x15e ||
               g.code == 0x15f;
    };
    lacking.glyphs.erase(std::remove_if(lacking.glyphs.begin(), lacking.glyphs.end(), isTurkish), lacking.glyphs.end());
    const size_t before = lacking.glyphs.size();
    const int line = lacking.lineHeight();
    check(lacking.find(0x15f) == lacking.find('s'), "a letter it lacks: its base letter");
    assets::addLetters(lacking, "\xc4\x9e\xc4\x9f\xc4\xb0\xc4\xb1\xc5\x9e\xc5\x9f\xc3\xa7");
    check(lacking.glyphs.size() == before + 6 && lacking.pages.size() == 2, "the six it lacks made, on their page");
    const assets::D8fGlyph *s = lacking.find('s'), *cedilla = lacking.find(0x15f), *i = lacking.find('i'),
                           *dotless = lacking.find(0x131), *capital = lacking.find('I'), *dotted = lacking.find(0x130);
    check(cedilla->code == 0x15f && cedilla->advance == s->advance &&
              cedilla->yOffset + cedilla->height > s->yOffset + s->height,
          "s with a cedilla: as wide, deeper");
    check(dotless->code == 0x131 && dotless->yOffset > i->yOffset, "a dotless i: lower than i");
    check(dotted->code == 0x130 && dotted->yOffset < capital->yOffset, "I with a dot: taller than I");
    check(lacking.lineHeight() == line, "the line height as it was");

    bool threw = false;
    try {
        assets::bakeTrueType(std::vector<uint8_t>(64, 7), 16.0f, "junk");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "not a font: an error");
    return failures == 0 ? 0 : 1;
}
