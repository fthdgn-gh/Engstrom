#pragma once

// Block-compressed textures (BC1, BC2, BC3: DXT1, DXT3, DXT5) decoded to
// RGBA8 on the CPU, for a backend that cannot sample one as it is: the PS
// Vita's GXM stores compressed textures swizzled, which only works at
// power-of-two sizes (docs/port/architecture.md, "Plan for the smallest
// target").

#include "gfx/device.h"

#include <cstdint>
#include <vector>

namespace gfx {

// One level of `format` (BC1, BC2 or BC3), `width` x `height` pixels, as
// RGBA8 rows top to bottom. Empty if `data` is too short for that size.
std::vector<uint8_t> decodeBlocks(TextureFormat format, uint32_t width, uint32_t height, const uint8_t* data,
                                  size_t size);

} // namespace gfx
