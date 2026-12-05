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

#include <vector>

namespace play {

class Exposure {
public:
    // `late`: the measurement read is the one drawn that many measurements
    // before (0: this one). Reading back what the GPU is still drawing
    // waits for all its work (the Vita: play::TargetLimits); an older one
    // is done.
    explicit Exposure(gfx::Device& device, int late = 0);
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
    std::vector<gfx::TextureId> targets_;  // 128 x 64 each, drawn in turn
    size_t next_ = 0;                      // the one drawn next
    size_t drawn_ = 0;                     // how many have been drawn (up to all)
    gfx::MeshId quad_ = 0;
    float gain_ = 1.0f, velocity_ = 0.0f;
    float pending_ = 0.0f;  // seconds not yet stepped
    uint32_t logged_ = 0;   // measurements, for the diagnostics' occasional line
};

} // namespace play
