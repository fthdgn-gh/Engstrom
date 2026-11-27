#pragma once

// What makes one opponent drive differently from another: its pace (skill,
// the driver mode and the rubber band to the player), the mistakes it
// makes, and when it fires its nitro. docs/formats/opponents.md, "Skill and
// the rubber band", "Mistakes" and "Nitro".

#include "game/ai/ai_controls.h"
#include "game/ai/ai_traffic.h"
#include "physics/vehicle.h"

#include <cstdint>
#include <random>
#include <vector>

namespace game {

// A driver's own random numbers, 0..1, so a race replays the same.
class Dice {
public:
    explicit Dice(uint32_t seed) : random_(seed ? seed : 1) {}
    float roll() { return float(random_() - random_.min()) / float(random_.max() - random_.min()); }

private:
    std::minstd_rand random_;
};

// The skill a driver brings to this frame, and how much of the throttle.
class Pace {
public:
    struct Input {
        float baseSkill = 1;
        bool named = false;   // a crew's driver, not a generic one
        float raceTime = 0;   // s since the start
        int place = 1;        // this car's place
        int playerPlace = 0;  // 0 with no player in the race
        float aiLevel = 0;    // the race's AILevel, hundredths of skill
        bool hard = false;    // the HARD difficulty
        const std::vector<CarNearby>* cars = nullptr;
    };
    // Sets this frame's skill (which the next frame's speed uses) and scales
    // this frame's throttle.
    void update(const Input& in, Dice& dice, float seconds, float& throttle);
    float skill() const { return skill_; }

private:
    float skill_ = 1;
    int sampledPlace_ = 0;  // this car's place at the last look at the player
    float sampledGap_ = 0;  // the player's lap distance less this car's then, m
};

// Now and then, steering at speed, a wobble or a spin that takes over the
// controls for a moment.
class Mistakes {
public:
    struct Input {
        float speed = 0;    // m/s, any direction
        float forward = 0;  // forward speed, m/s
        bool named = false;
        int place = 1;
        int playerPlace = 0;
        bool hard = false;  // the HARD difficulty
    };
    // Overrides the decision while a mistake lasts.
    void update(DriverDecision& d, const Input& in, Dice& dice, float seconds);

private:
    float left_ = 0;       // the mistake's time left plus the calm after it
    bool spin_ = false;    // a spin (else a wobble)
    float side_ = 1;       // the way it was steering when it began
    float every_ = 40.5f;  // s of steering between mistakes, on average
};

// When to fire the nitro: on straights at full throttle without sliding,
// rationed by a crew's driver over the laps.
class NitroPolicy {
public:
    struct Input {
        bool extremeNitro = false;  // the tank kept full, nitro at full throttle
        bool finished = false;
        bool sprint = false;
        bool named = false;
        float bend = 0;          // the bend measure ahead
        float lastThrottle = 0;  // the throttle decided last frame
        float averageSlide = 0;  // the wheels' average slide
        int raceLaps = 1;
        int laps = 0;                      // laps counted so far
        bool attackLine = false;           // driving the ATTACK line
        const CarNearby* first = nullptr;  // the first car around
    };
    void update(physics::Vehicle& car, const Input& in, Dice& dice, float seconds);
    bool firing() const { return firing_; }

private:
    bool firing_ = false;
    float timer_ = 0;  // s to the next decision
};

} // namespace game
