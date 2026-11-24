#pragma once

// The game's motion blur (the MOBLUR option; docs/formats/effects.md, "Motion blur"): the
// frame's scene renders into a texture, the previous frame's final image is
// blended over it, magnified 1.52% about the centre, by an alpha that runs
// from the centre over the edge midpoints to the corners (an 8-triangle
// fan), and the result is both shown and kept for the next frame. So moving
// things leave fading trails that drift outwards. The amounts come from the
// chase camera (game::ChaseCamera::blurEdge, blurCentre).
// Docs: docs/formats/effects.md, "Motion blur".

#include "gfx/device.h"

#include <cstdint>

namespace viewer {

class MotionBlur {
public:
    MotionBlur(gfx::Device& device, uint32_t width, uint32_t height);
    ~MotionBlur();
    MotionBlur(const MotionBlur&) = delete;
    MotionBlur& operator=(const MotionBlur&) = delete;

    // Where this frame's scene goes (FrameParams::target.texture), or 0 for
    // the window: blur off (no amounts), or the frame not blurred.
    // `seconds` is this frame's length (the blur is set per game frame).
    gfx::TextureId begin(float edge, float centre, float seconds);
    // Inside the scene's frame, after the scene: the previous image over it.
    void blend();
    // In the window's frame, first: the blurred image, full screen. Then
    // it becomes the previous image.
    void present();

private:
    gfx::Device& device_;
    uint32_t width_, height_;
    gfx::TextureId targets_[2] = {0, 0};
    int current_ = 0;  // the texture this frame renders into
    bool havePrevious_ = false;
    bool active_ = false;  // this frame is blurred
    float edge_ = 0, centre_ = 0;
    float gameFrames_ = 1;  // this frame as a share of the game's 1/60 s
    gfx::MeshId fan_ = 0, quad_ = 0;
};

} // namespace viewer
