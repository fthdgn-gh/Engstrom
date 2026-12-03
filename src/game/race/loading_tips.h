#pragma once

// The tip on a race's loading screen (docs/formats/front-end.md, "Loading
// tips"): an english.txt line by the race's type. Circuits and
// point-to-points take the general tips in turn; a career race takes its own
// in turn half the time, and a team race reminds half the time how a team
// wins. One pair of counters serves every loading screen.

#include <cstddef>
#include <functional>
#include <string>

namespace game {

class LoadingTips {
public:
    struct Race {
        std::string type;  // RaceSpec::type: Circuit, P2P, Sprint, ShowOff, Speed, PerfectLap, TimedLap
        bool career = false;
        bool teamRace = false;  // more than one driver per crew
    };

    // `random`: the C runtime's rand() (0..32767).
    explicit LoadingTips(std::function<int()> random);

    // The english.txt line for this loading screen.
    size_t pick(const Race& race);

private:
    std::function<int()> random_;
    int general_ = -1, career_ = -1;  // -1: the first is drawn
};

} // namespace game
