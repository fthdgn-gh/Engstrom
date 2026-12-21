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
// but found no names (2026-12-20), without starting the network first,
// giving it any time, or telling its error.
uint32_t lookUpIpv4(const std::string& host, std::string* error = nullptr);

} // namespace net
