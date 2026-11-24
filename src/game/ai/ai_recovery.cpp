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

bool Recovery::update(const physics::Vehicle& car, float raceDistance, bool done, bool belowLine, float seconds) {
    const physics::Vehicle::BodyContactCounts touching = car.bodyContacts();
    const bool front = touching.end == 1, rear = touching.end == 2;
    if (!reversing()) {
        contact_ = front ? contact_ + 2.0f * seconds : 0.0f;
        if (contact_ > 2.0f * kHitTime) {
            reverse_ = kReverseTime;
            contact_ = 0.0f;
        }
    } else {
        contact_ = rear ? contact_ + seconds : 0.0f;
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
