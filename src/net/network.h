#pragma once

// The target's network, started the first time it is needed (Winsock, the
// Vita's and the Switch 2's network services); nothing to do elsewhere.

#include <cstdint>
#include <string>

namespace net {

// True once the network can be used; false with the reason in `error`.
bool startNetwork(std::string* error);

// The IPv4 address `host` names (host byte order), 0 when it cannot be
// found, the reason in `error`. Waits for the name server. On the PS5 the
// console's resolver is asked directly: the SDK's getaddrinfo asks it too,
// but found no names (2026-12-20); it neither starts the network first nor
// tells the resolver's error.
uint32_t lookUpIpv4(const std::string& host, std::string* error = nullptr);

// Where a broadcast to the local network goes (host byte order):
// 255.255.255.255, but on the Switch 2 the network's own broadcast address
// (192.168.1.255, say): the console takes packets for the other and the
// network never sees them.
uint32_t broadcastAddress();

// The Switch 2's Wi-Fi sleeps when nothing is sent, and misses broadcasts
// then: the router's address (host byte order), to send to now and then while
// one must be heard. 0 elsewhere (nothing to do), or when not known.
uint32_t stayAwakeAddress();

} // namespace net
