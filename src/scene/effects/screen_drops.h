#pragma once

// BASE_TYPE SMEAR: rain drops on the screen in
// wet races (`rainblob1`). NUM_POINTS drops live in screen pixels (y down):
// each slides down by GRAVITY, out from a point below the screen's centre
// while the camera moves forward, wobbles, is pushed by the camera's
// sideways and vertical acceleration, ages (faster at speed) and fades;
// a dead or off-screen drop comes back at a random place while the
// intensity allows. Each leaves a tapering trail through its last stamped
// points. Drawn over the finished scene with the `rainsmear` texture,
// plainly alpha-blended. Docs: docs/formats/effects.md, `rainblob1`.

#include "scene/effects/particle_effect.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace scene {

class ScreenDrops : public ParticleEffect {
public:
    ScreenDrops(const assets::EffectDef& def, EffectContext& context);
    ~ScreenDrops() override;

    // The camera's intensity: 0.2 x the
    // rain, more behind a car throwing spray. The class ignores the amount.
    void setIntensity(float intensity) { intensity_ = intensity; }

    // Moves the drops with the frame's camera, then draws them
    // over the frame: the trails, then the drops.
    void draw(gfx::Device& device, const EffectFrame& frame) override;

private:
    struct Drop {
        float life = 0;  // 0..1; 1 and over: dead
        float size = 0;  // px, the quad's half-width
        float x = 0, y = 0;
        float lastX = 0, lastY = 0;  // the last stamped trail point
        uint8_t alpha = 0;
        int tail = 0, head = 0, count = 0;            // the trail ring
        std::array<std::array<float, 4>, 6> trail{};  // (left x, y, right x, y)
    };

    void update(const EffectFrame& frame);
    float random01();

    gfx::Device& device_;
    gfx::TextureId texture_ = 0;
    gfx::Sampler sampler_;
    gfx::MeshId mesh_ = 0;
    std::vector<Drop> drops_;
    float intensity_ = 1.0f;            // as constructed
    core::Vec3 previous_;               // the camera's last position (Reset: 0)
    float lastRight_ = 0, lastUp_ = 0;  // its last move along its right and up axes
    std::minstd_rand random_{1};
};

} // namespace scene
