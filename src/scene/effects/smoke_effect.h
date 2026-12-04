#pragma once

// SMOKE (also WHEELSPIN; BASE_TYPE 0 and 2): a ring of NUM_POINTS sprites
// (docs/formats/effects.md, "Smoke (BASE_TYPE SMOKE, WHEELSPIN)").
// Particles are born at the emitter with no velocity of their own and each
// frame move with the wind, a constant drop (GRAVITY), a fading share of the
// emitter's velocity (FOLLOW_FRAC/FOLLOW_FADE), a new random kick
// (RANDOM_DRIFT) and buoyancy (INITIAL_TEMP, cooling by COOLING_RATE); they
// grow linearly (START_SIZE, GROWTH_RATE) and fade out linearly over their
// lifetime, as camera-facing quads that all roll together at 0.3 rad/s.
// Used by skid smoke, drain steam, chimney smoke and the wet-road spray.
// Docs: docs/formats/effects.md, "Smoke".

#include "core/crt_random.h"
#include "scene/effects/particle_effect.h"
#include "scene/effects/quad_batch.h"

#include <vector>

namespace scene {

class SmokeEffect : public ParticleEffect {
public:
    SmokeEffect(const assets::EffectDef& def, EffectContext& context);
    void draw(gfx::Device& device, const EffectFrame& frame) override;

private:
    struct Particle {
        core::Vec3 position;
        float age = -1;  // < 0: free
        float amount = 0;
        bool lit = true;  // colour set A (the emitter's ground sample > 0.5)
    };
    void emit(float seconds);

    int points_;
    float growthRate_;
    float lifetime_;
    std::vector<Particle> particles_;
    size_t next_ = 0;        // the next ring slot
    float accumulator_ = 0;  // emission
    gfx::DrawCall material_;
    QuadBatch batch_;
    core::CrtRandom random_{3};
    Wind wind_;  // this frame's, for every particle
};

} // namespace scene
