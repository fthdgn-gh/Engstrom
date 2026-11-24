#pragma once

// .pmd materials (text). Format: docs/formats/materials.md

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct PmdMaterial {
    std::string program;  // "Material Program", e.g. "Standard Opaque"
    // Every "Key = Value" pair, keys as written in the file.
    std::map<std::string, std::string> properties;

    // Value of `key`, or `fallback` when absent.
    std::string get(const std::string& key, const std::string& fallback = {}) const;
    // "R G B" colour (0-255) scaled to 0-1, or `fallback` when absent.
    void colour(const std::string& key, float out[3], const float fallback[3]) const;
};

PmdMaterial parsePmd(const std::vector<uint8_t>& data);

// Base name of a texture path from a material, as stored in the archives:
// "X:\data\cars\350z\textures\BLACK2.ptd" -> "black2".
std::string textureBaseName(const std::string& path);

} // namespace assets
