#pragma once

// The target's network, started the first time it is needed (Winsock, the
// Vita's and the Switch 2's network services); nothing to do elsewhere.

#include <string>

namespace net {

// True once the network can be used; false with the reason in `error`.
bool startNetwork(std::string* error);

} // namespace net
