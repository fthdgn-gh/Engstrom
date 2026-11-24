#pragma once

// zlib streams for the port's own files (replays). Game archives have their
// own chunked format (core/dat_archive).

#include <cstdint>
#include <optional>
#include <vector>

namespace core {

std::vector<uint8_t> deflate(const std::vector<uint8_t>& data);

// `size`: the inflated size, which the caller stores. Nothing on a bad stream.
std::optional<std::vector<uint8_t>> inflate(const std::vector<uint8_t>& data, size_t size);

} // namespace core
