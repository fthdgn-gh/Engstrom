#include "assets/frontend/movie_info.h"

#include "core/byte_reader.h"

#include <cstdint>

namespace assets {

std::optional<MovieInfo> readMovieInfo(const std::vector<uint8_t>& data) {
    if (data.size() < 36 || data[0] != 'B' || data[1] != 'I' || data[2] != 'K') return std::nullopt;
    core::ByteReader r(data, "movie");
    r.u32();  // signature
    r.u32();  // file size - 8
    MovieInfo info;
    info.frames = r.u32();
    r.u32();  // the largest frame
    r.u32();  // the frame count again
    info.width = r.u32();
    info.height = r.u32();
    info.rateNumerator = r.u32();
    info.rateDenominator = r.u32();
    return info;
}

} // namespace assets
