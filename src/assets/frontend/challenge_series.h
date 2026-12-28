#pragma once

// The Challenge Series: the challenges mods bring, in series of five
// (config/challenge-series.toml; docs/port/challenge-series.md). Each is a
// race of the arcade's kind, so what lists and runs those takes them too.
// And the arcade series mods bring, in the same shape (config/arcade-series.toml;
// docs/port/arcade-series.md): five races of any type, with opponents.

#include "assets/frontend/arcade_races.h"
#include "core/game_files.h"

#include <string>
#include <vector>

namespace assets {

// A series' or a kind's picture: a background, a car over it in `pose`,
// lettering over both (UI textures: data/ui/, or a mod's ui/textures/).
struct ChallengePicture {
    std::string art;       // the background (empty: the arcade's loading picture)
    std::string title;     // the lettering, transparent around it (empty: none)
    bool hasPose = false;  // false: no car
    // The camera looks along z at the car, which stands at the origin.
    struct Pose {
        float yaw = 0;                       // the car's, degrees: 0 its tail, 180 its nose to the camera
        float height = 100, distance = 600;  // the camera's, cm
        float up = 60, side = 0;             // where it looks, cm above and beside the car
        float tilt = 0;                      // the camera's roll, degrees
        float steer = 0;                     // the front wheels', degrees
        float zoom = 0.6f;                   // the lens: smaller is nearer
        bool lights = false;                 // the car's lamps on
    } pose;
};

struct ChallengeKind {
    std::string type;
    std::string series;  // whose last challenge's car its picture shows
    ChallengePicture picture;
};

struct ChallengeSeries {
    std::string id;            // kept with the progress: never changed once out
    std::string name;          // a strings.toml text's name, else the name itself
    std::string type;          // TimedLap, PerfectLap, Speed...: its five are all of it (kArcade: each has its own)
    ChallengePicture picture;  // with its last challenge's car
    // An arcade series': Bonus ones appear once every normal race is won,
    // Final ones once every bonus race is too.
    enum class Opens { InTurn, Bonus, Final } opens = Opens::InTurn;
};

struct ChallengeList {
    static constexpr size_t kPerSeries = 5;
    static constexpr const char* kArcade = "Arcade";  // the type of every series of an arcade-series.toml
    std::string menu;                                 // an arcade-series.toml's: its row in the main menu
    std::string mod;                                  // likewise: the last mod that wrote to it
    bool allOpen = false;                             // likewise: every series open from the start
    bool ladder = false;                              // likewise: each race won opens the next one
    std::vector<ChallengeKind> kinds;                 // their pictures, by type
    std::vector<ChallengeSeries> series;
    ArcadeRaces races;  // five for each series, in its order

    // The kinds there are, in the order their first series have.
    std::vector<std::string> types() const;
    // Each series' kind (an index into types()): those of one kind open one
    // after another (`allOpen`: each alone).
    std::vector<int> chains() const;
    // What a challenge is saved by: "<series>/<n>", n from 1.
    std::string id(size_t race) const;
};

// Adds one file's series to `list`; one whose id is there already takes its
// place (a mod's change). Throws core::ParseError naming the line.
void addChallenges(ChallengeList& list, const std::string& text, const std::string& source);
void addArcadeSeries(ChallengeList& list, const std::string& text, const std::string& source);

// config/challenge-series.toml, a mod's over it. A file that cannot be read is
// logged and left out.
ChallengeList loadChallenges();
// The mods' arcade-series.toml, a list for each `menu` (its own main menu row).
// A mod's option file without a `menu` is for the mod's own list.
std::vector<ChallengeList> loadArcadeSeries();
void addArcadeList(std::vector<ChallengeList>& lists, const core::GameFiles::ConfigText& layer);

// The race number of the challenge saved as `id`: above the arcade's and
// always the same, as a race's number draws its car's parts.
int challengeNumber(const std::string& id);

} // namespace assets
