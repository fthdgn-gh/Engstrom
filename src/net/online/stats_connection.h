#pragma once

// The stats server's connection (gstats; docs/formats/online.md, "Stats"):
// TCP to <game>.gamestats.<domain>:29920, every message XORed with
// "GameSpy3D" and ended by a plain `\final\`. The server's challenge is
// answered, its session key kept; then each game is a `\newgame\` and one
// `\updgame\` carrying the results. Polled from the frame; never waits.

#include "net/online/gamespy.h"
#include "net/tcp_stream.h"

#include <cstdint>
#include <memory>
#include <string>

namespace net::online {

class StatsConnection {
public:
    enum class State { Connecting, Authenticating, Connected, Failed };

    // `firstGame`: the first game's number (the original: the clock's
    // milliseconds when it connects), one more for each game.
    StatsConnection(std::unique_ptr<Stream> stream, const Game& game, uint32_t firstGame);

    void update(float seconds);
    State state() const { return state_; }
    uint32_t connectionId() const { return connectionId_; }

    // A new game reported; its number, for its results.
    uint32_t newGame();
    // A game's results: `data` as `\key\value...` (made `\x01` on the wire).
    void sendResults(uint32_t game, const std::string& data);

    // The pieces, for tests.
    static std::string xorText(const std::string& text);  // with "GameSpy3D"
    static uint32_t challengeHash(const std::string& challenge);
    static std::string authMessage(const std::string& challenge, const Game& game);

private:
    // As the original's, 10 s to connect and log in.
    static constexpr float kGivesUp = 10.0f;

    void send(const std::string& text);
    void fail();

    std::unique_ptr<Stream> stream_;
    Game game_;
    uint32_t nextGame_;
    State state_ = State::Connecting;
    float waited_ = 0;
    std::string received_;
    uint32_t connectionId_ = 0;
    bool challengeAnswered_ = false;
};

} // namespace net::online
