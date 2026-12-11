#pragma once

// The pieces of GameSpy's services every online part shares
// (docs/formats/online.md): the game's name and key, the server names built
// from a domain, the list server's number, the hosting reports' challenge
// answer. The domain is a setting: GameSpy's own servers are gone, any
// server that speaks the same protocols (a self-hosted OpenSpy) will do.

#include <cstdint>
#include <string>
#include <vector>

namespace net::online {

// The game as the servers know it (the original builds both at run time).
struct Game {
    std::string name = "juicedpc";
    std::string secretKey = "g3J8df2";
};

// The servers of one domain ("gamespy.com" for the original), and their ports.
struct Servers {
    std::string available;         // the "is the service up" check, UDP
    std::string master;            // the hosting reports, UDP
    std::string list;              // the server list, TCP
    std::string natneg1, natneg2;  // NAT negotiation, UDP
    std::string accounts;          // GP (gpcm), TCP
    std::string search;            // GP search (gpsp), TCP: not used by the game
    std::string stats;             // gstats, TCP
    std::string leaderboards;      // HTTP

    static constexpr uint16_t kAvailablePort = 27900, kMasterPort = 27900, kListPort = 28910;
    static constexpr uint16_t kNatnegPort = 27901, kAccountsPort = 29900, kSearchPort = 29901;
    static constexpr uint16_t kStatsPort = 29920;

    static Servers forDomain(const Game& game, const std::string& domain);
};

// GameSpy's string hash: h = lowercase(c) - h * 0x63306ce7 over the text.
// The list server is "<game>.ms<hash % 20>.<domain>".
uint32_t stringHash(const std::string& text);

// The answer to the master server's challenge in a hosting report: the
// challenge enciphered with the secret key (RC4 whose index also moves by
// each byte), then base64 without '='.
std::string challengeAnswer(const std::string& secretKey, const std::string& challenge);

// Base64 (A-Z a-z 0-9 + /), a short last group filled with zero bytes and
// still written as four characters, never '='.
std::string base64NoPad(const std::vector<uint8_t>& bytes);

} // namespace net::online
