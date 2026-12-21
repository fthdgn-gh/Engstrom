#pragma once

// The Challenge Series: Engstrom's own challenges in series of five
// (config/challenge-series.toml; docs/port/challenge-series.md). Each is a
// race of the arcade's kind, so what lists and runs those takes them too.

#include "assets/frontend/arcade_races.h"

#include <string>
#include <vector>

namespace assets {

struct ChallengeSeries {
    std::string id;    // kept with the progress: never changed once out
    std::string name;  // a strings.toml text's name, else the name itself
    std::string type;  // TimedLap, PerfectLap, Speed or SpeedSprint: its five are all of it
    std::string art;   // its picture, a UI texture (empty: the arcade's loading picture)
};

struct ChallengeList {
    static constexpr size_t kPerSeries = 5;
    std::vector<ChallengeSeries> series;
    ArcadeRaces races;  // five for each series, in its order

    // The kinds there are, in the order their first series have.
    std::vector<std::string> types() const;
    // Each series' kind (an index into types()): those of one kind open one
    // after another.
    std::vector<int> chains() const;
    // What a challenge is saved by: "<series>/<n>", n from 1.
    std::string id(size_t race) const;
};

// Adds one file's series to `list`; one whose id is there already takes its
// place (a mod's change). Throws core::ParseError naming the line.
void addChallenges(ChallengeList& list, const std::string& text, const std::string& source);

// config/challenge-series.toml, a mod's over it. A file that cannot be read
// is logged and left out.
ChallengeList loadChallenges();

// The race number of the challenge saved as `id`: above the arcade's and
// always the same, as a race's number draws its car's parts.
int challengeNumber(const std::string& id);

} // namespace assets
