#pragma once

// LEAVES (BASE_TYPE 3): a patch of leaves or litter around a point
// (docs/formats/effects.md, "Leaves and litter"). NUM_POINTS pieces start lying on the ground in a
// square of side R/2 about the point (R = (1 + 0.4 x detail) x
// RANDOM_DRIFT); now and then (EMIT_INTERVAL a frame) or when one strays R
// from it, a piece goes back up into the sky R/2 above and flutters down,
// tumbling with the global clock, pushed by the wind and the cars' wake
// while in the air; on the ground it lies still. Squares of side sqrt(2) x
// size, size START_SIZE + rand x GROWTH_RATE, lit by the track's light map
// where each last found the ground (lying: half), drawn within 122.5 m
// (LOD_OFF_MUL 25). The game draws only half of
// them (a bug: N triangles for N quads); the port draws them all.
// Docs: docs/formats/effects.md, "Leaves and litter".

#include "scene/effects/particle_effect.h"
#include "scene/effects/quad_batch.h"

#include <functional>
#include <random>
#include <vector>

namespace scene {

class LeavesEffect : public ParticleEffect {
public:
    LeavesEffect(const assets::EffectDef& def, EffectContext& context);
    void draw(gfx::Device& device, const EffectFrame& frame) override;

    // Places every piece around the emitter; after
    // setEmitter.
    void placeAll();

private:
    struct Piece {
        core::Vec3 position, velocity;
        float ground = 0;   // its ground height + 2
        core::Vec3 probed;  // where the ground was last found
        float light = 1;    // the light map there
        float size = 0;
        bool alive = false;
        core::Vec3 drift;  // its own drift direction x 0.05 x RANDOM_DRIFT
    };
    void place(Piece& p, float height);
    bool probe(Piece& p);
    void step(float dt, const EffectFrame& frame);

    float radius_;  // R
    std::function<bool(float, float, float, float&)> ground_;
    const assets::ByteMap* lightMap_;  // null: the light is 1
    std::vector<Piece> pieces_;
    float stepTime_ = 0;  // the fixed-step clock
    gfx::DrawCall material_;
    QuadBatch batch_;
    std::minstd_rand random_{5};
};

} // namespace scene
