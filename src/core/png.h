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

// Reads a PNG the port ships (8-bit RGBA or RGB, not interlaced) into RGBA,
// rows top to bottom. False (and nothing set) for anything else.
bool readPng(const std::vector<uint8_t>& file, uint32_t& width, uint32_t& height, std::vector<uint8_t>& rgba);

} // namespace core
