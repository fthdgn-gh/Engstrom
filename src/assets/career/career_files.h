#pragma once

// The career's data files in scripts.dat: cmscrews.txt (the nine crews),
// cmscrewmates.txt (the four crew mates) and cmscrewchallenges.txt (three
// challenges per crew). Format: docs/formats/career.md, "Data files".

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace assets {

inline constexpr int kCareerCrews = 9;  // 0 the player's, 1..8 the rivals
inline constexpr int kCrewMates = 4;    // 0 the player
inline constexpr int kCrewMembers = 4;  // drivers a crew lists
inline constexpr int kRespectCategories = 10;
inline constexpr int kCrewChallenges = 3;

// CarCollection, BestCar, Crew, Damage, Circuit, Sprint, Bets, Cruise,
// Illegal, Host: the RespectFactor lines' order.
enum class RespectCategory {
    CarCollection,
    BestCar,
    Crew,
    Damage,
    Circuit,
    Sprint,
    Bets,
    Cruise,
    Illegal,
    Host,
};

// A route line: the track and route (world) as written, its length and,
// for circuits, the difficulty column (unused by the game).
struct CareerRoute {
    std::string track, world;
    float km = 0;
    int difficulty = 0;
};

struct CrewFile {
    struct Rgb {
        uint8_t r = 0, g = 0, b = 0;
    };
    Rgb base, metallic, pearl;
    float metallicShine = 0, pearlShine = 0;
    int neon = 0, wheels = 0, wheelColour = 0;

    int entranceFee = 0;
    std::array<int, 3> prizes{};  // PrizeMoney a b c

    struct Member {
        std::string name, shortName;
        float skill = 0, aggression = 0;  // 0..100
    };
    std::vector<Member> members;  // the leader first, at most 4

    std::array<bool, kCareerCrews> attends{};               // WillAttendAt: comes to that crew's events
    std::array<float, kRespectCategories> respectFactor{};  // n / 100

    std::vector<CareerRoute> circuits, p2p, cruises, sprints, illegal;

    // n / 100 each.
    float probMix = 0, probCircuit = 0, probP2P = 0, probCruising = 0, probSprint = 0;
    float probTerritory = 0, probMake = 0, probModel = 0;
    std::string carPref;  // a country or a make, "None"
};

// The crew numbers of the crew names WillAttendAt uses ("Players Crew" 0 ..
// "Legion" 8); -1 for any other.
int crewNumber(const std::string& name);

// cmscrews.txt: crews 0..8 by their [BeginCrew] number (a block for any
// other number is skipped).
std::array<CrewFile, kCareerCrews> parseCareerCrews(const std::string& text);

struct CrewMateFile {
    std::string name, shortName;
    int joinThreshold = 0;  // respect needed ...
    int joinCrew = 0;       // ... with this crew
    float ability = 0;      // DrivingAbility: skill, 0..100
    float recover = 0;      // Recover: aggression, 0..100
    float learnRate = 0;    // skill gained per race
    float forgetRate = 0;   // read; no effect found
    int phoneNumber = 0;    // every PhoneNumber line sets every mate's (the game's quirk)
};

// cmscrewmates.txt: mates 0..3 by their [BeginCrewmate] number.
std::array<CrewMateFile, kCrewMates> parseCrewMates(const std::string& text);

struct CrewChallengeFile {
    enum class Type { LapTime, PerfectLap, Speed, Cruise, Unknown };
    Type type = Type::Unknown;
    int target = 0;   // s, s, mph, score
    std::string car;  // the car id it must be driven in
    int reward = 0;
    int circuit = 0;  // which of the host crew's circuits
};

// cmscrewchallenges.txt: per crew 0..8, up to three (missing ones keep
// Unknown).
std::array<std::array<CrewChallengeFile, kCrewChallenges>, kCareerCrews> parseCrewChallenges(const std::string& text);

} // namespace assets
