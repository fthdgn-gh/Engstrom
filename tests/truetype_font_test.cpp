// Tests for assets::bakeTrueType (docs/port/modding.md, "Menus and HUD"):
// a TrueType font baked into the bitmap-font model the UI windows draw.

#include "assets/graphics/truetype_font.h"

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
    check(small.pages.size() == 1 && small.pages[0].indices.size() == size_t(small.pages[0].width) * small.pages[0].height,
          "one page");
    check(small.palette[200][3] == 200 && small.palette[200][0] == 255, "white, the coverage as alpha");
    std::printf("line height at 16: %d\n", small.lineHeight());
    check(small.lineHeight() >= 14 && small.lineHeight() < 32, "its line about its size");

    bool threw = false;
    try {
        assets::bakeTrueType(std::vector<uint8_t>(64, 7), 16.0f, "junk");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "not a font: an error");
    return failures == 0 ? 0 : 1;
}
