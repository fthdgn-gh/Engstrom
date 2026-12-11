#pragma once

// UDP datagrams for the LAN game (docs/formats/network.md): IPv4 only, as the
// game's own sessions, never blocking. `Datagrams` is what the session code
// talks to, so tests can hand it an in-memory pipe instead of a socket.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace net {

// An IPv4 address and port, both in host byte order (192.168.1.15 is
// 0xc0a8010f).
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;

    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
};

// "192.168.1.15:8667", for the log.
std::string toString(const Address& address);

// The IPv4 address this machine sends from to reach `ip` (the system's route,
// nothing is sent); 0 when there is none.
uint32_t localAddressToward(uint32_t ip);

// 255.255.255.255: every machine on the local network.
constexpr uint32_t kBroadcastIp = 0xffffffffu;

class Datagrams {
public:
    virtual ~Datagrams() = default;
    // Sends one datagram; false when the network refused it.
    virtual bool send(const Address& to, const uint8_t* data, size_t size) = 0;
    // The next datagram waiting, with its sender; false when none is.
    virtual bool receive(Address& from, std::vector<uint8_t>& data) = 0;
};

class UdpSocket : public Datagrams {
public:
    // A socket bound to `port` on every local address (0: any free port);
    // `broadcast` lets it send to kBroadcastIp. Null with the reason in
    // `error` when the network is down or the port is taken.
    static std::unique_ptr<UdpSocket> open(uint16_t port, bool broadcast, std::string* error);
    ~UdpSocket() override;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    bool send(const Address& to, const uint8_t* data, size_t size) override;
    bool receive(Address& from, std::vector<uint8_t>& data) override;
    // The port it is bound to.
    uint16_t port() const { return port_; }

private:
    UdpSocket(intptr_t handle, uint16_t port) : handle_(handle), port_(port) {}
    intptr_t handle_;
    uint16_t port_;
};

} // namespace net
