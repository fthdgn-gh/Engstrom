#pragma once

// Getting an opponent out of trouble: backing out after running nose first
// into something, and noticing it is stuck so the race can put it back on
// its line. docs/formats/opponents.md, "Recovery".

#include "physics/vehicle.h"

namespace game {

class Recovery {
public:
    // After each physics step: counts the time against something (head on
    // starts backing out, a rear knock while backing ends it) and the race
    // distance gained. Returns true when the car is stuck: under 10 m gained
    // in the last 10 s (unless `done`), or `belowLine`. The contacts are the
    // game's body contacts, read on every other tick (`contactTick`) and
    // held between; `knocked`: that tick's contact was a knock.
    bool update(const physics::Vehicle& car, float raceDistance, bool done, bool belowLine, bool contactTick,
                bool knocked, float seconds);

    bool reversing() const { return reverse_ > 0.0f; }
    // While backing out: the steering at full opposite lock, until the time
    // is up or the car has straightened.
    float steerOut(float steering, float seconds);

private:
    float reverse_ = 0;       // s of backing out left
    float contact_ = 0;       // time against something (head on counts double)
    bool headOn_ = false;     // a head-on contact since the count last read it
    bool rearKnock_ = false;  // the last contact tick's: a knock from behind
    float window_ = 10;       // s left in the progress window
    float lastDistance_ = 0;  // race distance at the last step (cm)
    float gained_ = 0;        // race distance gained in the window
};

} // namespace game
