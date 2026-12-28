#pragma once

// The LAN game's transport (docs/formats/network.md): finding games, hosting,
// joining, the machines of a game, reliable delivery, keep-alive and
// time-outs. It speaks the game's own protocol, so Engstrom machines and the
// original game play together. It knows nothing of the lobby or the race:
// session messages pass through as bytes.
//
// Runs on the caller's thread: update() once a frame with the real time
// passed; nothing blocks.

#include "net/lan/lan_packets.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace net::lan {

// A game a search found.
struct FoundGame {
    std::u16string name;
    int players = 0;
    int most = 0;
    Address joinAt;  // where to send the join
    float age = 0;   // seconds since its last reply
};

// Something that happened, for the session layer.
struct LanEvent {
    enum class Kind {
        Joined,         // we are in the host's game (the host's own machine note arrived)
        MachineJoined,  // `machine` (its id and players) is in the game
        MachineLeft,    // `machine` left (`timedOut`: unheard for 25 s)
        Message,        // a session message from `machine`
        Refused,        // the host refused us (full)
        JoinTimedOut,   // no answer from the host for 15 s
        HostLeft,       // the host left (`timedOut` as above): the game is over
    };
    Kind kind = Kind::Message;
    uint32_t machine = 0;
    int players = 0;
    bool timedOut = false;
    std::vector<uint8_t> message;
};

class LanTransport {
public:
    // To every machine of the game.
    static constexpr uint32_t kEveryone = 0xfffffffeu;
    static constexpr uint32_t kHost = 0;
    // "This machine" in the session's messages (the roster, the new leader).
    static constexpr uint32_t kThisMachine = 0xffffffffu;

    struct Hooks {
        // The IPv4 address this machine sends from to reach `ip` (0: unknown).
        std::function<uint32_t(uint32_t ip)> localAddressToward;
        // 32 random bits: nonces and the first sequence number.
        std::function<uint32_t()> random;
        // The game port this machine is reached on (gamePort's), and the port
        // searches and their replies go to. The game's 8667 and 8666; other
        // values only for two copies on one machine (testing).
        uint16_t gamePort = kGamePort;
        uint16_t searchTo = kSearchPort;
        // Searches go here too, for a PS5 hosting (0: nowhere else).
        uint16_t alsoSearchTo = kPs5SearchPort;
        // Where a host sends a byte every kStayAwakeEvery, for a machine whose
        // Wi-Fi sleeps through the searches otherwise (ip 0: not needed).
        Address stayAwakeBy;
    };

    // `searchPort` is bound to 8666 with broadcast; `gamePort` to 8667 (a PS5's
    // to the ports it may have). The transport does not own them.
    LanTransport(Datagrams& searchPort, Datagrams& gamePort, Hooks hooks);

    // Hosting a game named `name` (31 characters kept) with our `players`.
    void host(std::u16string name, int players, int most = kMostPlayers);
    // Searching: games() fills as hosts answer; joining or hosting stops it.
    void startSearch();
    void stopSearch();
    const std::vector<FoundGame>& games() const { return games_; }
    // Asking `game`'s host to let our `players` in; a Joined, Refused or
    // JoinTimedOut event follows.
    void join(const FoundGame& game, int players);
    // Leaving the game (telling the others), back to idle.
    void leave();

    // Sends a session message to a machine by id, or to kEveryone. False when
    // there is no such machine or the network refused it.
    bool send(uint32_t machine, const std::vector<uint8_t>& message, bool reliable);

    // --- The online game (docs/formats/online.md) rides on the same socket ---

    // Datagrams on the game port that another protocol owns (the master
    // server's queries, NAT negotiation): the handler sees each one as it
    // came, before anything else, and returns true when it was its own.
    using RawHandler = std::function<bool(const Address& from, const uint8_t* data, size_t size)>;
    void setRawHandler(RawHandler handler) { rawHandler_ = std::move(handler); }
    // The matchmaking's 0xd2 messages, whole (0xd2 first), from any address.
    using MatchHandler = std::function<void(const Address& from, const std::vector<uint8_t>& message)>;
    void setMatchHandler(MatchHandler handler) { matchHandler_ = std::move(handler); }
    // A datagram as it is, from the game port (another protocol's).
    bool sendDatagram(const Address& to, const std::vector<uint8_t>& data);
    // A message, scrambled, to an address that need not be a machine of the
    // game (the matchmaking's).
    bool sendToAddress(const Address& to, const std::vector<uint8_t>& message, bool reliable) {
        return sendTo(to, message, reliable);
    }
    // Joining a game the matchmaking found, with our `players`: no join
    // request is sent; addMachine(kHost, ...) completes it, the 15 s give-up
    // ends it.
    void startJoin(int players);
    // A machine the matchmaking brought in. On the host: a new id, or
    // kEveryone when the game has no room for `players`. On a client the id
    // the host gave (kHost: the join is complete).
    uint32_t addPeer(uint32_t id, const Address& address, int players);
    // The online host refused us (its own message, as 0xda here).
    void joinRefused();
    // This machine's players.
    int localPlayers() const { return localPlayers_; }
    // The game port's number (the one the master server is told).
    uint16_t gamePort() const { return hooks_.gamePort; }

    // Time passes: resends, keep-alive, time-outs, the search; then everything
    // that arrived.
    void update(float seconds);
    // The events since the last call.
    std::vector<LanEvent> takeEvents();

    bool hosting() const { return mode_ == Mode::Hosting; }
    bool inGame() const { return mode_ == Mode::Hosting || mode_ == Mode::Joined; }
    // The machines of the game but this one, by id.
    std::vector<uint32_t> machines() const;
    // Players in the game, this machine's included (the host's count).
    int players() const { return totalPlayers_; }
    // Sending has failed for 3 s in a row.
    bool networkLost() const { return sendFailing_ > kNetworkLost; }

private:
    enum class Mode { Idle, Searching, Hosting, Joining, Joined };
    struct Machine {
        uint32_t id = 0;
        Address address;
        int players = 0;
        float silence = 0;
    };
    struct Pending {
        uint32_t sequence = 0;
        Address to;
        std::vector<uint8_t> wire;  // scrambled
        float timer = 0;
        int resends = 0;
    };
    struct Seen {
        uint32_t sequence = 0;
        Address from;
        float age = 0;
    };

    static constexpr float kSearchEvery = 1.0f, kGameDropped = 4.0f, kJoinGivesUp = 15.0f;
    static constexpr float kKeepAliveEvery = 1.5f, kMachineGone = 25.0f, kLongFrame = 2.0f;
    static constexpr float kResendEvery = 2.0f, kSeenKept = 10.0f, kNetworkLost = 3.0f;
    // (A Switch 2 heard every search at 0.2 s, 4 in 5 at 0.5 s, 1 in 25 without.)
    static constexpr float kStayAwakeEvery = 0.15f;
    static constexpr int kMostResends = 30;

    void receiveSearchPort();
    void receiveGamePort();
    void handle(const Address& from, const std::vector<uint8_t>& plain, size_t at);
    void onJoinRequest(const Address& from, int players);
    void onMachine(const MachineNote& note);
    void addMachine(uint32_t id, const Address& address, int players);
    void dropMachine(size_t index, bool timedOut, bool tell);
    void endGame(LanEvent::Kind why, bool timedOut);
    bool sendTo(const Address& to, const std::vector<uint8_t>& message, bool reliable);
    bool sendRaw(const Address& to, std::vector<uint8_t> plain);
    Machine* machineAt(const Address& address);

    Datagrams& searchPort_;
    Datagrams& gamePort_;
    Hooks hooks_;
    Mode mode_ = Mode::Idle;
    std::u16string name_;
    int localPlayers_ = 0;
    int totalPlayers_ = 0;
    int most_ = kMostPlayers;
    Nonce nonce_{};
    float searchTimer_ = 0;
    float awakeTimer_ = 0;
    float joinTimer_ = 0;
    float keepAliveTimer_ = 0;
    float sendFailing_ = -1;  // < 0: the last send went
    Address hostAt_;
    uint32_t sequence_ = 0;
    std::vector<FoundGame> games_;
    std::vector<Machine> machines_;
    std::vector<Pending> pending_;
    std::vector<Seen> seen_;
    std::vector<LanEvent> events_;
    RawHandler rawHandler_;
    MatchHandler matchHandler_;
};

} // namespace net::lan
