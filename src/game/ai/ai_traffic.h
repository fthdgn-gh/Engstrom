#pragma once

// How an opponent deals with the other cars: which racing line it takes to
// pass, how it steers round them, when it yields or swerves out from behind
// one, and when it sounds its horn. docs/formats/opponents.md, "Line choice
// and the cars around", the traffic paragraphs of "Steering" and "Speed",
// and "Horn".

#include "core/math.h"
#include "game/race/race_progress.h"

#include <cstdint>
#include <random>
#include <vector>

namespace game {

enum RacingLine { kFastLine = 0, kAttackLine = 1 };  // CENTRE (2) is never driven

// Another car as one driver sees it, in the order the race lists them: cars
// up to 10 m behind first, then those ahead, nearest first, then the rest
// behind.
struct CarNearby {
    core::Vec3 local;         // its position in this car's frame: x right, z ahead (cm)
    float gap = 0;            // its lap distance less this car's, wrapped to the nearer way round (cm)
    float timeToContact = 0;  // s at the speed they close at; 100000 when not closing
    float forwardSpeed = 0;   // its forward speed, m/s
    bool aheadOnLap = false;  // its lap distance is the larger
    int line = kFastLine;     // the line it drives
    bool player = false;      // the player's car
    bool teammate = false;    // of the same crew (the same driver id)
    int car = -1;             // its index in the race
};

// Which of FAST and ATTACK a car drives.
class LineChoice {
public:
    int line() const { return line_; }

    // Whichever line is nearer the car's position. Returns true when that
    // changes the line.
    bool takeNearest(const ProgressLine* const lines[2], const RaceProgress& progress, core::Vec3 position);
    // Racing: the other line from a car close ahead, else FAST; a change
    // only with room to make it, then held for a while. Returns true when
    // the line changes.
    bool pass(const CarNearby* first);
    void elapse(float seconds);

private:
    int line_ = kFastLine;
    float lock_ = 0;  // s before it may change line again
};

// The cars around: steering away from them, yielding to them, swerving out
// from behind one, and the horn.
class Traffic {
public:
    explicit Traffic(uint32_t seed) : hornRandom_(seed ? seed : 1) {}

    // The steering angle adjusted for the cars around (while following the
    // line normally, not reversing).
    float steerAround(float angle, const std::vector<CarNearby>& cars, bool sprint) const;

    struct Pedals {
        float throttle = 0, brake = 0;
    };
    struct Road {
        float speed = 0;       // this car's forward speed, m/s
        float bend = 0;        // the bend measure ahead
        float raceTime = 0;    // s since the start
        float lineOffset = 0;  // the car's latest offset from its line, cm
        bool touchingCars = false;
        bool sprint = false;
    };
    // Throttle and brake for the cars ahead and alongside, and the swerve.
    void yield(Pedals& pedals, const std::vector<CarNearby>* cars, const Road& road, float seconds);

    bool swerving() const { return swerve_ > 0.0f; }
    // Whether it sounds its horn this step: while held up or swerving, once
    // its horn timer has run out; after it lets go, 0-9 s before it may again.
    bool horn(float seconds);
    void elapse(float seconds);

private:
    float swerve_ = 0;             // s of swerving left
    float swerveSide_ = 0;         // which way, -1 or 1
    float blocked_ = 0;            // held up by a car ahead or alongside, 0..10
    float hornTimer_ = 0;          // < 0: may sound the horn
    std::minstd_rand hornRandom_;  // its own draws, so the horn leaves the race untouched
};

} // namespace game
