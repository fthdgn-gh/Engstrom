#pragma once

// .boh model hierarchies. Format: docs/formats/boh-model.md

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct BohNode {
    enum class Type { Mesh = 0, Light = 2 };

    std::string name;
    // 4x4 transform relative to the parent, as stored: translation in
    // elements 3, 7 and 11 (column vectors, row-major storage).
    float matrix[16] = {};
    Type type = Type::Mesh;
    std::string mesh;                           // Mesh nodes: mesh name, or "NONE"
    std::map<std::string, std::string> light;   // Light nodes: LIGHTFLARE_* settings
    std::vector<BohNode> children;

    // "NONE" in any case: the RX-8's wheel nodes and the Golf's decal node
    // say "none".
    bool isAttachmentPoint() const;
};

// Parses a .boh file and returns its root node. Throws core::ParseError.
BohNode parseBoh(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
