#pragma once

// The online game's matchmaking (docs/formats/online.md, "Joining"): what
// brings the machines of an online game together before the LAN game's
// session takes over. The host keeps its game on the master's list and lets
// joiners in, pairing them with the clients already there; a joiner reaches
// the host directly or through NAT negotiation. Its messages are the LAN
// transport's 0xd2 type (`D2 C8 2A <kind>`).

#include "net/lan/lan_transport.h"
#include "net/online/gamespy.h"
#include "net/online/hosting_reports.h"
#include "net/online/nat_negotiation.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace net::online {

// A game the server list gave (docs/formats/online.md, "The server list").
struct ListedGame {
    Address publicAddress;  // as the master sees the host
    uint32_t privateIp = 0;
    uint16_t privatePort = 0;
    // The list's flags: 1 reached directly, 2 has a private address.
    uint8_t flags = 0;
    uint32_t sessionId = 0;
};

class Matchmaking {
public:
    struct Hooks {
        Game game;
        // natneg1 and natneg2, looked up.
        Address natneg[2];
        // A socket of its own for each negotiation.
        std::function<std::unique_ptr<Datagrams>()> openSocket;
        // 32 random bits (cookies).
        std::function<uint32_t()> random;
        // This machine's private address.
        uint32_t privateIp = 0;
        // Through the master's list connection: a negotiation cookie for the
        // host at `host` (the host's reports then hear of it).
        std::function<void(const Address& host, uint32_t cookie)> sendCookie;
    };

    Matchmaking(lan::LanTransport& transport, Hooks hooks);
    ~Matchmaking();

    // --- the host ---
    void host(const HostedGame& game, const Address& master);
    void changeHosted(const HostedGame& game);
    void stopHosting();
    HostingReports* reports() { return reports_.get(); }
    // The master has listed our game (its challenge told us our public
    // address).
    bool listed() const { return listed_; }
    uint32_t ourPublicIp() const { return ourPublicIp_; }
    uint16_t ourPublicPort() const { return ourPublicPort_; }  // the hosted game's, as the master sees it

    // --- a joiner ---
    // Joining `game` with our `players`; `ourPublicIp` as the master told us
    // (0: unknown). The transport's events say how it went.
    void join(const ListedGame& game, int players, uint32_t ourPublicIp);

    void update(float seconds);

    // The kind byte of a 0xd2 message.
    enum Kind : uint8_t { kJoin = 0, kRefused = 1, kNegotiate = 2, kPeer = 3 };
    // The messages, for tests.
    static std::vector<uint8_t> joinMessage(bool direct, const Address& publicAddress, const Address& privateAddress,
                                            int players);
    static std::vector<uint8_t> peerMessage(const Address& address, uint32_t id, int players);
    static std::vector<uint8_t> negotiateMessage(uint32_t cookie, uint32_t peer, int players, uint8_t index);

private:
    struct Pending {
        uint32_t cookie = 0;
        uint32_t peer = 0;
        int players = 0;
        uint8_t index = 0;
        bool host = false;  // asked by a joiner through the master: we are the host
    };
    struct Client {
        uint32_t id = 0;
        int players = 0;
        Address reached, publicAddress, privateAddress;
    };
    static constexpr float kNegotiationGivesUp = 20.0f;
    static constexpr size_t kMostPending = 16;

    bool receiveRaw(const Address& from, const uint8_t* data, size_t size);
    void receiveMatch(const Address& from, const std::vector<uint8_t>& message);
    void onJoin(const Address& from, const std::vector<uint8_t>& message);
    void startNegotiation(const Pending& p);
    void negotiationDone(const Address& reached);
    void send(const Address& to, const std::vector<uint8_t>& message);

    lan::LanTransport& transport_;
    Hooks hooks_;
    std::unique_ptr<HostingReports> reports_;
    bool listed_ = false;
    std::vector<Client> clients_;  // the host's
    int players_ = 0;              // ours, joining
    uint32_t ourPublicIp_ = 0;
    uint16_t ourPublicPort_ = 0;
    Address joinedAt_;  // where our JOIN went (the host)
    std::deque<Pending> pending_;
    std::optional<Pending> current_;
    std::unique_ptr<Datagrams> negotiationSocket_;
    std::unique_ptr<NatNegotiation> negotiation_;
    float negotiationTime_ = 0;
    std::optional<Address> negotiated_;  // the host: a joiner reached by negotiation, until its JOIN
    bool reachedHeld_ = false;
};

} // namespace net::online
