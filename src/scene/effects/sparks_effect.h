#pragma once

// BASE_TYPE SPARKS: a fountain of streaks
// that keeps no particles. Every frame each of its N particles is placed
// on a ballistic path from the emitter's current position at a phase that
// loops with the burst's clock, from the same random numbers every frame
// (the game reseeds its generator with 0), and drawn as a streak quad from
// that point to a point GROWTH_RATE further on, coloured from COLOUR_START
// to COLOUR_END by the phase. A burst starts when the amount goes above
// TRIGGER_LEVEL and lasts 500 x AGE_RANGE seconds after the last positive
// amount. Users: the cars' scrape and crash sparks, smoke and flakes, the
// nitro flames and the sand and spray off the wheels.
// Docs: docs/formats/effects.md "Sparks".

#include "scene/effects/particle_effect.h"
#include "scene/effects/quad_batch.h"

#include <array>
#include <vector>

namespace scene {

class SparksEffect : public ParticleEffect {
public:
    SparksEffect(const assets::EffectDef& def, EffectContext& context);

    // Also kicks the particles back against the
    // emitter's motion (half the amount, along its velocity's direction) and
    // holds the burst on for 500 x AGE_RANGE seconds when `amount` > 0.
    void setAmount(float amount) override;
    // Replaces COLOUR_START and COLOUR_END (the nitro takes the car's paint).
    void setColours(const std::array<float, 4>& start, const std::array<float, 4>& end);
    // A burst is running (the crash code waits for it to end).
    bool bursting() const { return active_; }

    // Starts or ends the burst, moves the particles and draws them
    // (docs/formats/effects.md, "Sparks").
    void draw(gfx::Device& device, const EffectFrame& frame) override;

private:
    gfx::DrawCall material_;
    QuadBatch batch_;
    std::array<float, 4> colourStart_, colourEnd_;
    std::vector<std::array<float, 6>> random_;  // the six draws of each particle
    core::Vec3 kick_;                           // Vb
    float burstTime_ = 0, burstEnd_ = 0;        // the burst's clock and end
    bool active_ = false;
};

} // namespace scene
