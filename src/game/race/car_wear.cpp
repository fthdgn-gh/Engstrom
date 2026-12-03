#include "game/race/car_wear.h"

#include <algorithm>

namespace game {

namespace {

// docs/formats/car-dynamics.md, "Wear".
constexpr float kTyreRate = 0.0004f;  // a second, per wheel wearing
constexpr float kBrakeRate = 0.01f;   // a second of brake pedal
constexpr float kTyreGate = 0.05f;    // the wheel effects' amount a wheel wears past
constexpr float kGripLoss = 0.1f;     // of the lateral grip, fully worn

} // namespace

CarWear::Bases CarWear::bases(const assets::CarDynamics& stock, const assets::CarDynamics& fitted) {
    Bases b;
    for (const assets::DynamicsContact& c : stock.contacts) {
        if (c.kind == assets::DynamicsContact::Kind::Tyre) b.tyreGrip = c.lateralMu;
    }
    if (!fitted.wheels.empty()) b.brakes = fitted.wheels.back().brakeMu;
    return b;
}

void CarWear::step(physics::Vehicle& car, const CarEffects& effects, float crash, float seconds, bool showOff,
                   bool brakesWear) {
    if (brakesWear && car.brakePedal() != 0.0f) {
        brakes_ = std::clamp(brakes_ + seconds * kBrakeRate, 0.0f, 1.0f);
        car.setBrakeMu(bases_.brakes / (brakes_ + 1.0f));
    }
    const float factor = CarEffects::wheelFactor(showOff);
    for (const CarEffects::Wheel& w : effects.wheels()) {
        if (!w.contact || (crash + w.slide + w.spin) * factor <= kTyreGate) continue;
        tyres_ = std::clamp(tyres_ + seconds * kTyreRate, 0.0f, 1.0f);
        car.setTyreLateralMu((1.0f - kGripLoss * tyres_) * bases_.tyreGrip);
    }
}

} // namespace game
