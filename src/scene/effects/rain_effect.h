#pragma once

// The rain classes: BASE_TYPE RAIN and SPLASH (effectsdefs_wet.txt's rain1
// and rainsplash1). Docs: docs/formats/effects.md, "Rain".

#include "core/crt_random.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/effects/particle_effect.h"
#include "scene/effects/quad_batch.h"

#include <cstdint>
#include <vector>

namespace scene {

// RAIN (docs/formats/effects.md, "Rain (wet races)"). The game does not keep drops: every
// frame it scatters NUM_POINTS x amount streaks at random in a box
// RANDOM_DRIFT ahead of the camera (+-0.75 x RANDOM_DRIFT across, +-0.5625 x
// RANDOM_DRIFT up and down), each a quad START_SIZE tall and BOUNCINESS wide
// along the camera's right axis, its top displaced by the camera's move
// since the last frame, in the frame's colour with alpha 56.
class RainEffect : public ParticleEffect {
public:
    RainEffect(const assets::EffectDef& def, EffectContext& context);
    void draw(gfx::Device& device, const EffectFrame& frame) override;

private:
    int points_;
    float height_, width_, distance_;  // START_SIZE, BOUNCINESS, RANDOM_DRIFT (cm)
    gfx::DrawCall material_;
    QuadBatch batch_;  // this frame's drops
    core::Vec3 previousEye_;
    bool hasPrevious_ = false;
    core::CrtRandom random_{1};
};

// SPLASH (docs/formats/effects.md, "Rain (wet races)").
// NUM_POINTS splashes, the first NUM_POINTS x amount drawn, each playing the
// NUM_TEXTURES frames of a 4-wide sheet, FOLLOW_FADE frames a game frame
// (here at 60 a second); when one starts over, or the camera jumps more
// than 10 m in a frame, it moves to a random spot within +-0.75 x
// RANDOM_DRIFT of the camera (led by 0.1 x the camera's last move), dropped
// to the ground. Each is a quad START_SIZE tall and BOUNCINESS
// wide along the camera's right axis, the frame's colour, alpha 128.
class RainSplashes : public ParticleEffect {
public:
    RainSplashes(const assets::EffectDef& def, EffectContext& context);
    void draw(gfx::Device& device, const EffectFrame& frame) override;

private:
    struct Splash {
        core::Vec3 position;
        bool placed = false;  // false: the ground was not found
        float frame = 0;
    };
    void place(Splash& s, const core::Vec3& eye, const core::Vec3& moved);

    int frames_;                       // NUM_TEXTURES
    float rate_;                       // FOLLOW_FADE: frames a game frame
    float height_, width_, distance_;  // START_SIZE, BOUNCINESS, RANDOM_DRIFT (cm)
    std::function<bool(float, float, float, float&)> ground_;
    gfx::DrawCall material_;
    QuadBatch batch_;
    std::vector<Splash> splashes_;
    core::Vec3 previousEye_;
    bool hasPrevious_ = false;
    core::CrtRandom random_{2};
};

} // namespace scene
