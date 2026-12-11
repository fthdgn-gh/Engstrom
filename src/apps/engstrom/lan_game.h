#pragma once

// The LAN game's network on this machine (docs/formats/network.md): the
// search and game sockets, the transport and the session. Made when the
// player enters the LAN menus, gone when they leave them; the front end and a
// LAN race both work through it.

#include "net/lan/lan_session.h"
#include "net/lan/lan_transport.h"
#include "net/udp_socket.h"

#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace engstrom {

class LanGame {
public:
    // The game's ports; others only to run two copies on one machine
    // (--lan-ports, dev builds): each searches towards the other's.
    struct Ports {
        uint16_t search = net::lan::kSearchPort;
        uint16_t game = net::lan::kGamePort;
        uint16_t searchTo = net::lan::kSearchPort;
    };

    // Null, with the reason in `error`, when the network cannot be started
    // (no adapter, a port taken).
    static std::unique_ptr<LanGame> open(const Ports& ports, std::string* error);
    // Gone (the LAN menus left, or the app quit): the others are told.
    ~LanGame() {
        if (transport_) transport_->leave();
    }

    net::lan::LanTransport& transport() { return *transport_; }
    net::lan::LanSession& session() { return *session_; }

    // Once a frame: the network, the session's timers; then its events.
    void update(float seconds) { session_->update(seconds); }
    std::vector<net::lan::SessionEvent> takeEvents() { return session_->takeEvents(); }

private:
    LanGame() = default;
    std::unique_ptr<net::UdpSocket> search_, game_;
    std::unique_ptr<net::lan::LanTransport> transport_;
    std::unique_ptr<net::lan::LanSession> session_;
    std::mt19937 random_{std::random_device{}()};
};

} // namespace engstrom
