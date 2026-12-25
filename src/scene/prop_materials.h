#pragma once

// The materials of models.dat's models (mats\<name>.pmd) and their textures,
// put on draw calls: see scene::PropModel for the programs known.

#include "core/game_files.h"
#include "gfx/device.h"
#include "scene/track/tree_wind.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace scene {

class PropMaterials {
public:
    // `files`: the archives, mounted, outliving this. `owner`: named in warnings.
    PropMaterials(gfx::Device& device, core::GameFiles& files, const std::string& owner)
        : device_(device), files_(files), name_(owner) {}
    ~PropMaterials();
    PropMaterials(const PropMaterials&) = delete;
    PropMaterials& operator=(const PropMaterials&) = delete;

    // Sets the call's texture, blending and lighting. A tree gets its `wind`
    // (its light by where it stands), told from the others by `seed`.
    void apply(const std::string& material, gfx::DrawCall& call, std::optional<TreeWind>& wind, uint32_t seed);

private:
    gfx::TextureId texture(const std::string& path, gfx::Sampler& sampler);

    gfx::Device& device_;
    core::GameFiles& files_;
    std::string name_;
    std::map<std::string, gfx::TextureId> textures_;  // by base name
    std::map<std::string, gfx::Sampler> samplers_;
};

} // namespace scene
