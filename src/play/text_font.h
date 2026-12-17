#pragma once

// Engstrom's own font (Noto Sans, data/fonts, compiled in), drawn at a pixel
// size of the frame: what the port draws before the game's files are found
// (the error screen). Latin with the accents of the game's languages,
// Cyrillic, and common punctuation; text is UTF-8.

#include "gfx/device.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace play {

class TextFont {
public:
    // The font baked at `pixelHeight` (the em, in pixels). Throws
    // std::runtime_error when it cannot be.
    TextFont(gfx::Device& device, float pixelHeight);
    ~TextFont();
    TextFont(const TextFont&) = delete;
    TextFont& operator=(const TextFont&) = delete;

    float lineHeight() const { return lineHeight_; }  // from one baseline to the next, pixels
    float ascent() const { return ascent_; }          // the baseline below a line's top
    float width(const std::string& utf8) const;       // pixels

    // Draws `utf8` with its line's top-left at (x, y), in the pixels of a
    // frame `frameWidth` x `frameHeight`; on whole pixels.
    void draw(gfx::Device& device, const std::string& utf8, float x, float y, const float colour[4], float frameWidth,
              float frameHeight) const;

    // The font has a glyph for `codepoint` (in the ranges baked).
    static bool covers(char32_t codepoint);
    // The codepoints of a UTF-8 string (a bad byte reads as U+FFFD).
    static std::vector<char32_t> codepoints(const std::string& utf8);
    // The font file's bytes (for the game's fonts to borrow letters from:
    // scene::UiScreen::setTextLetters).
    static std::vector<uint8_t> fileBytes();

private:
    // A glyph in the atlas: its box there (pixels), where it sits from the
    // pen (pixels, y down from the baseline) and how far the pen moves.
    struct Glyph {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        float advance = 0;
    };
    const Glyph* glyph(char32_t codepoint) const;

    gfx::Device& device_;
    gfx::TextureId atlas_ = 0;
    gfx::MeshId quad_ = 0;
    int atlasSize_ = 0;
    float lineHeight_ = 0, ascent_ = 0;
    std::vector<std::pair<char32_t, std::vector<Glyph>>> ranges_;  // each range's first codepoint, its glyphs
};

} // namespace play
