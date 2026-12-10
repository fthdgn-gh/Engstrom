#pragma once

// The player's controls to a car's, as the game shapes them: pedals squared and cubed past a dead zone, the stick
// through a response curve, steering slowed with speed and rate-limited, reverse on its own pedal. Formulas and
// sources: docs/formats/car-dynamics.md, "Driver input".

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
    static constexpr float kWheelRate = 3000.0f;  // a steering wheel's, per second

    // The options screen's steering SENSITIVITY slider (0..1), s: the stick
    // is raised to a power before anything else. A pad's is
    // (1.1 - 1.1 s) + 0.07 (0.62 at s = 0.5: small movements count more), a
    // wheel's (1.65 - 1.65 s) + 0.8 unless it is a multi-turn wheel
    // (linear). The game's default, from its WHEEL OPTIONS screen: 5 of 10
    // segments.
    static constexpr float kDefaultStickSensitivity = 0.5f;
    static float padExponent(float s) { return (1.1f - 1.1f * s) + 0.07f; }
    static float wheelExponent(float s) { return (1.65f - 1.65f * s) + 0.8f; }
    // The pedals, the reverse and the handbrake count only past this much
    // (below it they are 0).
    static constexpr float kDeadZone = 0.2f;

    explicit PlayerInput(float steeringFactor, float stickSensitivity = kDefaultStickSensitivity)
        : steeringFactor_(steeringFactor > 0 ? steeringFactor : 1.0f),
          sensitivity_(std::clamp(stickSensitivity, 0.0f, 1.0f)) {}

    // Shapes `raw` for `car`; may change its gear (reverse, manual shifts).
    physics::VehicleControls update(const Raw& raw, physics::Vehicle& car, float seconds);
    void reset() { steering_ = 0.0f; }
    void setStickSensitivity(float s) { sensitivity_ = std::clamp(s, 0.0f, 1.0f); }
    // The STEERING WHEEL page's rows, USE STEERING WHEEL (the car's wheels
    // follow at once) and USE SPEED DEPENDENT STEERING (a wheel's target
    // shrinks with speed; a pad's always does), and the setup's MULTI-TURN
    // WHEEL (a wheel taken linearly, x (sensitivity + 1), never shrunk).
    void setWheel(bool wheel, bool speedDependent, bool multiTurn = false) {
        wheel_ = wheel;
        speedDependent_ = speedDependent;
        multiTurn_ = multiTurn;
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
    float sensitivity_ = kDefaultStickSensitivity;
    bool brakeReverses_ = false;
    float brakeHeld_ = 0.0f;       // s BRAKE has been held at a standstill
    bool brakeReversing_ = false;  // in reverse from BRAKE: it drives
    bool wheel_ = false, speedDependent_ = true, multiTurn_ = false;
    float steering_ = 0.0f;
};

} // namespace game
