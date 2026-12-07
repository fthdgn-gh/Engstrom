#pragma once

// The player's controls to a car's, as the game shapes them: pedals squared and cubed, the stick through a response
// curve, steering slowed with speed and rate-limited, reverse on its own pedal. Formulas and sources:
// docs/formats/car-dynamics.md, "Driver input".

#include "physics/vehicle.h"

#include <algorithm>

namespace game {

class PlayerInput {
public:
    // The game's actions, as read from the devices.
    struct Raw {
        float throttle = 0, brake = 0, reverse = 0, handbrake = 0;  // 0..1
        float steering = 0;                                         // -1..1
        bool nitro = false;
        bool gearUp = false, gearDown = false;  // one frame per press
    };

    // The driver's tunable steering settings, with the game's defaults:
    // "STEERING SPEED", steering units per second towards the stick
    // (3x towards the centre; instant with USE STEERING WHEEL), and "CAR
    // SPECIFIC SENSITIVITY",
    // a factor on the car's SteeringFactor.
    static constexpr float kSteeringRate = 0.61f;
    static constexpr float kSensitivity = 0.83f;

    // The options screen's steering SENSITIVITY slider (0..1):
    // the stick is raised to the power 0.8 + 1.65 x (1 - sensitivity) before
    // anything else, so a low setting softens small movements.
    // The game's default, from its WHEEL OPTIONS screen: 5 of 10 segments.
    static constexpr float kDefaultStickSensitivity = 0.5f;

    explicit PlayerInput(float steeringFactor, float stickSensitivity = kDefaultStickSensitivity)
        : steeringFactor_(steeringFactor > 0 ? steeringFactor : 1.0f),
          stickExponent_(0.8f + 1.65f * (1.0f - std::clamp(stickSensitivity, 0.0f, 1.0f))),
          sensitivity_(std::clamp(stickSensitivity, 0.0f, 1.0f)) {}

    // Shapes `raw` for `car`; may change its gear (reverse, manual shifts).
    physics::VehicleControls update(const Raw& raw, physics::Vehicle& car, float seconds);
    void reset() { steering_ = 0.0f; }
    void setStickSensitivity(float s) {
        sensitivity_ = std::clamp(s, 0.0f, 1.0f);
        stickExponent_ = 0.8f + 1.65f * (1.0f - sensitivity_);
    }
    // The STEERING WHEEL page's rows: USE STEERING WHEEL (the stick taken
    // linearly, x (sensitivity + 1), and followed at once) and USE SPEED
    // DEPENDENT STEERING (off: no shrinking with speed).
    void setWheel(bool wheel, bool speedDependent) {
        wheel_ = wheel;
        speedDependent_ = speedDependent;
    }
    // HOLD BRAKE TO REVERSE (the port's, the CONTROLS page's; the game has
    // REVERSE alone): BRAKE held this long at a standstill puts the car in
    // reverse, and then drives it backwards until let go (THROTTLE goes
    // forward again, as with REVERSE).
    static constexpr float kBrakeReverseHold = 0.25f;  // s (the port's choice)
    void setBrakeReverses(bool on) {
        brakeReverses_ = on;
        brakeHeld_ = 0.0f;
        brakeReversing_ = false;
    }

private:
    float steeringFactor_;
    float stickExponent_;
    float sensitivity_ = kDefaultStickSensitivity;
    bool brakeReverses_ = false;
    float brakeHeld_ = 0.0f;       // s BRAKE has been held at a standstill
    bool brakeReversing_ = false;  // in reverse from BRAKE: it drives
    bool wheel_ = false, speedDependent_ = true;
    float steering_ = 0.0f;
};

} // namespace game
