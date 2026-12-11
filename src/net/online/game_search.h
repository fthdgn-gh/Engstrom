#pragma once

// Searching for online games (docs/formats/online.md, "Searching"): the
// search screen's criteria made into the list server's filter, the games it
// lists kept as entries (valid, their key values, a quality), at most 25
// (5 for a quick match); the search ends with the list, or after 10 s.
// Games listed without their keys are asked for again each second.

#include "net/online/server_list.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace net::online {

// The arcade search's criteria (as settings.dat keeps them); 9999 any.
struct ArcadeCriteria {
    int minPlayers = 1;
    int status = 9999;  // 0 waiting, 1 racing
    int group = 9999;   // 0..6 groups G..A, 7 all cars
    int mods = 9999;    // 0 none, 1 standard, 2 prototype
    int collision = 9999;
};

// A career game's search (the online career's SEARCH record): classes as
// indices (0 the strongest); 9999 "Any".
struct CareerCriteria {
    int minPlayers = 1;
    int status = 9999;
    int team = 9999;
    int lower = 7, upper = 0;
    int criteriaType = 9999, criteria = 9999;
    int pinkSlip = 0;
    int collision = 9999;
};

struct FoundGame {
    ListedServer server;
    bool valid = false;  // its keys known, 0 < players < 6 and 0 < open slots < 6
    uint32_t sessionId = 0;
    int players = 0, openSlots = 0;
    bool isPrivate = false;
    std::string name;
    bool playing = false;
    int group = 0, mods = 0, collision = 0;
    // A career game's settings (keys 56, 59..64).
    bool career = false;
    int pinkSlip = 0, team = 1, lower = 7, upper = 0, criteriaType = 0, criteria = 0;
    float quality = 0;  // 0..1, 1 - ping x 0.0033 (games known from the list only: 1)
    // The quality's marks, 0..5.
    int marks() const;
};

class GameSearch {
public:
    static constexpr int kAny = 9999;

    explicit GameSearch(ServerList& list) : list_(list) {}

    void searchArcade(const ArcadeCriteria& criteria, bool quick);
    void searchCareer(const CareerCriteria& criteria, bool quick);
    // The one game at `server` (a friend's), through the list server: done
    // once its keys come, or after the search's time.
    void searchAt(const Address& server);
    void cancel();
    void update(float seconds);
    bool done() const { return done_; }

    // The games found, best first.
    const std::vector<FoundGame>& found() const { return found_; }
    // A quick match's choice: the first valid game not racing, else the
    // first valid one; -1 none.
    int preferred() const;

    // The filter for `criteria`, for tests.
    static std::string arcadeFilter(const ArcadeCriteria& criteria, bool quick);
    static std::vector<std::string> arcadeKeys();
    static std::string careerFilter(const CareerCriteria& criteria, bool quick);
    static std::vector<std::string> careerKeys();

private:
    static constexpr float kSearchLasts = 10.0f, kAskAgainEvery = 1.0f;

    void take(const ListedServer& server);

    ServerList& list_;
    std::vector<FoundGame> found_;
    size_t most_ = 25;
    bool done_ = true;
    bool single_ = false;  // searchAt's
    float searching_ = 0, sinceAsked_ = 0;
};

} // namespace net::online
