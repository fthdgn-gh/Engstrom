#pragma once

// An opponent driver: drives a car round the race through the same physics
// and controls as the player. It puts together the racing-line geometry,
// the driving rules, the traffic, the driver's temperament and recovery
// (game/ai/*), in the frame order docs/formats/opponents.md, "One frame"
// describes. Units: centimetres and seconds as the track, speeds in m/s as
// the physics.

#include "game/ai/ai_controls.h"
#include "game/ai/ai_recovery.h"
#include "game/ai/ai_temperament.h"
#include "game/ai/ai_traffic.h"
#include "game/race/race_progress.h"
#include "game/race/rivals.h"
#include "physics/vehicle.h"

#include <array>
#include <cstdint>
#include <vector>

namespace game {

class AiDriver {
public:
    // A driver's base skill: 0 is the slowest in corners (a tenth of the
    // corner speed in the tightest), 1 the fastest. The game's comes from
    // the driver's record (cmscrews.txt: an arcade driver is a crew leader,
    // 0.5 .. 0.9); 1 is what it gives the player's own car. The driver mode,
    // the rubber band and AILevel move it each frame (docs/formats/opponents.md,
    // "Skill and the rubber band").
    static constexpr float kDefaultSkill = 1.0f;

    enum Line { Fast = kFastLine, Attack = kAttackLine };
    using Neighbour = CarNearby;

    // `seed` picks this driver's random draws: the same seed gives the same race.
    explicit AiDriver(float steeringFactor = 1.0f, uint32_t seed = 1)
        : steeringFactor_(steeringFactor > 0 ? steeringFactor : 1.0f), dice_(seed), traffic_(seed) {}

    // What the race tells the driver each frame.
    struct Situation {
        const ProgressLine* lines[2] = {nullptr, nullptr};  // FAST, ATTACK
        const RaceProgress* progress = nullptr;
        const std::vector<Neighbour>* neighbours = nullptr;
        bool racing = false;            // past the start
        bool sprint = false;            // a Sprint (drag) race
        float minCornerSpeed = 13.41f;  // m/s: the route's MINCORNERSPEED (30 mph by default)
        int place = 1;                  // this car's place
        int playerPlace = 0;            // the player's place, 0 with no player in the race
        bool done = false;              // past a point-to-point finish (no reset then)
        float aiLevel = 0;              // the race's AILevel (arcade file, hundredths of skill)
        float aiLevelThrottle = 0.25f;  // a negative level's share on the throttle (the career intro: 0.1)
        bool hard = false;              // the A.I. DIFFICULTY option is HARD
        RivalTuning rivals;             // a mod's, for the player's rivals (docs/port/rivals.md)
        float averageSlide = 0;         // the car's wheels' average slide (the wheel effects')
        // The wheel effects' lateral slip fraction of wheels 0-3 (0 off the
        // ground), and whether the car lies on its side.
        std::array<float, 4> wheelLateral{};
        bool onItsSide = false;
        int raceLaps = 1;               // the race's laps
        bool extremeNitro = false;      // an ExtremeNitro race: nitro whenever at full throttle
        bool player = false;            // the player's own car (the autopilot, or after its finish)
        int carCount = 1;               // cars in the race (a finished car's stop)
        bool contactTick = true;        // the race's every other tick (the game's body contacts)
        bool knocked = false;           // a knock this tick (50 cm/s or more against something)
    };

    // The controls for this step: the previous frame's decision, shaped as
    // the race puts it on the car (throttle squared, brake cubed), so the
    // driver's input reaches the car a frame late. Then decides the next from
    // the car as it is; may move the car towards its line.
    physics::VehicleControls drive(physics::Vehicle& car, const Situation& s, float seconds);

    // The line choice, for every car (the player's too, whose line only
    // shapes its race progress).
    void chooseLine(const physics::Vehicle& car, const Situation& s, bool player);
    int line() const { return lineChoice_.line(); }

    // After the physics step: the timers, backing out after a front hit, and
    // whether it is stuck (true: put it back on the line, if the race's shared
    // cooldown allows).
    bool tick(const physics::Vehicle& car, const Situation& s, float seconds);
    bool reversing() const { return recovery_.reversing(); }
    // Whether it sounds its horn this step (docs/formats/opponents.md, "Horn").
    bool horn(float seconds) { return traffic_.horn(seconds); }
    // The speed the line ahead allows (m/s), for the player's driving aid:
    // (1 - the bend over 6 s) x 105.045, at least the route's MINCORNERSPEED.
    float advisorySpeed(const physics::Vehicle& car, const Situation& s) const;

    // Whether its pull towards the line moves the car (LineKeeper::pulls).
    void setLinePull(bool on) { keeper_.pulls = on; }

    float baseSkill = kDefaultSkill;
    float skillBonus = 0;                          // Pace::Input::skillBonus
    bool named = false;                            // a crew's driver, not a generic one
    float aggression = 50;                         // the crew file's value: how fast its meter fills and drains
    float cornering = 1;                           // its car's share of a bend's speed
    float skill() const { return pace_.skill(); }  // this frame's: base, driver mode and rubber band
    int mode() const { return mode_.mode(); }      // 2 attacking, 1 steady, 0 easing off
    // On the grid, `countdown` s before the go: the engine blip's throttle,
    // shaped as the pedal (squared).
    float gridThrottle(float countdown, float seconds) {
        if (!revsStarted_) {
            revs_.start(dice_);
            revsStarted_ = true;
        }
        const float t = revs_.update(countdown, seconds, dice_);
        return t * t;
    }
    float meter() const { return mode_.meter(); }
    // A crew order, and a forced ease-off (DriverMode::order, startEaseOff).
    void order(int step, int cap) { mode_.order(step, cap); }
    void startEaseOff(int state) { mode_.startEaseOff(state); }
    // For its crew mate's speech (docs/formats/audio-banks.md, "Race
    // speech"): this frame it spun out or faces more than 126 degrees off
    // its line (a one-frame flag, cleared each drive); how long it has been
    // tailgated (+2 a second with a car of another crew within 10 m behind;
    // from the start it falls 1 a second, held to 0..10).
    bool spun() const { return spun_; }
    float tailgated() const { return tailgated_; }
    // Each step, the countdown too: the tailgated meter.
    void watchBehind(const Situation& s, float seconds);

private:
    const ProgressLine& drivenLine(const Situation& s) const;
    float steering(physics::Vehicle& car, const Situation& s, float seconds);
    void speed(const physics::Vehicle& car, const Situation& s, float seconds);

    float steeringFactor_;
    DriverDecision next_;     // the decision for the next step
    float bend_ = 0;          // the bend measure ahead, from the last speed decision
    float headingError_ = 0;  // the last steering's angle off the line ahead, rad
    float sinceFinish_ = 0;   // m driven past a point-to-point finish
    bool spun_ = false;
    float tailgated_ = 0;
    Dice dice_;
    LineChoice lineChoice_;
    LineKeeper keeper_;
    Traffic traffic_;
    Pace pace_;
    Mistakes mistakes_;
    DriverMode mode_;
    bool modeStarted_ = false;
    GridRevs revs_;
    bool revsStarted_ = false;
    NitroPolicy nitro_;
    Recovery recovery_;
};

} // namespace game
