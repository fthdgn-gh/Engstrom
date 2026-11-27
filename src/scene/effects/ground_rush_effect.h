#pragma once

// GROUNDRUSH (BASE_TYPE 7): litter and scrub by the track's edges, made by
// the camera in dry races (ground_rush_street, slot 0; ground_rush_scrub,
// slot 1). The PC game builds the effect but its per-frame step is a stub,
// so nothing shows; the Xbox game draws it, and the
// port follows that behind an option (EffectContext::xboxEffects).
//
// NUM_POINTS cards stay put on the ground. A card more than sqrt(2) x
// RANDOM_DRIFT from the camera (or all of them, after a jump of over 10 m)
// is placed again: from 0.707 x RANDOM_DRIFT ahead along the camera's
// motion, a line as long goes off to a random side; where it meets a wall
// the card lands, pulled back toward the road by FOLLOW_FADE x u^3 of the
// line and shrunk by as much. No wall, the wrong surface (litter on tarmac,
// scrub on sand and grass) or a jump leaves it at size 0 until next time.
// Each card is two triangles folded along a vertical edge at a random yaw,
// |BOUNCINESS| x size tall (negative: the cell drawn upside down), lit by
// the track's light map (at night, plainly). Docs: docs/formats/effects.md,
// "Ground rush".

#include "scene/effects/particle_effect.h"
#include "scene/effects/quad_batch.h"

#include <cstdint>
#include <random>
#include <vector>

namespace scene {

class GroundRushEffect : public ParticleEffect {
public:
    GroundRushEffect(const assets::EffectDef& def, EffectContext& context);
    void draw(gfx::Device& device, const EffectFrame& frame) override;

    // The camera's slot for it: 0 litter (shown
    // on tarmac), 1 scrub (on sand and grass).
    void setSlot(int slot) { slot_ = slot; }

private:
    struct Card {
        core::Vec3 position;     // on the ground
        core::Vec3 axis, other;  // the two edges from it (P, V)
        float cell[4] = {};      // u0, v0, u1, v1 (fixed at construction)
        uint8_t colour[4] = {};
        bool shown = false;  // size > 0
    };
    void place(Card& card, const core::Vec3& eye, const core::Vec3& motion, bool jumped, const EffectFrame& frame);
    float unit() { return float(random_() % 32768) / 32767.0f; }  // rand() / 32767

    EffectContext::GroundSurface groundSurface_;
    EffectContext::WallBetween wall_;
    const assets::ByteMap* lightMap_;
    float radius_;          // RANDOM_DRIFT
    float height_;          // |BOUNCINESS|
    bool upsideDown_;       // BOUNCINESS < 0
    bool night_;            // the level's night flag, from the camera
    int slot_ = 0;
    core::Vec3 lastEye_;
    bool haveEye_ = false;  // the first frame counts as a jump
    std::vector<Card> cards_;
    gfx::DrawCall material_;
    QuadBatch batch_;
    std::minstd_rand random_{11};
};

} // namespace scene
