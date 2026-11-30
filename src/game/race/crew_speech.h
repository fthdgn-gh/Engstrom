#pragma once

// Who speaks in a career race and what (docs/formats/audio-banks.md, "Race
// speech"): the player's crew mates about their own race, and at most one
// rival crew leader taunting the player. One line at a time: while a line
// plays nobody is asked; then the rival first, then the mates in grid
// order, the first with a line speaking. Each speaker has a cooldown
// (5 s at the start, 2 s after a line) and timers for its repeated lines.

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace game {

class CrewSpeech {
public:
    // What a speaker's car is doing this frame.
    struct Car {
        int place = 0;        // 1 leading
        int lapsStarted = 0;  // 0 before the start's first crossing
        bool finished = false;
        bool nitroButton = false, nitroFitted = false;
        float nitroLeft = 0;
        bool spun = false;                 // spun or facing the wrong way
        float blocked = 0, tailgated = 0;  // the AI's meters
        float meter = 0;                   // the driver-mode meter
        int mode = 1;                      // 2 attacking, 1 steady, 0 easing off
        int carMark = 0, wallMark = 0;     // a contact since last spoken: 1 soft, 2 hard
        bool steeringDamaged = false;
        bool playerBehind = false;  // the car one place behind is the player's
        bool playerAhead = false;   // the car one place ahead is the player's
        bool easeOff = false;       // out: its spin line was picked; it eases off (mode 0, 10 s)
        bool popup = false;         // out: a check that blinks its crew panel row fired
    };
    struct Player {
        bool known = false;  // the player drives
        bool spun = false;
        int place = 0;
    };

    // Which line for what (config/speech.toml; these are the game's).
    struct Lines {
        int leaderLines = 16, mateBase = 128, mateLines = 35;
        std::array<int, 5> placeGained{0, 3, 5, 7, 9};
        std::array<int, 4> placeLost{2, 4, 6, 8};
        int placeOther = 1, placeLast = 1, passedPlayer = 32;
        int attacking = 17, easingOff = 19;
        std::array<int, 3> steady{18, 34, 33};
        int newLap = 22, finishedFirst = 24, finished = 23, nitro = 15, outOfNitro = 16;
        int spun = 10, blocked = 30, tailgated = 29, playerSpun = 31, steering = 13;
        std::array<int, 2> carKnock{25, 26}, wallKnock{14, 12};
        std::array<int, 4> rivalPassedPlayer{1, 3, 7, 9}, rivalPassedByPlayer{0, 0, 6, 6};
        std::array<int, 2> rivalFinishedAhead{4, 10}, rivalFinishedBehind{5, 11};
    };
    // config/speech.toml's (the defaults above where it has none).
    static Lines loadLines();

    // The speakers: crew mates (their voice 0..2) in grid order, and the
    // rival (its crew, 1..8; 0 none). `seed`: the variants' draws.
    struct Mate {
        int voice = 0;
        int mode = 1;  // its driver mode at the start
    };
    CrewSpeech(const std::vector<Mate>& mates, int rivalCrew, uint32_t seed = 1);
    CrewSpeech(const std::vector<Mate>& mates, int rivalCrew, uint32_t seed, const Lines& lines);

    // One frame of `dt` s after the countdown, while no line is playing or
    // waiting: the bank entry to say (the race bank's index), -1 none.
    // `mates` in the order given at the start; `rival` ignored with none.
    // A mate's contact marks it spoke are cleared in `mates`.
    int tick(float dt, std::vector<Car>& mates, const Car& rival, const Player& player);

    int carCount = 6;  // the grid's size (a place this high is "last")

private:
    struct Speaker {
        int lastPlace = -1, lastLaps = 0;
        bool done = false;
        int lastMode = 1;
        bool outOfNitro = false;
        float nitroTimer = 0, spinTimer = 0, blockedTimer = 0, tailgateTimer = 0, playerSpinTimer = 0;
        bool passArmed = true, steeringGiven = false;
        float cooldown = 5.0f;
        bool swallow = true;
        int voice = 0;
    };
    int pickMate(Speaker& s, Car& car, const Player& player, float dt);
    int pickRival(Speaker& s, const Car& car, const Player& player, float dt);
    int draw(int mask) { return int(random_() & uint32_t(mask)); }

    Lines lines_;
    std::vector<Speaker> mates_;
    Speaker rival_;
    int rivalCrew_ = 0;
    std::minstd_rand random_;
};

} // namespace game
