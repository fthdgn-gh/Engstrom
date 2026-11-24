#pragma once

// The materials of the game's particle effects (effectsdefs' MATERIAL_NAME:
// mesh.dat's mats\<name>.pmd) as a draw call template. The programs they use
// are fixed-function effects (docs/formats/effects.md):
//   Vert-Col Alpha Blend: colour = texture x vertex colour x 2 (MODULATE2X),
//     alpha = texture x vertex alpha, src-alpha blending (Additive = TRUE:
//     added), no depth writes;
//   Vert-Col Alpha Test: the same colour, alpha = the texture's, tested at
//     128, double-sided.
// Others (Fade To Const Colour: the heat haze) are reported and drawn as
// Vert-Col Alpha Blend.

#include "core/game_files.h"
#include "gfx/device.h"

#include <map>
#include <string>

namespace scene {

class EffectMaterials {
public:
    EffectMaterials(gfx::Device& device, const std::string& installDir);
    ~EffectMaterials();
    EffectMaterials(const EffectMaterials&) = delete;
    EffectMaterials& operator=(const EffectMaterials&) = delete;

    // The draw call settings for material `name` (loaded on first use);
    // mesh and index count are left for the caller. A missing material gives
    // an untextured alpha blend.
    const gfx::DrawCall& get(const std::string& name);

    // A texture by path or base name (textures.dat <name>.ddt), loaded once;
    // 0 if missing.
    gfx::TextureId texture(const std::string& path, gfx::Sampler& sampler);

private:
    gfx::Device& device_;
    core::GameFiles files_;
    std::map<std::string, gfx::DrawCall> materials_;
    std::map<std::string, std::pair<gfx::TextureId, gfx::Sampler>> textures_;
};

} // namespace scene
