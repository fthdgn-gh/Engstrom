#pragma once

// A texture by the base name materials give it: textures\<base>.ddt, else
// <base>.ddt, as the game finds them; then, as the modding tools let an
// added car or logo bring them (docs/port/modding.md), the same names as
// .dds (2D: DXT1, DXT3, DXT5, A8R8G8B8, X8R8G8B8), its sampler the
// default (linear, wrapped).

#include "assets/graphics/ddt_texture.h"

#include <optional>
#include <string>
#include <vector>

namespace core {
class GameFiles;
}

namespace assets {

struct GameTexture {
    DdtTexture texture;
    std::string name;  // the file read, for messages
};

// Null when there is none. Throws core::ParseError on a broken file or a
// .dds the game's formats do not cover.
std::optional<GameTexture> readGameTexture(core::GameFiles& files, const std::string& base);

// A .dds file as a texture the renderer takes. Throws as above.
DdtTexture textureFromDds(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
