#include "core/png.h"

#include <zlib.h>
#include <cstdint>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

namespace core {

namespace {

void appendU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v >> 24));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}

void appendChunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& data) {
    appendU32(out, uint32_t(data.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    appendU32(out, uint32_t(crc32(0, out.data() + start, uInt(out.size() - start))));
}

} // namespace

bool writePng(const std::string& path, uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba,
              int compression) {
    // Each row is prefixed with filter type 0 (none).
    std::vector<uint8_t> raw;
    raw.reserve(size_t(height) * (width * 4 + 1));
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        const uint8_t* row = rgba.data() + size_t(y) * width * 4;
        raw.insert(raw.end(), row, row + size_t(width) * 4);
    }
    uLongf packedSize = compressBound(uLong(raw.size()));
    std::vector<uint8_t> packed(packedSize);
    if (compress2(packed.data(), &packedSize, raw.data(), uLong(raw.size()), compression) != Z_OK) return false;
    packed.resize(packedSize);

    std::vector<uint8_t> header;
    appendU32(header, width);
    appendU32(header, height);
    header.insert(header.end(), {8, 6, 0, 0, 0});  // 8 bits per channel, RGBA

    std::vector<uint8_t> file = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    appendChunk(file, "IHDR", header);
    appendChunk(file, "IDAT", packed);
    appendChunk(file, "IEND", {});

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    return bool(out);
}

bool readPng(const std::vector<uint8_t>& file, uint32_t& width, uint32_t& height, std::vector<uint8_t>& rgba) {
    static const uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (file.size() < 8 || !std::equal(kSignature, kSignature + 8, file.begin())) return false;
    const auto u32 = [&](size_t at) {
        return uint32_t(file[at]) << 24 | uint32_t(file[at + 1]) << 16 | uint32_t(file[at + 2]) << 8 | file[at + 3];
    };
    uint32_t w = 0, h = 0;
    int channels = 0;
    std::vector<uint8_t> packed;
    for (size_t at = 8; at + 12 <= file.size();) {
        const uint32_t length = u32(at);
        if (at + 12 + length > file.size()) return false;
        const std::string type(reinterpret_cast<const char*>(&file[at + 4]), 4);
        const uint8_t* data = &file[at + 8];
        if (type == "IHDR" && length >= 13) {
            w = u32(at + 8);
            h = u32(at + 12);
            // 8 bits; RGB (2) or RGBA (6); no interlace.
            if (data[8] != 8 || data[12] != 0 || (data[9] != 2 && data[9] != 6)) return false;
            channels = data[9] == 6 ? 4 : 3;
        } else if (type == "IDAT") {
            packed.insert(packed.end(), data, data + length);
        } else if (type == "IEND") {
            break;
        }
        at += 12 + length;
    }
    if (w == 0 || h == 0 || channels == 0 || w > 16384 || h > 16384) return false;
    const size_t stride = size_t(w) * size_t(channels);
    std::vector<uint8_t> raw((stride + 1) * h);
    uLongf rawSize = uLongf(raw.size());
    if (uncompress(raw.data(), &rawSize, packed.data(), uLong(packed.size())) != Z_OK || rawSize != raw.size()) {
        return false;
    }
    // Each row: a filter byte, then the row (filters relative to the row above).
    std::vector<uint8_t> pixels(stride * h);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t filter = raw[y * (stride + 1)];
        const uint8_t* in = &raw[y * (stride + 1) + 1];
        uint8_t* out = &pixels[y * stride];
        const uint8_t* up = y > 0 ? &pixels[(y - 1) * stride] : nullptr;
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= size_t(channels) ? out[x - size_t(channels)] : 0;
            const int b = up ? up[x] : 0;
            const int c = up && x >= size_t(channels) ? up[x - size_t(channels)] : 0;
            int v = in[x];
            switch (filter) {
                case 0:
                    break;
                case 1:
                    v += a;
                    break;
                case 2:
                    v += b;
                    break;
                case 3:
                    v += (a + b) / 2;
                    break;
                case 4: {
                    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
                    v += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
                    break;
                }
                default:
                    return false;
            }
            out[x] = uint8_t(v);
        }
    }
    rgba.resize(size_t(w) * h * 4);
    for (size_t i = 0; i < size_t(w) * h; ++i) {
        for (int k = 0; k < 3; ++k) rgba[i * 4 + size_t(k)] = pixels[i * size_t(channels) + size_t(k)];
        rgba[i * 4 + 3] = channels == 4 ? pixels[i * 4 + 3] : 255;
    }
    width = w;
    height = h;
    return true;
}

} // namespace core
