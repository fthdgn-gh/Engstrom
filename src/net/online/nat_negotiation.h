#pragma once

// GameSpy's NAT negotiation, version 2 (docs/formats/online.md, "Getting
// through routers"): two machines behind home routers, given the same
// cookie, each tell the two negotiation servers about themselves; the
// servers send each the other's address, and they ping each other until
// both see the other's packets. The game's own socket is the one that ends
// up reaching the other machine.

#include "net/online/gamespy.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace net::online {

class NatNegotiation {
public:
    enum class Result { Waiting, Done, Failed };
    struct Hooks {
        // Sends a datagram from the game's socket.
        std::function<bool(const Address& to, const std::vector<uint8_t>& data)> sendFromGame;
        // The negotiation's own socket (the original makes one per negotiation).
        Datagrams* own = nullptr;
        // This machine's private address (the first in 10/8, 172.16/12 or
        // 192.168/16), and the game's port.
        uint32_t localAddress = 0;
        uint16_t gamePort = 0;
    };

    // `servers` are natneg1 and natneg2, looked up; `index` is 0 for the
    // host (or the older client), 1 for the one coming in.
    NatNegotiation(const Game& game, const Address servers[2], uint32_t cookie, uint8_t index, Hooks hooks);

    void update(float seconds);
    // A datagram that came to the game's socket; true when it was ours.
    bool receive(const Address& from, const uint8_t* data, size_t size);

    Result result() const { return result_; }
    // Done: where the other machine is reached (its ping's source).
    const Address& reached() const { return reached_; }
    // Failed: 1 no connection from the servers, 2 retries used up, 3 other.
    int failure() const { return failure_; }
    uint32_t cookie() const { return cookie_; }

    static bool isNegotiation(const uint8_t* data, size_t size);

private:
    enum class Stage { Init, Acked, Pinging, Done };
    static constexpr float kInitEvery = 0.5f, kConnectWait = 60.0f, kPingEvery = 0.7f;
    static constexpr int kInitResends = 30, kPingResends = 20;

    std::vector<uint8_t> header(uint8_t type) const;
    void sendInits();
    void sendPing();
    void fail(int why);
    void handle(const Address& from, const uint8_t* data, size_t size);

    Game game_;
    Address servers_[2];
    uint32_t cookie_;
    uint8_t index_;
    Hooks hooks_;
    Stage stage_ = Stage::Init;
    Result result_ = Result::Waiting;
    int failure_ = 0;
    bool acked_[3] = {};
    float timer_ = 0;
    int resends_ = 0;
    Address remote_, reached_;
    bool gotRemoteData_ = false;
};

} // namespace net::online
