#include "net/lan/lan_packets.h"

#include <algorithm>

// docs/formats/network.md: "Datagrams on port 8667", "Search (port 8666)".

namespace net::lan {

namespace {

constexpr size_t kReplySize = 100;
constexpr size_t kNameAt = 0xc;
constexpr size_t kNameUnits = 32;  // 31 characters and the terminator
constexpr size_t kMachineSize = 0x1c;

} // namespace

void putU32(std::vector<uint8_t>& out, size_t at, uint32_t v) {
    for (int i = 0; i < 4; ++i) out[at + size_t(i)] = uint8_t(v >> (8 * i));
}

uint32_t getU32(const uint8_t* at) {
    return uint32_t(at[0]) | uint32_t(at[1]) << 8 | uint32_t(at[2]) << 16 | uint32_t(at[3]) << 24;
}

void putAddress(std::vector<uint8_t>& out, size_t at, const Address& a) {
    out[at] = 2;  // IPv4, little-endian
    out[at + 1] = 0;
    out[at + 2] = uint8_t(a.port >> 8);  // the port big-endian
    out[at + 3] = uint8_t(a.port);
    for (int i = 0; i < 4; ++i) out[at + 4 + size_t(i)] = uint8_t(a.ip >> (24 - 8 * i));  // network order
    for (size_t i = 8; i < 16; ++i) out[at + i] = 0;
}

Address getAddress(const uint8_t* at) {
    Address a;
    a.port = uint16_t(at[2] << 8 | at[3]);
    a.ip = uint32_t(at[4]) << 24 | uint32_t(at[5]) << 16 | uint32_t(at[6]) << 8 | uint32_t(at[7]);
    return a;
}

std::vector<uint8_t> reliable(uint32_t sequence, const std::vector<uint8_t>& message) {
    std::vector<uint8_t> out(message.size() + 11, 0);
    out[0] = type::kReliable;
    putU32(out, 4, sequence);
    std::copy(message.begin(), message.end(), out.begin() + 8);
    return out;
}

std::vector<uint8_t> numbered(uint8_t t, uint32_t number) {
    std::vector<uint8_t> out(8, 0);
    out[0] = t;
    putU32(out, 4, number);
    return out;
}

std::vector<uint8_t> search(const Nonce& nonce) {
    std::vector<uint8_t> out(9);
    out[0] = type::kSearch;
    std::copy(nonce.begin(), nonce.end(), out.begin() + 1);
    return out;
}

std::vector<uint8_t> searchReply(const GameReply& r) {
    std::vector<uint8_t> out(kReplySize, 0);
    out[0] = type::kSearchReply;
    std::copy(r.nonce.begin(), r.nonce.end(), out.begin() + 1);
    const size_t units = std::min(r.name.size(), kNameUnits - 1);
    for (size_t i = 0; i < units; ++i) {
        out[kNameAt + 2 * i] = uint8_t(r.name[i]);
        out[kNameAt + 2 * i + 1] = uint8_t(r.name[i] >> 8);
    }
    putU32(out, 0x4c, uint32_t(r.players));
    putU32(out, 0x50, uint32_t(r.most));
    putAddress(out, 0x54, r.host);
    return out;
}

std::vector<uint8_t> machine(const MachineNote& m) {
    std::vector<uint8_t> out(kMachineSize, 0);
    out[0] = type::kMachine;
    putU32(out, 4, m.id);
    putU32(out, 8, uint32_t(m.players));
    putAddress(out, 0xc, m.address);
    return out;
}

std::optional<Nonce> readSearch(const std::vector<uint8_t>& d) {
    if (d.size() < 9 || d[0] != type::kSearch) return std::nullopt;
    Nonce n;
    std::copy(d.begin() + 1, d.begin() + 9, n.begin());
    return n;
}

std::optional<GameReply> readSearchReply(const std::vector<uint8_t>& d) {
    if (d.size() < kReplySize || d[0] != type::kSearchReply) return std::nullopt;
    GameReply r;
    std::copy(d.begin() + 1, d.begin() + 9, r.nonce.begin());
    // Up to the terminator; the game always writes one by the 32nd unit.
    for (size_t i = 0; i < kNameUnits - 1; ++i) {
        const char16_t c = char16_t(d[kNameAt + 2 * i] | d[kNameAt + 2 * i + 1] << 8);
        if (c == 0) break;
        r.name.push_back(c);
    }
    r.players = int(getU32(&d[0x4c]));
    r.most = int(getU32(&d[0x50]));
    r.host = getAddress(&d[0x54]);
    return r;
}

std::optional<MachineNote> readMachine(const std::vector<uint8_t>& d, size_t at) {
    if (d.size() < at + kMachineSize || d[at] != type::kMachine) return std::nullopt;
    MachineNote m;
    m.id = getU32(&d[at + 4]);
    m.players = int(getU32(&d[at + 8]));
    m.address = getAddress(&d[at + 0xc]);
    return m;
}

} // namespace net::lan
