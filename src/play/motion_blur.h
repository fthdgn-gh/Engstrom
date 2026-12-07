#pragma once

// The game's motion blur (the MOBLUR option; docs/formats/effects.md, "Motion blur"): the
// frame's scene renders into a texture, the previous frame's final image is
// blended over it, magnified 1.52% about the centre, by an alpha that runs
// from the centre over the edge midpoints to the corners (an 8-triangle
// fan), and the result is both shown and kept for the next frame. So moving
// things leave fading trails that drift outwards. The amounts come from the
// chase camera (game::ChaseCamera::blurEdge, blurCentre).
// The camera cuts' transition takes the previous image too: drawn over the
// shown frame by an alpha of its own (present()).
// Docs: docs/formats/effects.md, "Motion blur"; docs/formats/cameras.md,
// "Cut transition".

#include "gfx/device.h"

#include <cstdint>

namespace play {

class MotionBlur {
public:
    MotionBlur(gfx::Device& device, uint32_t width, uint32_t height);
    ~MotionBlur();
    MotionBlur(const MotionBlur&) = delete;
    MotionBlur& operator=(const MotionBlur&) = delete;

    // Where this frame's scene goes (FrameParams::target.texture), or 0 for
    // the window: blur off (no amounts), or the frame not blurred.
    // `seconds` is this frame's length (the blur is set per game frame).
    // `always`: into the texture even when not blurred (the exposure shows
    // the frame from there).
    gfx::TextureId begin(float edge, float centre, float seconds, bool always = false);
    // The texture holding this frame's image (after blend()); 0 when the
    // frame went to the window.
    gfx::TextureId image() const { return active_ ? targets_[current_] : 0; }
    // The previous frame's image (as this frame's begin() found it), or 0
    // when there is none (the frame before was not kept).
    gfx::TextureId previous() const { return active_ && havePrevious_ ? targets_[1 - current_] : 0; }
    // Inside the scene's frame, after the scene: the previous image over it.
    void blend();
    // In the window's frame, first: the blurred image, full screen, times
    // `gain` (the exposure); with `cut` (a camera cut's transition progress,
    // above 0) the previous image over it. Then this one becomes the
    // previous image.
    void present(float gain = 1.0f, float cut = -1.0f);

private:
    gfx::Device& device_;
    uint32_t width_, height_;
    gfx::TextureId targets_[2] = {0, 0};
    int current_ = 0;  // the texture this frame renders into
    bool havePrevious_ = false;
    bool active_ = false;    // this frame is drawn into a texture
    bool blurring_ = false;  // ... and blurred
    float edge_ = 0, centre_ = 0;
    float gameFrames_ = 1;  // this frame as a share of the game's 1/60 s
    gfx::MeshId fan_ = 0, quad_ = 0, cutFan_ = 0;
};

} // namespace play
