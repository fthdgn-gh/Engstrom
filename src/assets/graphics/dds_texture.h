#pragma once

// DirectDraw Surface files, as the game ships them in effects.dat and
// textures.dat: 2D textures and cube maps (the menu scenes' environment maps,
// e.g. garage_env.dds). The formats the game uses: DXT1, DXT3, DXT4/DXT5,
// and 32-bit A8R8G8B8/X8R8G8B8.

#include "assets/graphics/ddt_texture.h"

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct DdsTexture {
    // Dxt1, Dxt3, Dxt5 (DXT4 is DXT5 with premultiplied alpha, used as is),
    // A8R8G8B8 or X8R8G8B8 (stored as B, G, R, A).
    DdtFormat format = DdtFormat::Unsupported;
    uint32_t width = 0;
    uint32_t height = 0;
    // One face for a 2D texture, six for a cube map (+X, -X, +Y, -Y, +Z, -Z),
    // each with its mip levels.
    std::vector<std::vector<DdtLevel>> faces;
    bool isCube() const { return faces.size() == 6; }
};

// Throws core::ParseError on malformed data; unsupported formats give
// format == Unsupported and no faces.
DdsTexture parseDds(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
