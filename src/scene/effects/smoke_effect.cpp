#include "scene/effects/smoke_effect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr float kColourScale = 0.8f;  // applied to the colour once, the alpha twice
constexpr float kAlphaScale = 1.5f;   // vertex alpha
constexpr int kMaxSpawns = 12;        // particles a frame at most
constexpr float kFirstBack = 0.01f;   // spawn back-offset along the emitter's path, s
constexpr float kNextBack = 0.007f;   // and for each further particle
constexpr float kGrowthBias = 0.25f;
constexpr float kRollRate = 0.3f;     // the sprites' roll, rad/s

// The four corner UV sets by slot & 3: the texture upright,
// turned 90, 180 and 270 degrees. Corners: top-left, top-right, bottom-left,
// bottom-right.
constexpr float kUv[4][8] = {
    {0, 0, 1, 0, 0, 1, 1, 1}, {1, 0, 1, 1, 0, 0, 0, 1}, {1, 1, 0, 1, 1, 0, 0, 0}, {0, 1, 0, 0, 1, 1, 1, 0}};

float unit(core::CrtRandom& random) {
    return float(random.next()) * (1.0f / 32768.0f);  // [0, 1)
}

uint8_t toByte(float v) {
    return uint8_t(std::clamp(v, 0.0f, 255.0f) + 0.5f);  // rounded (lround's, without the call)
}

} // namespace

SmokeEffect::SmokeEffect(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def), material_(context.materials.get(def.material)), batch_(context.device) {
    // NUM_POINTS and GROWTH_RATE come scaled for detail (assets::EffectDefs).
    points_ = std::max(0, def.points);
    growthRate_ = def.growthRate;
    lifetime_ = def.lifetime > 0.0f ? def.lifetime : float(points_) * def.emitInterval;
    particles_.resize(size_t(points_));
}

void SmokeEffect::emit(float seconds) {
    // The game counts down a fixed 0.02 s an update while the amount is at
    // or above TRIGGER_LEVEL (so its rate follows the frame rate; it is
    // 1 / EMIT_INTERVAL a second at 50 updates a second). Here: the frame's
    // time, that rate at any frame rate.
    if (amount_ >= def_.triggerLevel) accumulator_ -= seconds;
    float back = kFirstBack;
    for (int n = kMaxSpawns; n > 0 && amount_ >= def_.triggerLevel && accumulator_ <= 0.0f; --n) {
        accumulator_ += std::max(def_.emitInterval, 1e-4f);
        Particle& p = particles_[next_];
        next_ = (next_ + 1) % particles_.size();  // a ring: the oldest goes
        p.position = position_ - velocity_ * back;
        p.age = 0;
        p.amount = amount_;
        p.lit = true;  // GUESS: the ground map that picks the set is not decoded
        back += kNextBack;
    }
}

void SmokeEffect::draw(gfx::Device& device, const EffectFrame& frame) {
    batch_.begin();
    if (particles_.empty()) return;  // sound-only effects (NUM_POINTS 0)
    const float dt = frame.seconds;
    if (dt > 0.0f) emit(dt);

    // The colour sets: 0.4 x (the effects' colour + COLOUR_START),
    // alpha 0.64 x COLOUR_START's.
    const float a0 = kColourScale * kColourScale * def_.colourStart[3];
    float lit[3], shade[3];
    for (int c = 0; c < 3; ++c) {
        lit[c] = kColourScale * 0.5f * (frame.colour[c] + def_.colourStart[size_t(c)]);
        shade[c] = kColourScale * 0.5f * (frame.shade[c] + def_.colourStart[size_t(c)]);
    }

    // The sprites' axes: the camera's, rolled about the view over time.
    const float roll = std::remainder(kRollRate * frame.time, 6.2831853f);
    const core::Vec3 right = frame.right * std::cos(roll) + frame.up * std::sin(roll);
    const core::Vec3 up = frame.up * std::cos(roll) - frame.right * std::sin(roll);

    wind_.set(velocity_, frame);
    for (size_t i = 0; i < particles_.size(); ++i) {
        Particle& p = particles_[i];
        if (p.age < 0.0f) continue;
        p.age += dt;
        if (p.age > lifetime_) {
            p.age = -1;
            continue;
        }
        // Velocities only, nothing accelerates.
        const float follow = (1.0f - std::min(p.age / lifetime_ * def_.followFade, 1.0f)) * def_.followFrac;
        const float drift = def_.randomDrift * (def_.minAmount + (1.0f - def_.minAmount) * p.amount);
        const float r1 = unit(random_), r2 = unit(random_), r3 = unit(random_);
        core::Vec3 u =
            (wind_.at(p.position) * def_.windResistance + core::Vec3{0, -def_.gravity, 0}) * (1.0f - follow) +
            velocity_ * follow + core::Vec3{r3 - 0.5f, r2, r1 - 0.5f} * drift;
        u.y += def_.initialTemp / (1.0f + def_.coolingRate * p.age);
        p.position = p.position + u * dt;

        const float size = def_.startSize + growthRate_ * p.age * std::min(p.amount + kGrowthBias, 1.0f);
        if (size == 0.0f) continue;
        const float fadeIn = def_.fadeInTime > 0.0f && p.age < def_.fadeInTime ? p.age / def_.fadeInTime : 1.0f;
        const float alpha = a0 * (1.0f - p.age / lifetime_) * fadeIn;
        const float* rgb = p.lit ? lit : shade;
        const uint8_t colour[4] = {toByte(rgb[0]), toByte(rgb[1]), toByte(rgb[2]), toByte(alpha * kAlphaScale)};

        // A quad 2 x size across, pulled `size` towards the camera.
        const core::Vec3 c = p.position - frame.forward * size;
        const core::Vec3 r = right * size, v = up * size;
        const float* uv = kUv[i & 3];
        // QuadBatch::add takes bottom-left, top-left, bottom-right, top-right
        // with (u0, v0)-(u1, v1); the rotated sets need the corners' own UVs.
        batch_.add(c - r - v, c - r + v, c + r - v, c + r + v, colour, 0, 0, 1, 1);
        batch_.setLastUvs(uv[4], uv[5], uv[0], uv[1], uv[6], uv[7], uv[2], uv[3]);
    }
    batch_.draw(device, material_);
}

} // namespace scene
