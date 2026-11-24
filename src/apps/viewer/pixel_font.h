#pragma once

// A 5x7 pixel font for the viewer's HUD and messages: upper-case letters,
// digits and a little punctuation, drawn as screen-space quads. A stand-in
// until the game's own fonts (ui.dat fonts\*.d8f) are decoded.

#include "gfx/device.h"

#include <string>

namespace viewer {

class PixelFont {
public:
    explicit PixelFont(gfx::Device& device);
    ~PixelFont();
    PixelFont(const PixelFont&) = delete;
    PixelFont& operator=(const PixelFont&) = delete;

    // Draws `text` with its top-left corner at (x, y) in HUD units: the frame
    // is 720 units high and frameAspect() x 720 wide, (0, 0) at the top left.
    // `size` is the height of a capital in units (7 = one unit per pixel).
    // Lower case prints as upper case; characters the font lacks as blanks.
    void draw(gfx::Device& device, const std::string& text, float x, float y, float size, const float colour[4]) const;

    // A filled rectangle in the same units (backdrops).
    void rect(gfx::Device& device, float x, float y, float width, float height, const float colour[4]) const;

    // The width `text` takes at `size`.
    static float width(const std::string& text, float size);

private:
    void quad(gfx::Device& device, float x, float y, float w, float h, gfx::TextureId texture, const float uvScale[2],
              const float uvOffset[2], const float colour[4]) const;

    gfx::TextureId atlas_ = 0;
    gfx::MeshId quad_ = 0;
    gfx::Device& device_;
};

} // namespace viewer
