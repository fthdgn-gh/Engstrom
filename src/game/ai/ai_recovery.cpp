#include "game/ai/ai_recovery.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kHitTime = 0.3f;       // s against something before it reacts
constexpr float kReverseTime = 2.7f;   // s
constexpr float kStraightened = 0.2f;  // steering below which backing out ends
constexpr float kWindow = 10.0f;       // s ...
constexpr float kMinGain = 1000.0f;    // cm it must gain in it

} // namespace

bool Recovery::update(const physics::Vehicle& car, float raceDistance, bool done, bool belowLine, bool contactTick,
                      bool knocked, float seconds) {
    // The game's body contacts, on every other tick: a head-on contact is
    // marked whatever its knock and kept until the count reads it; the end
    // a knock came from is kept until the next contact tick.
    if (contactTick) {
        const physics::Vehicle::BodyContactCounts touching = car.bodyContacts();
        if (touching.end == 1) headOn_ = true;
        rearKnock_ = touching.end == 2 && knocked;
    }
    if (!reversing()) {
        // Counted on contact ticks alone, twice each tick's time: about
        // 0.6 s against something before it backs out.
        if (contactTick) {
            contact_ = headOn_ ? contact_ + 2.0f * seconds : 0.0f;
            headOn_ = false;
            if (contact_ > 2.0f * kHitTime) {
                reverse_ = kReverseTime;
                contact_ = 0.0f;
            }
        }
    } else {
        contact_ = rearKnock_ ? contact_ + seconds : 0.0f;
        if (contact_ > kHitTime) {
            reverse_ = 0.0f;
            contact_ = 0.0f;
        }
    }

    gained_ += raceDistance - lastDistance_;
    lastDistance_ = raceDistance;
    bool stuck = false;
    window_ -= seconds;
    if (window_ < 0.0f) {
        stuck = gained_ < kMinGain && !done;
        window_ = kWindow;
        gained_ = 0.0f;
    }
    return stuck || belowLine;
}

float Recovery::steerOut(float steering, float seconds) {
    if (!reversing()) return steering;
    reverse_ = std::max(0.0f, reverse_ - seconds);
    if (std::fabs(steering) < kStraightened) reverse_ = 0.0f;
    return reverse_ > 0.0f ? (-steering > 0.0f ? 1.0f : -1.0f) : steering;
}

} // namespace game
