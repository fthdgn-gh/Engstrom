#include "core/compress.h"

#include <cstdint>
#include <zlib.h>

namespace core {

std::vector<uint8_t> deflate(const std::vector<uint8_t>& data) {
    uLongf size = compressBound(uLong(data.size()));
    std::vector<uint8_t> out(size);
    if (compress2(out.data(), &size, data.data(), uLong(data.size()), Z_BEST_COMPRESSION) != Z_OK) return {};
    out.resize(size);
    return out;
}

std::optional<std::vector<uint8_t>> inflate(const std::vector<uint8_t>& data, size_t size) {
    std::vector<uint8_t> out(size);
    uLongf written = uLongf(size);
    if (uncompress(out.data(), &written, data.data(), uLong(data.size())) != Z_OK || written != size) {
        return std::nullopt;
    }
    return out;
}

} // namespace core
