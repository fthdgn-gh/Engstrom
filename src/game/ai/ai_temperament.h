#pragma once

// What makes one opponent drive differently from another: its pace (skill,
// the driver mode and the rubber band to the player), the mistakes it
// makes, and when it fires its nitro. docs/formats/opponents.md, "Skill and
// the rubber band", "Mistakes" and "Nitro".

#include "game/ai/ai_controls.h"
#include "game/ai/ai_traffic.h"
#include "game/race/rivals.h"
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

// The driver's mood: attacking (mode 2), steady (1) or easing off (0), and
// a meter that fills while it attacks and drains otherwise. A crew's driver
// picks its mode from the cars around it and the meter; a generic driver
// stays steady. docs/formats/opponents.md, "Driver modes".
class DriverMode {
public:
    struct Input {
        bool named = false;
        float aggression = 50;  // the crew file's value (35..90)
        float gapAhead = -1;    // m to the nearest car ahead on the lap; < 0: none
        float gapBehind = -1;   // m to the nearest car behind; < 0: none
        int place = 1;
        int playerPlace = 0;  // 0 with no player in the race
        float speed = 0;      // m/s
        bool sprint = false;
        bool finished = false;
        bool teammateBehind = false;  // the nearest car behind, within 10 m, is of its crew
    };
    void start(bool named, Dice& dice);
    void update(const Input& in, float seconds);
    int mode() const { return mode_; }
    // A generic driver worn out: attacking with the meter above 1.9 for over
    // 5 s; its next mistake is a spin, at once (Mistakes::Input::forced).
    bool exhausted(bool named) const;
    float meter() const { return meter_; }
    // A mistake began: a crew's driver over 1.9 eases off (mode 0, the meter
    // 0.5 down, no decision for 5 s; after a spin it decides again at once);
    // a generic driver's spin empties its meter. docs/formats/opponents.md,
    // "Panic".
    void afterMistake(bool named, bool spin);
    // Seconds of steering between mistakes, on average.
    float mistakeInterval() const;
    // A forced ease-off: mode 0 for 10 s (`state` 1 after a spin its crew
    // mate spoke of, 2 for a teammate close behind).
    void startEaseOff(int state) {
        easeState_ = state;
        easeTime_ = 0;
    }
    // A crew order (the player's crew mates): the mode up or down by one,
    // kept within 0..`cap`; any ease-off ends; a change is decided on at once.
    void order(int step, int cap);

private:
    int easeState_ = 0;   // 0 none, 1 or 2 easing off
    float easeTime_ = 0;  // s of it
    int mode_ = 2;
    float meter_ = 0, above_ = 0;  // the meter; seconds it has been above 1.9
    float decide_ = 1;             // s to the next decision
};

// The engine blips a driver gives on the grid: on (0.5..0.95 throttle for
// 0.1..0.325 s) and off (0..0.36), switching at random, the on blips longer
// and harder and the switches to off rarer over the last 8 s.
// docs/formats/opponents.md, "The grid".
class GridRevs {
public:
    void start(Dice& dice);
    // One step of `seconds`, `countdown` s before the go: the throttle (0..1,
    // before the pedal's squaring).
    float update(float countdown, float seconds, Dice& dice);

private:
    float value_[2] = {}, time_[2] = {};  // on, off
    int pair_ = 1;
    float timer_ = 0;
    float chance_ = 0.7f;  // of switching to off rather than over
};

// The skill a driver brings to this frame, and how much of the throttle.
class Pace {
public:
    struct Input {
        float baseSkill = 1;
        bool named = false;             // a crew's driver, not a generic one
        float raceTime = 0;             // s since the start
        int place = 1;                  // this car's place
        int playerPlace = 0;            // 0 with no player in the race
        float aiLevel = 0;              // the race's AILevel, hundredths of skill
        float aiLevelThrottle = 0.25f;  // a negative level cuts the throttle by level x this
        float skillBonus = 0;           // added with the level (a career side bet's rival)
        bool hard = false;              // the HARD difficulty
        int mode = 2;                   // DriverMode's
        RivalTuning rivals;             // a mod's, for the player's rivals
        const std::vector<CarNearby>* cars = nullptr;
    };
    // Sets this frame's skill (which the next frame's speed uses) and scales
    // this frame's throttle.
    void update(const Input& in, Dice& dice, float seconds, float& throttle);
    float skill() const { return skill_; }
    void setFull() { skill_ = 1.0f; }  // the player's own car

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
        bool hard = false;    // the HARD difficulty
        float every = 40.5f;  // DriverMode's interval
        bool forced = false;  // DriverMode::exhausted: a spin as soon as it steers at speed
        float often = 1;      // RivalTuning::mistakes: times as often, 0 none
    };
    // Overrides the decision while a mistake lasts. Returns which mistake
    // began this step, if one did.
    enum class Began { None, Wobble, Spin };
    Began update(DriverDecision& d, const Input& in, Dice& dice, float seconds);
    // This update a spin was cut short, slow enough (a one-update flag).
    bool spunOut() const { return spunOut_; }

private:
    float left_ = 0;     // the mistake's time left plus the calm after it
    bool spin_ = false;  // a spin (else a wobble)
    bool spunOut_ = false;
    float side_ = 1;  // the way it was steering when it began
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
        int mode = 2;                      // the driver mode (DriverMode): 2 attacking
    };
    void update(physics::Vehicle& car, const Input& in, Dice& dice, float seconds);
    bool firing() const { return firing_; }

private:
    bool firing_ = false;
    float timer_ = 0;  // s to the next decision
};

} // namespace game
