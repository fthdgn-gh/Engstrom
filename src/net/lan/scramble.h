#pragma once

// The key stream every datagram on the LAN game's port 8667 is XORed with
// (docs/formats/network.md, "Scrambling"). Applying it twice restores the
// bytes.

#include <cstddef>
#include <cstdint>

namespace net::lan {

inline void scramble(uint8_t* data, size_t size) {
    uint32_t x = 1234;
    for (size_t i = 0; i < size; ++i) {
        x = x * 0xb275du + 0x269ec3u;
        data[i] ^= uint8_t(x);
    }
}

} // namespace net::lan
