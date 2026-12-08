#pragma once

// Turning parsed game assets into gfx resources: shared by every model the
// scene layer builds (cars, tracks).

#include "assets/graphics/d8m_mesh.h"
#include "assets/graphics/ddt_texture.h"
#include "gfx/device.h"

#include <cstdint>
#include <string>
#include <vector>

namespace scene {

// The texture's Direct3D sampler settings as a gfx::Sampler.
gfx::Sampler samplerFor(const assets::DdtTexture& texture);

// Uploads a parsed texture. Returns 0 (plain white) for unsupported formats.
gfx::TextureId uploadTexture(gfx::Device& device, const assets::DdtTexture& texture);

// Uploads a 2D .dds file of effects.dat (DXT1/3/5 or 32-bit; the effects'
// own textures: noise, cloud shadows). `topLevelOnly`: its first level
// alone, for a sampler without mips. Throws on a file that does not parse;
// returns 0 (plain white) for another format, with a warning.
gfx::TextureId uploadDds(gfx::Device& device, const std::vector<uint8_t>& data, const std::string& name,
                         bool topLevelOnly = false);

// Converts vertices in any of the game's vertex declarations to gfx::Vertex.
// Missing attributes get defaults: normal up, white colour, UV 0.
std::vector<gfx::Vertex> convertVertices(const std::vector<assets::VertexElement>& elements, uint32_t stride,
                                         uint32_t vertexCount, const uint8_t* data);

} // namespace scene
