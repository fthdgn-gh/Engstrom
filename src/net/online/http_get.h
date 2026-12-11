#pragma once

// A plain HTTP GET for the leaderboards (docs/formats/online.md,
// "Leaderboards"): the host's name looked up, a connection on port 80, one
// request, the answer read until the server closes. Polled from the frame;
// it never waits. The original's own requests are plain HTTP too.

#include "net/online/online_network.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace net::online {

class HttpGet {
public:
    enum class State { Working, Done, Failed };

    HttpGet(Network& network, const std::string& host, const std::string& target, uint16_t port = 80);

    void update(float seconds);
    State state() const { return state_; }
    // Once Done: the status (200 ...) and the body.
    int status() const { return status_; }
    const std::string& body() const { return body_; }

private:
    static constexpr float kGivesUp = 20.0f;
    static constexpr size_t kMostBytes = 1 << 20;

    void finish();

    Network& network_;
    std::string host_, target_;
    uint16_t port_;
    std::unique_ptr<NameLookup> lookup_;
    std::unique_ptr<Stream> stream_;
    bool sent_ = false, everOpen_ = false;
    std::string received_;
    float waited_ = 0;
    State state_ = State::Working;
    int status_ = 0;
    std::string body_;
};

// The leaderboards' addresses (paths on the leaderboards' host), as the
// original asks them; `game` the game's name ("juicedpc").
std::string leaderboardPath(const std::string& game, int board, uint32_t profile, int rows);  // around a player
std::string recordsPath(const std::string& game, int board);                                  // the record (one row)
std::string leaderboardPagePath(const std::string& game, int board);                          // the table, no player
// Players' own stats on one board; `profiles` asked in one request.
std::string userStatsPath(const std::string& game, int board, const std::vector<uint32_t>& profiles);

} // namespace net::online
