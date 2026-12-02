#pragma once

// A 5x7 pixel font of Engstrom's own (printable ASCII), drawn as
// screen-space quads: the viewer's HUD and messages, and what is drawn
// before the game's files are found (play::ErrorScreen).

#include "gfx/device.h"

#include <string>

namespace play {

class PixelFont {
public:
    explicit PixelFont(gfx::Device& device);
    ~PixelFont();
    PixelFont(const PixelFont&) = delete;
    PixelFont& operator=(const PixelFont&) = delete;

    // Draws `text` with its top-left corner at (x, y) in HUD units: the frame
    // is 720 units high and frameAspect() x 720 wide, (0, 0) at the top left.
    // `size` is the height of a capital in units (7 = one unit per pixel).
    // `letters`: as written, or lower case printed as upper case (the
    // viewer's HUD); characters the font lacks print as blanks.
    enum class Case { Upper, AsWritten };
    void draw(gfx::Device& device, const std::string& text, float x, float y, float size, const float colour[4],
              Case letters = Case::Upper) const;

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

} // namespace play
