#include "game/audio/engine_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace game {

namespace {

constexpr float kPitchUnit = 48000.0f;                      // : the sample as recorded
constexpr float kThrottleScale = 10000;                     // throttle onto the gain curves' x
constexpr float kThrottleFloor = 0.4f;
constexpr float kThrottleRise = 4.0f;                       // , per second
constexpr float kThrottleFall = 130.0f;                     //  (clamped: instant)
constexpr float kClutchTerm = 0.25f;
constexpr float kMasterPlayer = 1.0f, kMasterOther = 1.5f;
constexpr float kNitroRpm = 20.0f;
constexpr float kRedlineMargin = 500.0f;                    // the pitch's ceiling over the torque curve's top
constexpr float kDipDelay = 0.15f;
constexpr float kDipFall = 8000.0f, kDipRecover = 1000.0f;  // rpm per second
constexpr float kDipDivisor = -200.0f;
constexpr float kBlipMax = 1.25f, kBlipDecay = 0.5f, kBlipStep = 0.5f;
constexpr float kAsrGap = 0.5f, kAsrRate = 2.0f;

} // namespace

EngineSound::EngineSound(const assets::EngineSoundTables& tables, const physics::Vehicle& car, bool player,
                         uint32_t seed)
    : tables_(tables),
      player_(player),
      master_(player ? kMasterPlayer : kMasterOther),
      idleRpm_(car.curveBottomRpm()),
      topRpm_(car.curveTopRpm() + kRedlineMargin),
      dipScale_((car.powerRangeMax() - car.powerRangeMin()) / kDipDivisor),
      forwardGears_(car.forwardGearCount()),
      random_(seed ? seed : 1) {
    onVolume_.assign(size_t(std::max(tables_.bands, 1)), 0.0f);
    offVolume_ = onVolume_;
    pitch_.assign(onVolume_.size(), int(kPitchUnit));
}

float EngineSound::random01() {
    return float(random_() - random_.min()) / float(random_.max() - random_.min());
}

void EngineSound::upshift(int gear) {
    //  (the transmission and turbo parts are elsewhere).
    if (gear > 2) downshifted_ = false;
}

void EngineSound::downshift() {
    // : arms the blip (the engine flaring off the throttle).
    downshifted_ = true;
    blipArmed_ = true;
    blipRpm_ = 0;
}

void EngineSound::update(const physics::Vehicle& car, float dt, bool preStart) {
    // Gear changes (compares the gear every frame).
    const int gear = car.gear();
    if (gear_ >= 0 && gear > gear_) upshift(gear);
    if (gear_ >= 0 && gear < gear_) downshift();
    gear_ = gear;

    wasPullingAway_ = pullingAway_;
    pullingAway_ = car.clutchInUse() && !car.clutchLocked();
    const float rpm = car.rpm();
    const float pedal = car.throttle();

    // The downshift blip: while the throttle is off and the revs climb,
    // the sound throttle flares (up to kBlipMax), then decays.
    if (pedal != 0.0f) {
        blipArmed_ = false;
    } else if (blipArmed_) {
        if (blipRpm_ == 0.0f) blipRpm_ = rpm;
        if (rpm >= blipRpm_) {
            blip_ = std::min(blip_ + float(gear) * kBlipStep, kBlipMax);
            blipRpm_ = rpm;
        } else {
            blipArmed_ = false;
            blip_ = kBlipMax;
        }
    } else if (blip_ > 0.0f) {
        blip_ = std::max(blip_ - kBlipDecay * dt, 0.0f);
    }

    // The sound's throttle: the pedal, eased while ASR cuts it.
    if (car.asrActive()) {
        if (std::fabs(pedal - throttle_) > kAsrGap) throttle_ += (pedal - throttle_) * kAsrRate * dt;
    } else {
        throttle_ = pedal;
    }
    throttle_ = std::clamp(throttle_ + blip_, 0.0f, 1.0f);

    gains(car, dt, preStart);
    volumes();
    pitches(car, dt);
}

void EngineSound::gains(const physics::Vehicle& car, float dt, bool preStart) {
    // : the on/off blend follows a throttle that never drops
    // below kThrottleFloor, rises with a lag and falls at once.
    float target = throttle_;
    if (preStart && pullingAway_ && !downshifted_) target = car.clutchEngage() * kClutchTerm + kClutchTerm * target;
    target = std::clamp(target, kThrottleFloor, 1.0f);
    smoothed_ += (target - smoothed_) * dt * (target > smoothed_ ? kThrottleRise : kThrottleFall);
    smoothed_ = std::clamp(smoothed_, kThrottleFloor, target);
    const float u = smoothed_ * kThrottleScale;
    const auto& block2 = tables_.vol[2];
    offGain_ = block2.size() > 0 ? block2[0].at(u) : 0.0f;
    onGain_ = block2.size() > 1 ? block2[1].at(u) : 1.0f;
    // Other cars switch outright.
    if (!player_) {
        if (offGain_ > 0.5f) {
            onGain_ = 0;
        } else {
            offGain_ = 0;
        }
    }
}

void EngineSound::volumes() {
    // : two neighbouring bands sound at once, weighted by their
    // curves at last frame's rpm; above every band, the top one at its
    // plateau.: the volumes.
    const int n = tables_.bands;
    const auto& rev = tables_.rev[0];
    const auto& vol = tables_.vol[0];
    std::vector<float> w(size_t(std::max(n, 1)), 0.0f);
    bool found = false;
    for (int i = 0; i + 1 < n; ++i) {
        if (rpm_ < rev[size_t(i)].high) {
            w[size_t(i)] = vol[size_t(i)].at(rpm_);
            w[size_t(i) + 1] = vol[size_t(i) + 1].at(rpm_);
            found = true;
            break;
        }
    }
    if (!found && n > 0) w[size_t(n) - 1] = vol[size_t(n) - 1].value[1];
    idleVolume_ = w[0] * master_;
    for (int i = 1; i < n; ++i) {
        onVolume_[size_t(i)] = w[size_t(i)] * master_ * onGain_;
        offVolume_[size_t(i)] = w[size_t(i)] * master_ * offGain_;
    }
}

void EngineSound::pitches(const physics::Vehicle& car, float dt) {
    // : the rpm (with nitro's few extra) onto each band's
    // recorded rpm, with a dip and a bounce as the clutch bites after a
    // change.
    previousRpm_ = rpm_;
    rpm_ = car.rpm() + (car.nitroOn() ? kNitroRpm : 0.0f);
    if (wasPullingAway_ && !pullingAway_ && !downshifted_) {
        dipFalling_ = true;
        dipRising_ = false;
        dipBounces_ = gear_ < forwardGears_ - 1 ? 1 : 0;
        dipDelay_ = kDipDelay;
        dip_ = 0;
        dipDepth_ = (random01() + 1.5f) * dipScale_;
    }
    if (dipFalling_) {
        dipDelay_ -= dt;
        if (dipDelay_ < 0.0f) {
            if (dip_ <= dipDepth_) {
                dipFalling_ = false;
                dipRising_ = true;
            } else {
                dip_ -= kDipFall * dt;
            }
        }
    }
    if (dipRising_) {
        if (dip_ < 0.0f) {
            dip_ += kDipRecover * dt;
        } else {
            dip_ = 0;
            dipRising_ = false;
            if (dipBounces_ > 0) {
                --dipBounces_;
                dipFalling_ = true;
                dipDepth_ = (random01() * 0.5f + 0.5f) * dipScale_;
            }
        }
    }
    const float r = std::clamp(rpm_ + dip_, idleRpm_, std::max(topRpm_, idleRpm_));
    for (int i = 0; i < tables_.bands; ++i) {
        const float recorded = tables_.rev[0][size_t(i)].recordedRpm;
        pitch_[size_t(i)] = recorded > 0.0f ? int(r * kPitchUnit / recorded) : int(kPitchUnit);
    }
}

} // namespace game
