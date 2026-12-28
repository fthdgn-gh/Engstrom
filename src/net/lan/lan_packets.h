#pragma once

// The LAN game's transport packets, built and read byte by byte
// (docs/formats/network.md). Built packets are plain: scrambling is the
// sender's last step. Readers take plain bytes and refuse a packet too short
// for its fields.

#include "net/udp_socket.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace net::lan {

constexpr uint16_t kSearchPort = 8666;
constexpr uint16_t kGamePort = 8667;
// Engstrom's own: where a PS5 listens for searches. The console refuses a
// title every other port tried, the game's two among them (EACCES), but not
// this one, nor one it picks itself (docs/port/ps5.md, "LAN races").
constexpr uint16_t kPs5SearchPort = 3658;
constexpr int kMostPlayers = 6;  // a LAN game

namespace type {
// The online game's matchmaking (docs/formats/online.md), passed on whole.
constexpr uint8_t kMatch = 0xd2;
constexpr uint8_t kAck = 0xd4;
constexpr uint8_t kReliable = 0xd5;
constexpr uint8_t kPingAnswer = 0xd6;
constexpr uint8_t kPing = 0xd7;
constexpr uint8_t kKeepAlive = 0xd8;
constexpr uint8_t kLeave = 0xd9;
constexpr uint8_t kRefused = 0xda;
constexpr uint8_t kJoin = 0xdb;
constexpr uint8_t kSearchReply = 0xdc;
constexpr uint8_t kSearch = 0xdd;
constexpr uint8_t kMachine = 0xdf;
} // namespace type

// Types 0xd2..0xdf are the transport's; every other type is a session message.
inline bool isTransportType(uint8_t t) {
    return t >= 0xd2 && t <= 0xdf;
}

using Nonce = std::array<uint8_t, 8>;

// One game a search found (0xdc).
struct GameReply {
    Nonce nonce{};
    std::u16string name;  // at most 31 characters
    int players = 0;
    int most = 0;
    Address host;  // the address written inside
};

// A machine of the game (0xdf).
struct MachineNote {
    uint32_t id = 0;
    int players = 0;
    Address address;
};

// Little-endian fields and the 16-byte sockaddr_in.
void putU32(std::vector<uint8_t>& out, size_t at, uint32_t v);
uint32_t getU32(const uint8_t* at);
void putAddress(std::vector<uint8_t>& out, size_t at, const Address& a);
Address getAddress(const uint8_t* at);

std::vector<uint8_t> reliable(uint32_t sequence, const std::vector<uint8_t>& message);
std::vector<uint8_t> numbered(uint8_t type, uint32_t number);  // 0xd4, 0xd6, 0xd7, 0xdb: 8 bytes
std::vector<uint8_t> search(const Nonce& nonce);
std::vector<uint8_t> searchReply(const GameReply& reply);
std::vector<uint8_t> machine(const MachineNote& note);

std::optional<Nonce> readSearch(const std::vector<uint8_t>& data);
std::optional<GameReply> readSearchReply(const std::vector<uint8_t>& data);
std::optional<MachineNote> readMachine(const std::vector<uint8_t>& data, size_t at = 0);

} // namespace net::lan
