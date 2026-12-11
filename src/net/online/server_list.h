#pragma once

// The server list (docs/formats/online.md, "The server list"): a TCP
// connection to <game>.ms<n>.<domain>:28910. A search asks for the games
// that pass a filter, with the keys wanted; the reply comes enciphered (the
// GOA cipher) and lists each game's addresses and key values, then the
// connection closes. Through the same server: one game's keys again, and a
// message to a game (the NAT negotiation's cookie), each on a connection of
// their own when none is open. Polled; it never waits.

#include "net/online/gamespy.h"
#include "net/tcp_stream.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace net::online {

// One game of the list.
struct ListedServer {
    Address publicAddress;
    uint32_t privateIp = 0;
    uint16_t privatePort = 0;
    uint8_t flags = 0;  // 1 reached directly, 2 a private address, 0x40 its keys, ...
    // The key values by name (numbers in decimal).
    std::map<std::string, std::string> values;
    bool hasKeys() const { return !values.empty(); }
    int number(const std::string& key, int otherwise = 0) const;
};

class ServerList {
public:
    // A connection to the list server (null: none could be started).
    using Connect = std::function<std::unique_ptr<Stream>()>;

    ServerList(const Game& game, Connect connect, std::function<uint32_t()> random);
    ~ServerList();

    // A search: the games passing `filter`, with the keys `fields` (names).
    void search(const std::string& filter, const std::vector<std::string>& fields);
    // Stopped (the connection closed); the games found stay.
    void cancel();
    // The list has come (or the connection ended).
    bool done() const { return done_; }
    bool failed() const { return failed_; }

    // One game's keys again, through the list server (a type 2 message
    // updates it).
    void askAgain(const Address& server);
    // `payload` to the game at `server`, through the list server.
    void sendTo(const Address& server, const std::vector<uint8_t>& payload);

    void update(float seconds);

    const std::vector<ListedServer>& servers() const { return servers_; }
    // Our public address, as the list server sees it (0 before its reply).
    uint32_t ourPublicIp() const { return ourPublicIp_; }
    // A game added or changed (its index), as it happens.
    std::function<void(size_t)> changed;

    // The request's bytes, for tests: the challenge given.
    static std::vector<uint8_t> request(const Game& game, const uint8_t challenge[8], const std::string& filter,
                                        const std::string& fieldList, uint32_t options);
    // The original's challenge: printable characters with a running parity.
    static void makeChallenge(uint8_t challenge[8], const std::function<uint32_t()>& random);

private:
    enum class Read { Crypt, Header, Keys, Popular, Servers, Pushes };
    struct Key {
        uint8_t type = 0;  // 0 string, 1 byte, 2 short
        std::string name;
    };

    void open(uint32_t options);
    void close();
    void parse();
    // One record at `at` (inline strings for a push); its size, 0 when not
    // whole yet, -1 when it is the end marker.
    long record(size_t at, bool popularIndices, ListedServer& out) const;
    void keep(ListedServer server);
    void handlePush(const uint8_t* m, size_t size);
    void queue(const std::vector<uint8_t>& message, uint32_t options);

    Game game_;
    Connect connect_;
    std::function<uint32_t()> random_;
    std::unique_ptr<Stream> stream_;
    uint32_t options_ = 0;
    uint8_t challenge_[8] = {};
    std::unique_ptr<GoaCipher> cipher_;
    std::vector<uint8_t> raw_, plain_;
    Read read_ = Read::Crypt;
    bool listing_ = false, done_ = true, failed_ = false;
    uint16_t defaultPort_ = 0;
    uint32_t ourPublicIp_ = 0;
    std::vector<Key> keys_;
    std::vector<std::string> popular_;
    std::vector<ListedServer> servers_;
    std::vector<std::vector<uint8_t>> waiting_;  // sent once the connection is open
    std::string filter_, fieldList_;
};

} // namespace net::online
