#include "assets/graphics/letter_marks.h"

#include "assets/graphics/truetype_font.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace assets {

namespace {

enum class Mark { Breve, Dot, Diaeresis, DoubleAcute, Cedilla, Dotless };

struct Recipe {
    uint32_t code, base;
    Mark mark;
};
constexpr Recipe kRecipes[] = {
    {0x11e, 'G', Mark::Breve},       {0x11f, 'g', Mark::Breve},        // Ğ ğ
    {0x102, 'A', Mark::Breve},       {0x103, 'a', Mark::Breve},        // Ă ă
    {0x15e, 'S', Mark::Cedilla},     {0x15f, 's', Mark::Cedilla},      // Ş ş
    {0x218, 'S', Mark::Cedilla},     {0x219, 's', Mark::Cedilla},      // Ș ș (a comma below: the same at these sizes)
    {0x21a, 'T', Mark::Cedilla},     {0x21b, 't', Mark::Cedilla},      // Ț ț
    {0xc7, 'C', Mark::Cedilla},      {0xe7, 'c', Mark::Cedilla},       // Ç ç
    {0xd6, 'O', Mark::Diaeresis},    {0xf6, 'o', Mark::Diaeresis},     // Ö ö
    {0xdc, 'U', Mark::Diaeresis},    {0xfc, 'u', Mark::Diaeresis},     // Ü ü
    {0x150, 'O', Mark::DoubleAcute}, {0x151, 'o', Mark::DoubleAcute},  // Ő ő
    {0x170, 'U', Mark::DoubleAcute}, {0x171, 'u', Mark::DoubleAcute},  // Ű ű
    {0x130, 'I', Mark::Dot},         {0x131, 'i', Mark::Dotless},      // İ ı
    {0x17b, 'Z', Mark::Dot},         {0x17c, 'z', Mark::Dot},          // Ż ż
};

// A small letter's capital (0: it is none, or one the fonts never need).
uint32_t capitalOf(uint32_t code) {
    if (code == 0x131) return 'I';
    if (code >= 0x430 && code <= 0x44f) return code - 0x20;  // Cyrillic
    if (code >= 0x450 && code <= 0x45f) return code - 0x50;
    if (code == 0x491) return 0x490;
    if (code >= 0xe0 && code <= 0xfe && code != 0xf7) return code - 0x20;
    const bool pairs =
        (code >= 0x100 && code <= 0x137) || (code >= 0x14a && code <= 0x177) || (code >= 0x218 && code <= 0x21b);
    return pairs && code % 2 == 1 ? code - 1 : 0;
}

// A glyph's pixels (palette indices), placed from the pen.
struct Bitmap {
    int x = 0, y = 0, width = 0, height = 0, advance = 0;
    std::vector<uint8_t> pixels;

    uint8_t at(int px, int py) const {  // from the pen
        const int i = px - x, j = py - y;
        return i < 0 || j < 0 || i >= width || j >= height ? uint8_t(0) : pixels[size_t(j) * size_t(width) + size_t(i)];
    }
    // Grown to hold the box too.
    void include(int left, int top, int right, int bottom) {
        Bitmap b;
        b.x = std::min(x, left), b.y = std::min(y, top), b.advance = advance;
        b.width = std::max(x + width, right) - b.x, b.height = std::max(y + height, bottom) - b.y;
        b.pixels.assign(size_t(b.width) * size_t(b.height), 0);
        for (int j = 0; j < height; ++j) {
            for (int i = 0; i < width; ++i) b.put(x + i, y + j, pixels[size_t(j) * size_t(width) + size_t(i)]);
        }
        *this = std::move(b);
    }
    // The stronger of the two: ink over the ring over nothing (both
    // palettes rise that way).
    void put(int px, int py, uint8_t value) {
        uint8_t& p = pixels[size_t(py - y) * size_t(width) + size_t(px - x)];
        p = std::max(p, value);
    }
};

constexpr uint8_t kInk = 160;  // clearly the letter itself, in both palettes

const D8fGlyph* own(const D8fFont& font, uint32_t code) {
    for (const D8fGlyph& g : font.glyphs) {
        if (g.code == code) return g.width > 0 && g.height > 0 ? &g : nullptr;
    }
    return nullptr;
}

std::optional<Bitmap> cut(const D8fFont& font, uint32_t code) {
    const D8fGlyph* g = own(font, code);
    if (!g || g->page >= font.pages.size()) return std::nullopt;
    const D8fPage& page = font.pages[g->page];
    const int left = int(std::lround(g->u0 * float(page.width))), top = int(std::lround(g->v0 * float(page.height)));
    if (left < 0 || top < 0 || left + g->width > int(page.width) || top + g->height > int(page.height))
        return std::nullopt;
    Bitmap b{g->xOffset, g->yOffset, g->width, g->height, g->advance, {}};
    b.pixels.reserve(size_t(g->width) * size_t(g->height));
    for (int j = 0; j < g->height; ++j) {
        const auto row = page.indices.begin() + std::ptrdiff_t(size_t(top + j) * page.width + size_t(left));
        b.pixels.insert(b.pixels.end(), row, row + g->width);
    }
    return b;
}

// The ink's box, from the pen (right and bottom past the last pixel).
struct Box {
    int left = 0, top = 0, right = 0, bottom = 0;
};
std::optional<Box> ink(const Bitmap& b, int fromY = -100000, int toY = 100000) {
    Box box{100000, 100000, -100000, -100000};
    for (int y = std::max(b.y, fromY); y < std::min(b.y + b.height, toY); ++y) {
        for (int x = b.x; x < b.x + b.width; ++x) {
            if (b.at(x, y) < kInk) continue;
            box = {std::min(box.left, x), std::min(box.top, y), std::max(box.right, x + 1),
                   std::max(box.bottom, y + 1)};
        }
    }
    if (box.left >= box.right) return std::nullopt;
    return box;
}

// What the marks are drawn by: the stem's width, the ring round the
// letters (0: a plain font) and where marks over a capital go.
struct Style {
    float stem = 2.0f, ring = 0.0f;
    float markTop = 0.0f, markBottom = 0.0f;  // over a capital, from the pen
    int capitalTop = 0;
    float capital = 0.0f, lean = 0.0f;  // a capital's height; how far right a pixel up goes
};

std::optional<Style> styleOf(const D8fFont& font) {
    const auto i = cut(font, 'I'), o = cut(font, 'O');
    if (!i || !o) return std::nullopt;
    const auto stem = ink(*i), round = ink(*o);
    if (!stem || !round) return std::nullopt;
    Style s;
    const int middle = (stem->top + stem->bottom) / 2;
    int inked = 0, ringed = 0;
    for (int x = i->x; x < i->x + i->width; ++x) {
        const uint8_t v = i->at(x, middle);
        inked += v >= kInk;
        ringed += v >= 64 && v < 128;
    }
    s.stem = float(std::max(1, inked));
    // Outlined: the palette's lower half is black (d8f_font.h).
    if (font.palette[100][0] == 0 && font.palette[100][3] > 0) s.ring = float(ringed) / 2.0f;
    s.capitalTop = round->top;
    s.capital = float(stem->bottom - stem->top);
    const int slice = std::max(1, (stem->bottom - stem->top) / 5);
    const auto head = ink(*i, stem->top, stem->top + slice), foot = ink(*i, stem->bottom - slice, stem->bottom);
    if (head && foot && stem->bottom - stem->top > slice) {
        const float across = float(head->left + head->right - foot->left - foot->right) / 2.0f;
        const float lean = across / float(stem->bottom - stem->top - slice);
        if (lean > 0.1f) s.lean = lean;
    }
    // Where the font's own Ö has its dots; else a fifth of a capital up.
    const float capital = float(round->bottom - round->top);
    s.markBottom = float(round->top) - std::max(1.0f, capital * 0.07f);
    s.markTop = s.markBottom - capital * 0.17f;
    if (const auto dots = cut(font, 0xd6)) {
        if (const auto box = ink(*dots); box && box->top < round->top - 1) s.markTop = float(box->top);
    }
    s.markTop = std::min(s.markTop, s.markBottom - 2.0f);
    return s;
}

// Draws a shape by its distance (negative inside) into `b`: soft edges,
// the font's ring round it.
template <typename Distance>
void draw(Bitmap& b, const Style& style, float left, float top, float right, float bottom, const Distance& distance) {
    const int pad = int(std::ceil(style.ring)) + 1;
    const int x0 = int(std::floor(left)) - pad, y0 = int(std::floor(top)) - pad;
    const int x1 = int(std::ceil(right)) + pad, y1 = int(std::ceil(bottom)) + pad;
    b.include(x0, y0, x1, y1);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const float d = distance(float(x) + 0.5f, float(y) + 0.5f);
            const float inside = std::clamp(0.5f - d, 0.0f, 1.0f);
            float value = inside * 255.0f;
            if (style.ring > 0.0f) {
                value =
                    inside > 0.0f ? 128.0f + inside * 127.0f : 127.0f * std::clamp(style.ring + 0.5f - d, 0.0f, 1.0f);
            }
            if (value > 0.0f) b.put(x, y, uint8_t(std::lround(value)));
        }
    }
}

void drawDot(Bitmap& b, const Style& s, float centre, float top, float bottom) {
    const float r = std::max(0.9f, std::min((bottom - top) / 2.0f, s.stem * 0.65f));
    const float y = bottom - r;
    draw(b, s, centre - r, y - r, centre + r, y + r,
         [&](float px, float py) { return std::hypot(px - centre, py - y) - r; });
}

// Two strokes leaning right, side by side.
void drawDoubleAcute(Bitmap& b, const Style& s, float centre, float top, float bottom, float width) {
    const float thick = std::clamp(s.stem * 0.5f, 1.1f, std::max(1.1f, (bottom - top) * 0.6f)), r = thick / 2.0f;
    const float lean = (bottom - top) * 0.45f, apart = std::max(width * 0.17f, thick * 0.9f);
    for (const float x : {centre - apart, centre + apart}) {
        const float x0 = x - lean / 2.0f, y0 = bottom - r, x1 = x + lean / 2.0f, y1 = top + r;
        draw(b, s, x0 - r, top, x1 + r, bottom, [&](float px, float py) {
            const float dx = x1 - x0, dy = y1 - y0, length = std::max(dx * dx + dy * dy, 1e-3f);
            const float t = std::clamp(((px - x0) * dx + (py - y0) * dy) / length, 0.0f, 1.0f);
            return std::hypot(px - x0 - t * dx, py - y0 - t * dy) - r;
        });
    }
}

void drawBreve(Bitmap& b, const Style& s, float centre, float top, float bottom, float width) {
    // The lower part of a ring, its ends at the top: a shallow bowl.
    const float thick = std::clamp(s.stem * 0.55f, 1.2f, std::max(1.2f, (bottom - top) * 0.5f));
    const float half = std::max(width / 2.0f, thick), depth = std::max(bottom - top - thick, 1.0f);
    const float radius = (half * half + depth * depth) / (2.0f * depth);
    const float cy = bottom - thick / 2.0f - radius, rim = cy + radius - depth;
    draw(b, s, centre - half - thick, top - thick, centre + half + thick, bottom, [&](float px, float py) {
        const float dx = px - centre;
        if (py >= rim) return std::fabs(std::hypot(dx, py - cy) - radius) - thick / 2.0f;
        return std::hypot(std::fabs(dx) - half, py - rim) - thick / 2.0f;  // the round ends
    });
}

std::optional<Bitmap> make(const D8fFont& font, const Style& style, const Recipe& recipe) {
    auto b = cut(font, recipe.base);
    if (!b) return std::nullopt;
    const auto box = ink(*b);
    if (!box) return std::nullopt;
    if (recipe.mark == Mark::Cedilla) {
        // What its Ç (or ç) has below its C.
        const bool small = recipe.base >= 'a' && recipe.code != 0xe7 && own(font, 0xe7) && own(font, 'c');
        const auto from = cut(font, small ? 0xe7 : 0xc7), plain = cut(font, small ? 'c' : 'C');
        if (recipe.code == 0xc7 || !from || !plain) return std::nullopt;
        const auto letter = ink(*plain);
        if (!letter || !ink(*from, letter->bottom)) return std::nullopt;
        // Centre under centre, its top at the letter's foot.
        const int dx = (box->left + box->right - letter->left - letter->right) / 2, dy = box->bottom - letter->bottom;
        b->include(from->x + dx, letter->bottom + dy, from->x + from->width + dx, from->y + from->height + dy);
        for (int y = letter->bottom; y < from->y + from->height; ++y) {
            for (int x = from->x; x < from->x + from->width; ++x) b->put(x + dx, y + dy, from->at(x, y));
        }
        return b;
    }
    if (recipe.mark == Mark::Dotless) {
        // The i's stem from the small letters' height down, its top end
        // (ring and all) brought down to it.
        const auto u = cut(font, 'u');
        const auto height = u ? ink(*u) : std::nullopt;
        if (!height || height->top <= box->top) return cut(font, 'I');
        const int down = height->top - box->top, end = box->top + 1;
        Bitmap out{b->x, b->y + down, b->width, b->height - down, b->advance, {}};
        for (int y = out.y; y < out.y + out.height; ++y) {
            for (int x = out.x; x < out.x + out.width; ++x)
                out.pixels.push_back(b->at(x, y - down < end ? y - down : y));
        }
        return out;
    }
    // Above: over the top of the letter (a leaning one's is to the right),
    // as far over it as the font's marks are over a capital.
    const auto upper = ink(*b, box->top, box->top + std::max(1, (box->bottom - box->top) / 4));
    const float centre = float(upper ? upper->left + upper->right : box->left + box->right) / 2.0f;
    const float down = float(box->top - style.capitalTop);
    const float top = style.markTop + down, bottom = style.markBottom + down;
    const float width = float(box->right - box->left);
    switch (recipe.mark) {
        case Mark::Breve:
            drawBreve(*b, style, centre, top, bottom, width * 0.45f);
            break;
        case Mark::DoubleAcute:
            drawDoubleAcute(*b, style, centre, top, bottom, width);
            break;
        case Mark::Diaeresis:
            drawDot(*b, style, centre - width * 0.2f, top, bottom);
            drawDot(*b, style, centre + width * 0.2f, top, bottom);
            break;
        default:
            drawDot(*b, style, centre, top, bottom);
            break;
    }
    return b;
}

// A letter of a TrueType font in this one's style.
std::optional<Bitmap> borrow(const std::vector<uint8_t>& other, const Style& style, uint32_t code) {
    const LetterImage letter = trueTypeLetter(other, code, style.capital);
    if (letter.width <= 0) return std::nullopt;
    // Leaning: each row moved by its height over the line, between pixels.
    const int above = std::max(0, -letter.y), below = std::max(0, letter.y + letter.height);
    const int left = int(std::floor(-style.lean * float(below))), right = int(std::ceil(style.lean * float(above)));
    const int ring = int(std::ceil(style.ring)), pad = ring + 1;
    Bitmap b;
    b.x = letter.x + left - pad, b.y = letter.y - pad;
    b.width = letter.width + right - left + 2 * pad, b.height = letter.height + 2 * pad;
    b.advance = int(std::lround(letter.advance));
    b.pixels.assign(size_t(b.width) * size_t(b.height), 0);
    std::vector<float> inked(b.pixels.size(), 0.0f);
    for (int j = 0; j < letter.height; ++j) {
        const float shift = style.lean * -(float(letter.y + j) + 0.5f);
        const auto from = [&](int i) {
            return i < 0 || i >= letter.width ? 0.0f : float(letter.coverage[size_t(j * letter.width + i)]) / 255.0f;
        };
        for (int x = 0; x < b.width; ++x) {
            const float at = float(b.x + x - letter.x) - shift, whole = std::floor(at);
            inked[size_t(j + pad) * size_t(b.width) + size_t(x)] =
                from(int(whole)) * (1.0f - (at - whole)) + from(int(whole) + 1) * (at - whole);
        }
    }
    for (int y = 0; y < b.height; ++y) {
        for (int x = 0; x < b.width; ++x) {
            const float own = inked[size_t(y * b.width + x)];
            float value = own * 255.0f;
            if (style.ring > 0.0f) {
                float near = 0.0f;
                for (int j = std::max(0, y - pad); j <= std::min(b.height - 1, y + pad); ++j) {
                    for (int i = std::max(0, x - pad); i <= std::min(b.width - 1, x + pad); ++i) {
                        const float reach =
                            std::clamp(style.ring + 0.5f - std::hypot(float(i - x), float(j - y)), 0.0f, 1.0f);
                        near = std::max(near, reach * inked[size_t(j * b.width + i)]);
                    }
                }
                value = own > 0.02f ? 128.0f + own * 127.0f : near * 127.0f;
            }
            b.pixels[size_t(y * b.width + x)] = uint8_t(std::lround(value));
        }
    }
    return b;
}

// The small letters are the capitals again (the italic title fonts).
bool oneCase(const D8fFont& font) {
    const auto small = cut(font, 'g'), capital = cut(font, 'G');
    return small && capital && small->width == capital->width && small->pixels == capital->pixels;
}

} // namespace

void addLetters(D8fFont& font, const std::string& letters, const std::vector<uint8_t>& other) {
    const std::optional<Style> style = styleOf(font);
    if (!style) return;
    const bool capitals = oneCase(font);
    std::vector<std::pair<uint32_t, Bitmap>> made;
    for (const uint32_t code : core::utf8ToCodes(letters)) {
        if (own(font, code)) continue;
        const uint32_t wanted = capitals && capitalOf(code) != 0 ? capitalOf(code) : code;
        std::optional<Bitmap> b;
        if (wanted != code) b = cut(font, wanted);
        for (const Recipe& r : kRecipes) {
            if (!b && r.code == wanted) b = make(font, *style, r);
        }
        if (!b && !other.empty()) b = borrow(other, *style, wanted);
        if (b) made.emplace_back(code, std::move(*b));
    }
    if (made.empty()) return;
    // Their page: rows of them, a pixel apart, its sides powers of two.
    D8fPage page;
    page.width = 64;
    for (const auto& [code, b] : made) {
        while (int(page.width) < b.width + 2) page.width *= 2;
    }
    std::vector<std::pair<int, int>> places;
    int bottom = 0;
    for (;; page.width *= 2) {
        places.clear();
        int x = 1, y = 1, row = 0;
        for (const auto& [code, b] : made) {
            if (x + b.width + 1 > int(page.width)) x = 1, y += row + 1, row = 0;
            places.emplace_back(x, y);
            x += b.width + 1;
            row = std::max(row, b.height);
        }
        bottom = y + row + 1;
        if (bottom <= int(page.width)) break;
    }
    page.height = 16;
    while (int(page.height) < bottom) page.height *= 2;
    page.indices.assign(size_t(page.width) * page.height, 0);
    const uint32_t number = uint32_t(font.pages.size());
    if (font.gameGlyphs == 0) font.gameGlyphs = font.glyphs.size();
    for (size_t i = 0; i < made.size(); ++i) {
        const auto& [code, b] = made[i];
        const auto [x, y] = places[i];
        for (int j = 0; j < b.height; ++j) {
            std::copy_n(b.pixels.begin() + std::ptrdiff_t(j) * b.width, b.width,
                        page.indices.begin() + std::ptrdiff_t(size_t(y + j) * page.width + size_t(x)));
        }
        D8fGlyph g;
        g.code = code;
        g.width = b.width, g.height = b.height;
        g.xOffset = b.x, g.yOffset = b.y, g.advance = b.advance;
        g.u0 = float(x) / float(page.width), g.u1 = float(x + b.width) / float(page.width);
        g.v0 = float(y) / float(page.height), g.v1 = float(y + b.height) / float(page.height);
        g.page = number;
        // (A glyph kept empty in the game's file gives way.)
        const auto empty = std::find_if(font.glyphs.begin(), font.glyphs.end(),
                                        [&, c = code](const D8fGlyph& old) { return old.code == c; });
        if (empty != font.glyphs.end()) {
            *empty = g;
        } else {
            font.glyphs.push_back(g);
        }
    }
    font.pages.push_back(std::move(page));
}

} // namespace assets
