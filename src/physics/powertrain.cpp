#include "physics/powertrain.h"

#include <algorithm>
#include <cmath>

namespace physics {

namespace {

constexpr float kRpmPerRadian = 9.549296f;    // 60 / 2 pi
constexpr float kRadianPerRpm = 0.10471976f;  // TorqueCurveX is stored in rpm, used in rad/s
constexpr float kTorqueScale = 2.8f;          // the curve's factor x MaxTorque x this
constexpr float kEngineBraking = 2.0f;        // x MaxTorque at the limit, off the throttle
constexpr float kLockedAt = 0.99f;            // clutch engagement that locks it
constexpr float kSlipBand = 10.0f;            // rad/s of speed difference below which the clutch eases
constexpr float kReverseClutch = 500.0f;      // N m the clutch passes in reverse
constexpr float kClutchPerRatio = 160.0f;     // N m per unit of gear ratio, forwards

float sign(float v) {
    return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f);
}

} // namespace

Engine::Engine(const assets::CarDynamics& car) {
    for (float rpm : car.torqueCurveRpm) curveSpeed_.push_back(rpm * kRadianPerRpm);
    curveFactor_ = car.torqueCurveFactor;
    curveFactor_.resize(curveSpeed_.size(), 0.0f);
    maxTorque_ = car.maxTorque;
    inertia_ = car.engineInertia;
    powerRangeMin_ = car.powerRangeMin;
    powerRangeMax_ = car.powerRangeMax;
}

float Engine::spool(float rpm, float turbo) const {
    // Over the first tenth of the power band it ramps up (scaled by rpm /
    // PowerRangeMax), then follows rpm / PowerRangeMax to full boost.
    if (turbo == 1.0f) return 0.0f;
    const float lo = powerRangeMin_, hi = powerRangeMax_;
    const float mid = lo + 0.1f * (hi - lo);
    const auto ramp = [](float from, float x, float to) {
        return to > from ? std::clamp((x - from) / (to - from), 0.0f, 1.0f) : 0.0f;
    };
    const float full = ramp(0.0f, rpm, hi);
    return rpm < mid ? full * ramp(lo, rpm, mid) : full;
}

float Engine::curveFactor(float speed, bool nitro) const {
    const size_t n = curveSpeed_.size();
    if (n == 0) return 0.0f;
    // Nitro moves the curve's last point out to the raised limit, so its
    // last stretch is longer (docs/formats/car-dynamics.md, "Engine").
    const auto x = [&](size_t i) { return i + 1 == n ? limit(nitro) : curveSpeed_[i]; };
    speed = std::clamp(speed, x(0), x(n - 1));
    for (size_t i = 0; i + 1 < n; ++i) {
        if (speed <= x(i + 1)) {
            const float span = x(i + 1) - x(i);
            const float t = span != 0 ? (speed - x(i)) / span : 0.0f;
            return curveFactor_[i] + (curveFactor_[i + 1] - curveFactor_[i]) * t;
        }
    }
    return curveFactor_[n - 1];
}

float Engine::torque(float speed, const Demand& d) const {
    float torque = 0.0f;
    if (d.combustion) {
        float burn = curveFactor(speed, d.nitro) * maxTorque_ * d.throttle * kTorqueScale;
        burn *= (d.turbo - 1.0f) * spool(speed * kRpmPerRadian, d.turbo) + 1.0f;
        if (d.nitro && d.nitroLeft) burn *= d.nitroFactor;
        torque += burn;
    }
    if (hasCurve()) torque -= speed / limit(d.nitro) * (1.0f - d.throttle) * maxTorque_ * kEngineBraking;
    return torque;
}

void Clutch::update(bool throttle, bool idling, float rate, float seconds) {
    if (throttle) {
        if (state_ == State::Open) {
            state_ = State::Slipping;
            engagement_ = 0.0f;
        }
    } else if (idling) {
        open();
    }
    if (state_ != State::Slipping) return;
    engagement_ = std::clamp(engagement_ + std::max(seconds, 0.0f) * rate, 0.0f, 1.0f);
    if (engagement_ > kLockedAt) state_ = State::Locked;
}

Gearbox::Gearbox(const assets::CarDynamics& car)
    : forwardRatios_(car.forwardGearRatios), reverseRatio_(car.reverseGearRatio * 0.6f) {}  // stored x 0.6

bool Gearbox::select(int gear) {
    // The game's gear change stops at the 6th forward gear (index 7);
    // J1CustomCars drives up to 8 (no shipped car has more than 6).
    gear = std::clamp(gear, 0, std::min(9, count() - 1));
    if (gear == gear_) return false;
    previous_ = gear_;
    gear_ = gear;
    ratio_ = gear == 0 ? reverseRatio_ : (gear == 1 ? 0.0f : forwardRatios_[size_t(gear - 2)]);
    inverseRatio_ = ratio_ != 0 ? 1.0f / ratio_ : 0.0f;
    return true;
}

void Coupling::transmit(const Clutch& clutch, const Gearbox& box, const std::vector<DrivenWheel>& wheels,
                        float engineSpeed, const float* wheelSpeed, float& engineTorque, float* wheelTorque) {
    if (!box.inGear()) return;
    if (clutch.locked()) {
        for (size_t i = 0; i < wheels.size(); ++i) {
            if (wheels[i].driven) engineTorque += wheels[i].inverseFinalDrive * wheelTorque[i] * box.inverseRatio();
        }
    } else if (clutch.slipping()) {
        for (size_t i = 0; i < wheels.size(); ++i) {
            if (!wheels[i].driven) continue;
            const float difference = engineSpeed - std::fabs(box.ratio()) * wheels[i].finalDrive * wheelSpeed[i];
            float t =
                box.gear() == 0 ? sign(difference) * kReverseClutch : sign(difference) * box.ratio() * kClutchPerRatio;
            if (std::fabs(difference) < kSlipBand) t *= std::fabs(difference) * (1.0f / kSlipBand);
            engineTorque -= t;
            wheelTorque[i] += sign(box.ratio()) * t;
        }
    }
}

float Coupling::engineAcceleration(const Clutch& clutch, const Gearbox& box, const Engine& engine,
                                   const std::vector<DrivenWheel>& wheels, float engineTorque) {
    if (clutch.locked() && box.inGear()) {
        float inertia = engine.inertia();
        for (const DrivenWheel& w : wheels) {
            if (w.driven) inertia += std::fabs(box.inverseRatio()) * w.inertia * w.inverseFinalDrive;
        }
        return inertia != 0 ? engineTorque / inertia : 0.0f;
    }
    return engine.inertia() != 0 ? engineTorque / engine.inertia() : 0.0f;
}

void Coupling::lockWheels(const Clutch& clutch, const Gearbox& box, const std::vector<DrivenWheel>& wheels,
                          float engineSpeed, float* wheelSpeed) {
    if (!clutch.locked() || !box.inGear()) return;
    for (size_t i = 0; i < wheels.size(); ++i) {
        if (wheels[i].driven) wheelSpeed[i] = wheels[i].inverseFinalDrive * box.inverseRatio() * engineSpeed;
    }
}

} // namespace physics
