#pragma once

// Another machine's car between its car states (docs/formats/network.md,
// "The car state"): the newest state kept, moved on by its velocities for the
// time the receiver is ahead, and the car pulled towards it a step at a time.
// Pure arithmetic: the race applies the result to its car.
//
// Quaternions are {x, y, z, w} and turn the car's frame into the world's;
// velocities in the state are in the car's frame.

#include "net/lan/session_messages.h"

#include <array>

namespace net::lan {

// `s` moved on by `seconds`: position by the turned velocity, orientation by
// the angular velocity (renormalised).
CarState extrapolate(const CarState& s, float seconds);

class RemoteCar {
public:
    static constexpr float kMostLag = 0.1f;
    static constexpr float kLagShrink = 0.96f;

    // A state sent at the sender's race clock `clock`. False when it is not
    // newer than the last one (dropped).
    bool receive(float clock, const CarState& s);
    // One step of the race (1/60 s): the kept state moves on.
    void step(float seconds);
    void clear() { *this = RemoteCar{}; }

    bool has() const { return has_; }
    // The state to pull the car towards.
    const CarState& target() const { return state_; }
    // The car must jump to target() instead of blending (the first state, a
    // put-back on the track, a paused car); cleared by takeJump().
    bool takeJump();

private:
    CarState state_;
    float clock_ = 0;
    float lag_ = 0;
    bool has_ = false;
    bool jump_ = false;
};

// Where a car's body is, as blendTowards() reads and writes it.
struct BodyMotion {
    std::array<float, 3> position{}, velocity{}, angularVelocity{};  // velocities in the car's frame
    std::array<float, 4> orientation{0, 0, 0, 1};
    std::array<float, 4> wheelSpin{};
};

// One blend step (1/60 s) of `current` towards `target`: x and z 7 % of the
// way (a jump past 30 m), height 21 % (past 3 m), orientation 7 % (spherical),
// velocities and wheel spin 7 %.
BodyMotion blendTowards(const BodyMotion& current, const CarState& target);

} // namespace net::lan
