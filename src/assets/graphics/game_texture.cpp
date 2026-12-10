#include "assets/graphics/game_texture.h"

#include "assets/graphics/dds_texture.h"
#include "core/byte_reader.h"
#include "core/game_files.h"

namespace assets {

std::optional<GameTexture> readGameTexture(core::GameFiles& files, const std::string& base) {
    for (const std::string& name : {"textures\\" + base + ".ddt", base + ".ddt"}) {
        if (auto data = files.read(name)) return GameTexture{parseDdt(*data, name), name};
    }
    for (const std::string& name : {"textures\\" + base + ".dds", base + ".dds"}) {
        if (const auto data = files.read(name)) return GameTexture{textureFromDds(*data, name), name};
    }
    return std::nullopt;
}

DdtTexture textureFromDds(const std::vector<uint8_t>& data, const std::string& name) {
    DdsTexture dds = parseDds(data, name);
    if (dds.faces.size() != 1 || dds.faces[0].empty())
        throw core::ParseError(name + ": not a 2D texture the game reads");
    DdtTexture t;  // (the sampler's defaults: linear, wrapped)
    t.format = dds.format;
    t.width = dds.width;
    t.height = dds.height;
    t.levels = std::move(dds.faces[0]);
    return t;
}

} // namespace assets
