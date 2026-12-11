#pragma once

// What the game reports to the stats server and reads back
// (docs/formats/online.md, "Stats" and "Leaderboards"): a game's results as
// keyed buckets, the rating's rule, the players' own stats and the
// scoreboard's tables as the leaderboards answer them.

#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace net::online {

// The boards (a result's "kind"): the world ranking, pink slips, Show Off
// by district, best laps by route.
namespace board {
constexpr int kWorldRanking = 1, kPinkSlips = 4;
constexpr int showOff(int district) {
    return 10 + district;
}
constexpr int lapTimes(int route) {
    return 20 + route;
}
} // namespace board

// The keys of a result (`<key>_<player>`).
namespace key {
constexpr int kName = 1, kRating = 2, kBoard = 3, kRank = 4, kCar = 6, kBhp = 7, kRoute = 8, kBestLap = 9, kWins = 12,
              kLosses = 13, kDisconnects = 14, kScore = 15, kScoreCar = 16, kDistrict = 17, kTopSpeed = 26,
              kPinkSlipStarted = 31, kPinkSlipsWon = 33, kPinkSlipsLost = 34, kRacing = 36, kValueWon = 37;
} // namespace key

// One game's results: per player `ctime`, `player`, `pid`, `auth`, then the
// keys, each `<name>_<n>` with n the player's number in the game (0, 1 ...
// as they first appear). A key set twice keeps the last value.
class StatsGame {
public:
    // `challenge`: the game's (gameChallenge of the connection's id).
    explicit StatsGame(std::string challenge) : challenge_(std::move(challenge)) {}

    // Results of `profile` for `board` from now on (its first: the player's
    // own buckets, the auth from the password).
    void begin(uint32_t profile, const std::string& password, int board);
    void set(int key, long long value);
    void set(int key, const std::string& text);  // key 1 is `player`
    bool empty() const { return players_.empty(); }
    // `\name\value...`, in the order the buckets were made.
    std::string dump() const;

    // The game's challenge: the id as 8 hex digits, each byte raised by its
    // place + 0x11.
    static std::string gameChallenge(uint32_t connectionId);
    // A player's auth: MD5 (hex) of the password, then the challenge.
    static std::string auth(const std::string& password, const std::string& challenge);

private:
    void bucket(const std::string& name, const std::string& value);

    std::string challenge_;
    std::vector<uint32_t> players_;  // by number
    int current_ = -1;
    std::vector<std::pair<std::string, std::string>> buckets_;
};

// A player's stats, as read back (and kept by this machine).
struct PlayerStats {
    int rating = 10000, rank = 0, wins = 0, losses = 0, disconnects = 0;
    int pinkSlipsWon = 0, pinkSlipsLost = 0, valueWon = 0;
    int serverRacing = 0;  // the server still has a race of theirs going
    bool known = false;    // read back at least once
};

// The rating's step against one other racer: s > 0 loses, s <= 0 gains,
// 0..10 points by the gap.
int adjustRating(int s, int own, int other);

// One racer of a finished race, in place order, for the rating.
struct RatedRacer {
    int rating = 0;  // 0: no stats (left out)
    bool gone = false, finished = false;
};
// The new rating of the racer at `self` (its place `place`, 1-based) after
// the race, against every racer (itself too, as the original does).
int ratingAfterRace(int own, int place, int self, const std::vector<RatedRacer>& racers);

// The `userstats.asp` answer: 9 lines per player (rating, wins, losses,
// disconnects, racing, rank, pink slips won, lost, value won); an empty
// line leaves that value as it was.
void readUserStats(const std::string& body, std::vector<PlayerStats*>& players);

// A table's answer: the row count, a total, then one field per line, row
// by row, `columns` fields a row. Names (the column `nameColumn`) of 1..31
// bytes only; another one is dropped (and shifts the row, as the original).
struct StatsTable {
    long long total = 0;
    std::vector<std::vector<std::string>> rows;
};
StatsTable readStatsTable(const std::string& body, size_t columns, size_t nameColumn);

} // namespace net::online
