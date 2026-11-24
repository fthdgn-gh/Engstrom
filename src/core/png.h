#pragma once

// Writes 8-bit RGBA images as PNG files (for screenshots and checks).

#include <cstdint>
#include <string>
#include <vector>

namespace core {

// `rgba` holds width * height * 4 bytes, rows top to bottom. `compression`
// is zlib's level: 1 fastest (for recording), 9 smallest. Returns false if
// the file cannot be written.
bool writePng(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba,
              int compression = 6);

} // namespace core
