#pragma once

// The player's car on a force-feedback wheel and on a pad's motors
// (docs/formats/force-feedback.md). The wheel's effects are the game's: a
// centring spring and a damper by speed, a push from the body's roll, the
// road's rumble off tarmac and the nitro's, jolts from crashes, all scaled
// by the front tyres' grip, the nose's dip and FORCE FEEDBACK STRENGTH. The
// game computes a pad's two motors from the same car and then drops them on
// PC; the port drives a pad with them.

#include "core/math.h"

#include <array>

namespace game {

// What the car gives each step (wheels 0, 1 front left, right; 2, 3 rear).
struct FeedbackCar {
    float speed = 0;                       // the body's velocity, m/s
    std::array<float, 4> spin{}, slide{};  // per wheel, 0..1 (game::CarEffects)
    std::array<float, 4> suspension{};     // the wheels' drawn heights, cm
    std::array<bool, 4> contact{};         // on level enough ground
    std::array<int, 4> surface{};          // 0 tarmac, else sand, grass...
    float averageSpin = 0, averageSlide = 0, averageLateral = 0;
    float suspensionPart = 0;   // the SUSPENSION part's DATAVAL, 0 stock
    float nitroPart = 0;        // the NITRO part's DATAVAL, 0 none
    bool nitro = false;         // firing (and the engine turning)
    float crash = 0;            // the last damaging hit: 50 (game::RaceSession)
    core::Vec3 crashDirection;  // where it hit, unit, the car's frame (z forward)
};

// The wheel's effects for a step, in the game's units over 10000 (0..1).
struct WheelEffects {
    float springCoefficient = 0, springSaturation = 0;
    float damper = 0;
    float push = 0;  // the steady push, -1..1, + to the right
    bool rumble = false;
    float rumbleMagnitude = 0, rumblePeriodMs = 0;
    enum class Jolt { None, Front, Rear, Side } jolt = Jolt::None;
    float joltMagnitude = 0;  // a side jolt's sign: its side
    bool airborne = false;    // both front wheels off: all but the jolts stop
};

// The front tyres' grip F, the nose's dip G and K = F (strength + 0.5) G.
float feedbackScale(const FeedbackCar& car, float strength);

class WheelFeedback {
public:
    // One step: the drawn heights follow the wheels at 150 cm/s, as the
    // game's car model does; `strength` is FORCE FEEDBACK STRENGTH, 0..1.
    WheelEffects update(const FeedbackCar& car, float strength, float seconds);
    void reset() { started_ = false; }

private:
    std::array<float, 4> drawn_{};
    bool started_ = false;
};

// A pad's two motors, 0..1: `low` the knocks (the game's A), `high` the
// tyres' slip and the road (its B); which motor is which is the port's
// choice.
struct PadRumble {
    float low = 0, high = 0;
};

// What the pad's rules read of the player's car each 1/60 s step
// (docs/formats/force-feedback.md, "A pad's motors").
struct PadCar {
    float forwardSpeed = 0;  // m/s, its size
    float averageSpin = 0, averageSlide = 0, averageLateral = 0;
    bool bodyContact = false;     // a body contact of impulse 50 or more this step
    float crash = 0;              // RaceSession::Car::crash
    bool touchdown = false;       // more wheels on the ground than the step before
    bool upshift = false;         // a gear up this step or the one before
    bool autoGearsOption = true;  // the AUTO-GEARS option (not the race's gearbox)
    bool steeringDamaged = false;
    bool nitro = false;         // firing
    bool extremeNitro = false;  // an Extreme Nitrous race
    float joltChance = 0;       // game::OffroadDrag::joltChance
    bool jolt = false;
};

// The game's rule table, one step at a time (its steering-damage pulse
// keeps a timer).
class PadRumbleRules {
public:
    PadRumble step(const PadCar& car, float seconds);

private:
    float damageTimer_ = 0;
};

} // namespace game
