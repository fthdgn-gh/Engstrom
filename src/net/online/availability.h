#pragma once

// GameSpy's "is the service up" check (docs/formats/online.md,
// "Availability"): one question to <game>.available.<domain>, resent every
// 2 s; no answer after eight resends counts as up, as in the original.

#include "net/online/gamespy.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <vector>

namespace net::online {

class Availability {
public:
    enum class Result { Waiting, Available, Unavailable, TemporarilyUnavailable };

    // `server` already looked up; `socket` is the check's own (any port).
    Availability(const Game& game, Datagrams& socket, const Address& server);

    void update(float seconds);
    // The answer, once there is one; Waiting until then.
    Result result() const { return result_; }

    // The question's bytes, for tests.
    std::vector<uint8_t> question() const;

private:
    static constexpr float kResendEvery = 2.0f;
    static constexpr int kResends = 8;

    void ask();

    Game game_;
    Datagrams& socket_;
    Address server_;
    Result result_ = Result::Waiting;
    float sinceSent_ = 0;
    int resends_ = 0;
};

} // namespace net::online
