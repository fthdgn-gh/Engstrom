#pragma once

// Tyre and brake wear (docs/formats/car-dynamics.md, "Wear"): every car in a
// race wears its tyres while its wheels slide, spin or grind after a crash,
// and its brakes while the pedal is down; worn tyres grip less sideways,
// worn brakes brake less. Both 0..1, kept on a career car between races.
//
// The grip and the brakes are written only from the first step that wears
// them, and then from bases the car took as it was built: the tyres' from
// the last tyre contact before the parts, the brakes' from the last wheel
// after them. So the first write also sets every tyre and every wheel alike,
// and drops the tyre part's grip, as the game does.

#include "assets/car/car_dynamics.h"
#include "game/audio/car_effects.h"
#include "physics/vehicle.h"

namespace game {

class CarWear {
public:
    // What the first write starts from.
    struct Bases {
        float tyreGrip = 0;  // the last tyre contact's LateralMu, before the parts
        float brakes = 0;    // the last wheel's BrakeMu, after them
    };
    // `stock`: the car's dynamics before its parts, `fitted` after.
    static Bases bases(const assets::CarDynamics& stock, const assets::CarDynamics& fitted);

    CarWear() = default;
    CarWear(Bases bases, float tyres, float brakes) : bases_(bases), tyres_(tyres), brakes_(brakes) {}

    // One step of `seconds`, after the car's physics and its effects:
    // the brakes wear while the last step's pedal was down (unless
    // `brakesWear` is off: the test drive), then the tyres for each wheel on
    // the ground whose (crash + slide + spin) x the effects' factor passes
    // 0.05.
    void step(physics::Vehicle& car, const CarEffects& effects, float crash, float seconds, bool showOff,
              bool brakesWear);

    float tyres() const { return tyres_; }
    float brakes() const { return brakes_; }

private:
    Bases bases_;
    float tyres_ = 0, brakes_ = 0;
};

} // namespace game
