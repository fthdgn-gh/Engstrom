#pragma once

// The stats while logged in (docs/formats/online.md, "Stats"): the stats
// server's connection kept up (made again when it drops), the results the
// races report, and the players' own stats read back from the leaderboards
// every 5 s (the player's own and the others the windows ask for).

#include "net/online/gamespy.h"
#include "net/online/http_get.h"
#include "net/online/online_network.h"
#include "net/online/stats_connection.h"
#include "net/online/stats_report.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace net::online {

class OnlineStats {
public:
    struct Player {
        uint32_t profile = 0;
        std::string nick;
        std::string password;
    };

    // `clockMs`: the first game's number (the original: the clock's
    // milliseconds).
    OnlineStats(Network& network, const Game& game, const Servers& servers, Player player, uint32_t clockMs);

    void update(float seconds);

    // --- what races report (each sent at once, or when the server is back) ---
    // A best lap: `route` the route table's number, the lap and top speed
    // (mph) in seconds and mph.
    void lapTime(int route, int car, int bhp, float bestLap, float topSpeed);
    // A Show Off score (only 0 < score <= 20,000,000).
    void showOffScore(int district, int score, int car);
    // An online race with more than one racer loaded.
    void raceStarted();
    // An online race's end: the player's place (1-based) and the racers in
    // place order (the player at `self`).
    void raceFinished(int place, int self, const std::vector<RatedRacer>& racers);
    // A client's race ended with nobody finished: only key 36 = 0.
    void raceCleared();

    // --- the players' stats ---
    const PlayerStats& own() const { return records_.at(player_.profile).stats; }
    // Another player's, read back with the next request (the players' and
    // friends' windows); null until asked.
    void ask(uint32_t profile);
    const PlayerStats* find(uint32_t profile) const;

private:
    static constexpr float kAskEvery = 5.0f;
    static constexpr size_t kMostAsked = 6;

    struct Record {
        PlayerStats stats;
        bool asked = false;
        int racing = -1;  // this machine's: -1 none yet, 1 started, 0 finished
    };

    // A result's steps, kept until the server is up (a game's challenge
    // comes from the connection's id).
    struct Step {
        enum class Kind { Begin, Number, Text } kind = Kind::Begin;
        int key = 0;
        long long number = 0;
        std::string text;
    };
    void begin(int board);
    void set(int key, long long number);
    void setName();
    void send();
    void flush();
    void readAnswer();

    Network& network_;
    Game game_;
    Servers servers_;
    Player player_;
    std::unique_ptr<NameLookup> lookup_;
    std::unique_ptr<StatsConnection> connection_;
    uint32_t nextGame_;
    float retryIn_ = 0;
    std::vector<Step> steps_;                 // the result being made
    std::vector<std::vector<Step>> waiting_;  // made, not yet sent
    std::map<uint32_t, Record> records_;
    float askIn_ = 0;
    std::unique_ptr<HttpGet> asking_;
    std::vector<uint32_t> askedNow_;
};

} // namespace net::online
