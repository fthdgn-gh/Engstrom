#pragma once

// A Bink movie's header: its size, frame count and frame rate
// (docs/formats/movies.md).

#include <cstdint>
#include <optional>
#include <vector>

namespace assets {

struct MovieInfo {
    uint32_t frames = 0;
    uint32_t width = 0, height = 0;
    uint32_t rateNumerator = 0, rateDenominator = 1;
    double seconds() const { return rateNumerator ? double(frames) * rateDenominator / rateNumerator : 0.0; }
};

// From the file's first bytes (36 or more); none when it is not a Bink file.
std::optional<MovieInfo> readMovieInfo(const std::vector<uint8_t>& data);

} // namespace assets
