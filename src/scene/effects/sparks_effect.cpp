#include "scene/effects/sparks_effect.h"

#include "core/fast_rand.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace scene {

namespace {

constexpr float kBurstHold = 500.0f;       // x AGE_RANGE: seconds a burst lasts after a positive amount
constexpr float kKick = -0.5f;             // x amount: against the emitter's motion
constexpr float kEpsilon = 1.1920929e-7f;  // normalising
constexpr float kMaxFrame = 0.04f;         // the effects' frame time cap

uint8_t colourByte(float v) {
    return uint8_t(std::clamp(std::lround(v), 0L, 255L));
}

} // namespace

SparksEffect::SparksEffect(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def),
      material_(context.materials.get(def.material)),
      batch_(context.device),
      colourStart_(def.colourStart),
      colourEnd_(def.colourEnd),
      burstEnd_(kBurstHold * def.ageRange) {
    // The draws in the game's order: speed, z, y, x, size, gravity.
    core::FastRand random(0);
    random_.resize(size_t(std::max(0, def.points)));
    for (auto& r : random_) {
        for (float& v : r) v = random.next();
    }
}

void SparksEffect::setAmount(float amount) {
    ParticleEffect::setAmount(amount);
    const float speed = std::sqrt(core::dot(velocity_, velocity_));
    kick_ = velocity_ * (kKick * amount_ / (speed + kEpsilon));
    if (amount > 0.0f) burstEnd_ = burstTime_ + kBurstHold * def_.ageRange;
}

void SparksEffect::setColours(const std::array<float, 4>& start, const std::array<float, 4>& end) {
    colourStart_ = start;
    colourEnd_ = end;
}

void SparksEffect::draw(gfx::Device& device, const EffectFrame& frame) {
    // The burst: it starts above TRIGGER_LEVEL (its first frame keeps
    // the clock), runs on whatever the amount, and ends 500 x AGE_RANGE after
    // the last positive amount.
    if (!active_) {
        if (amount_ <= def_.triggerLevel) return;
        active_ = true;
    } else {
        burstTime_ += std::min(frame.seconds, kMaxFrame);
        if (burstTime_ > burstEnd_) {
            burstTime_ = 0;
            burstEnd_ = kBurstHold * def_.ageRange;
            active_ = false;
            setAmount(0.0f);
            return;
        }
    }

    // Each particle on its path, as a streak from phase f to f + GROWTH_RATE,
    // its width across the view (camera forward x the streak).
    const core::Vec3 p = position_;
    const core::Vec3 d = {def_.emitDirection[0], def_.emitDirection[1], def_.emitDirection[2]};
    const float a = amount_;
    batch_.begin();
    for (const auto& r : random_) {
        const float s = (r[0] + 1.0f) * def_.emitSpeed;
        const double period = double(s) * double(def_.ageRange);
        double whole;
        const float f = period > 0.0 ? float(std::modf(double(burstTime_) / period, &whole)) : 0.0f;
        uint8_t colour[4];
        // RGBA here; the game's bytes are ARGB of the same values.
        for (int c = 0; c < 4; ++c) {
            colour[c] = colourByte(colourStart_[size_t(c)] * (1.0f - f) + colourEnd_[size_t(c)] * f);
        }
        const core::Vec3 v = core::Vec3{2.0f * (r[3] - 0.5f) * d.x, r[2] * d.y, 2.0f * (r[1] - 0.5f) * d.z} * a + kick_;
        const float halfWidth = (r[4] + 1.0f) * a * def_.startSize;
        const float f2 = f + def_.growthRate;
        const float g = (r[5] + 0.25f) * def_.gravity;
        const core::Vec3 x1 = p + v * (s * f) + core::Vec3{0, g * f * f, 0};
        const core::Vec3 x2 = p + v * (s * f2) + core::Vec3{0, g * f2 * f2, 0};
        const core::Vec3 along = x2 - x1;
        const core::Vec3 n = along * (1.0f / (std::sqrt(core::dot(along, along)) + kEpsilon));
        const core::Vec3 w = core::cross(frame.forward, n) * halfWidth;
        batch_.add(x1 - along + w, x1 + along + w, x2 - along - w, x2 + along - w, colour);
        batch_.setLastUvs(0, 0, 1, 0, 0, 1, 1, 1);
    }
    batch_.draw(device, material_);
}

} // namespace scene
