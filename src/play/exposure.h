#pragma once

// The game's exposure (docs/formats/effects.md, "Exposure"): the race frame
// is shown times a gain E that follows the frame's brightness. Each game
// frame the middle 60 % of the image (u and v 0.2 to 0.8) is measured at
// 128 x 64 by its luminance (0.30 R + 0.59 G + 0.11 B, a byte): from its
// histogram the 98th percentile L98 and the mean Lmean; then
//   err = 0.8 - (0.7 L98 + 0.3 Lmean) E,  v = 0.5 err + 0.5 v (within
//   +-0.02),  E += v (within 0.8..2),
// so E settles where the exposed bright end sits at 0.8, at most 0.02 a
// frame. Whether the game runs it in a race is open (its glow flag), so the
// port has it behind a switch.

#include "gfx/device.h"

namespace play {

class Exposure {
public:
    explicit Exposure(gfx::Device& device);
    ~Exposure();
    Exposure(const Exposure&) = delete;
    Exposure& operator=(const Exposure&) = delete;

    // Outside a frame, after the scene is drawn into `scene` (a render
    // texture): measures it, and moves E once per 1/60 s of `seconds`.
    void measure(gfx::TextureId scene, float seconds);
    float gain() const { return gain_; }
    void reset() { gain_ = 1.0f, velocity_ = 0.0f; }

    // The rule's step on a measurement (L98 and Lmean, 0..1): exposed for
    // tests.
    static void step(float l98, float mean, float& gain, float& velocity);

private:
    gfx::Device& device_;
    gfx::TextureId target_ = 0;  // 128 x 64
    gfx::MeshId quad_ = 0;
    float gain_ = 1.0f, velocity_ = 0.0f;
    float pending_ = 0.0f;  // seconds not yet stepped
};

} // namespace play
