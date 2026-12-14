#pragma once

// An opponent's driving rules on an empty road: steering onto the line's
// direction ahead and back onto the line, and throttle and brake towards
// the speed the bends allow. docs/formats/opponents.md, "Steering" and
// "Speed".

#include "core/math.h"
#include "game/ai/race_line_geometry.h"
#include "physics/vehicle.h"

namespace game {

// What a driver puts on the car's controls (before the race shapes them).
struct DriverDecision {
    float throttle = 0, brake = 0, steering = 0, handbrake = 0;
};

// How far ahead along the line the driver looks, cm, at a forward speed in m/s.
float lookAhead(float forwardSpeed);

// The steering angle (rad) that turns `heading` onto `aim`, signed to the side.
float headingError(core::Vec3 heading, core::Vec3 aim);

// The angle shaped into a steering input: s = 0.5 (a + a|a|).
float steeringShape(float angle);

// The speed (m/s) the bend measure allows a driver of `skill`; no limit on
// straights. Skill only slows the slower corners.
float cornerSpeed(float bend, float skill, float minCornerSpeed);

// Throttle and brake towards a target speed: throttle when more than 1 m/s
// short, brake when more than 1 m/s over, else coast.
struct SpeedControl {
    float throttle = 0, brake = 0;
};
SpeedControl speedControl(float speed, float target);

// Keeps the car on its line while it is not sliding: steering back by the
// offset (damped while it shrinks) and, at speed, moving the car bodily
// towards the line.
class LineKeeper {
public:
    struct Input {
        float angle = 0;     // the heading error so far
        float forward = 0;   // forward speed, m/s
        float bend = 0;      // the bend measure (last frame's)
        float raceTime = 0;  // s since the start
    };
    // The correction to add to the steering angle; may move the car.
    float correct(physics::Vehicle& car, const LineOffset& at, const Input& in, float seconds);

    float lastOffset() const { return lastOffset_; }  // cm, the latest measured
    void restartPull() { pull_ = 0.0f; }
    // Whether the pull moves the car (the fidelity check's own drive turns
    // it off: it is outside the physics).
    bool pulls = true;

private:
    float lastOffset_ = 0;
    float pull_ = 0;  // the pull's ramp, 0..1
};

} // namespace game
