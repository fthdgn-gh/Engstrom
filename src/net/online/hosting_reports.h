#pragma once

// A hosted online game kept on the master server's list (GameSpy's "QR2";
// docs/formats/online.md, "Hosting reports"): heartbeats with the game's
// keys, the master's challenge answered, keep-alives, the shutdown. Runs on
// the game's own socket (the master and searching machines then reach the
// same port the game is joined on), polled from the frame.

#include "net/online/gamespy.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace net::online {

// What the list shows of a hosted game (the game's keys 50 and up, and the
// standard ones made from them).
struct HostedGame {
    std::string name;  // the session's name (UTF-8)
    bool career = false;
    bool isPrivate = false;
    bool playing = false;
    int players = 0;
    int openSlots = 0;
    uint32_t sessionId = 0;
    // The game's attributes, keys 54 and up: key 54 + id. A text or a number.
    struct Attribute {
        int id = 0;
        bool isText = false;
        int number = 0;
        std::string text;
    };
    std::vector<Attribute> attributes;
};

class HostingReports {
public:
    struct Hooks {
        // Sends a datagram from the game's socket.
        std::function<bool(const Address& to, const std::vector<uint8_t>& data)> send;
        // This machine's IPv4 addresses (the original reports up to five).
        std::vector<uint32_t> localAddresses;
        uint16_t localPort = 0;
        // Four random bytes for the instance key.
        std::function<uint32_t()> random;
        // The master told us our public address (it then lists us).
        std::function<void(uint32_t ip, uint16_t port)> publicAddress;
        // A searcher asked, through the master, to negotiate a way in.
        std::function<void(uint32_t cookie)> natCookie;
    };

    HostingReports(const Game& game, const Address& master, Hooks hooks);

    // Listing `game`: the first heartbeat goes on the next update.
    void start(const HostedGame& game);
    // The game changed: a heartbeat says so (at most one each 10 s).
    void change(const HostedGame& game);
    // Off the list (the shutdown heartbeat).
    void stop();
    bool running() const { return running_; }

    void update(float seconds);
    // A datagram from the game's socket; true when it was the master's (or a
    // searcher's) query, starting FE FD.
    bool receive(const Address& from, const uint8_t* data, size_t size);

    // The heartbeat's bytes for `state` (0 plain, 1 changed, 2 shutdown,
    // 3 waiting for the challenge), for tests.
    std::vector<uint8_t> heartbeat(int state) const;
    uint32_t instanceKey() const { return instanceKey_; }

private:
    static constexpr float kChallengeWait = 10, kChangeAtMost = 10, kHeartbeatEvery = 60, kKeepAliveEvery = 20;
    static constexpr int kChallengeTries = 3;
    static constexpr size_t kMostReply = 0x800;

    void sendHeartbeat(int state);
    void queryReply(const uint8_t* body, size_t size, std::vector<uint8_t>& out) const;
    std::string keyValue(int key) const;
    std::vector<int> keys() const;

    Game gameNames_;
    Address master_;
    Hooks hooks_;
    HostedGame game_;
    bool running_ = false;
    uint32_t instanceKey_ = 0;
    int waiting_ = 0;       // > 0: heartbeats sent while waiting for the challenge (+1)
    bool changed_ = false;  // a change not yet reported
    bool sentOne_ = false;
    float sinceHeartbeat_ = 0, sinceKeepAlive_ = 0;
    uint32_t publicStored_ = 0;  // our public address as the challenge gave it (bytes backwards)
    uint16_t publicPort_ = 0;
    std::vector<uint32_t> recentMessages_;  // the last ten client messages' keys
};

} // namespace net::online
