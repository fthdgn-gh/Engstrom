#include "scene/effects/effect_material.h"

#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/pmd_material.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

namespace scene {

EffectMaterials::EffectMaterials(gfx::Device& device, const std::string& installDir)
    : device_(device), files_(installDir) {
    files_.mount("mesh.dat");
    files_.mount("textures.dat");
}

EffectMaterials::~EffectMaterials() {
    for (auto& [path, tex] : textures_) {
        if (tex.first) device_.destroyTexture(tex.first);
    }
}

gfx::TextureId EffectMaterials::texture(const std::string& path, gfx::Sampler& sampler) {
    const std::string base = assets::textureBaseName(path);
    auto it = textures_.find(base);
    if (it == textures_.end()) {
        std::pair<gfx::TextureId, gfx::Sampler> loaded{0, gfx::Sampler{}};
        auto data = files_.read("textures\\" + base + ".ddt");
        if (!data) data = files_.read(base + ".ddt");
        if (data) {
            const assets::DdtTexture t = assets::parseDdt(*data, base + ".ddt");
            loaded = {uploadTexture(device_, t), samplerFor(t)};
        } else {
            core::logWarning("effect texture not found: " + base);
        }
        it = textures_.emplace(base, loaded).first;
    }
    sampler = it->second.second;
    return it->second.first;
}

const gfx::DrawCall& EffectMaterials::get(const std::string& name) {
    const std::string key = core::toLower(name);
    auto it = materials_.find(key);
    if (it != materials_.end()) return it->second;

    gfx::DrawCall call;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.shading = gfx::Shading::Prelit;                // texture x vertex colour, unlit ...
    call.tint[0] = call.tint[1] = call.tint[2] = 2.0f;  // ... doubled (MODULATE2X)
    call.doubleSided = true;
    if (auto data = files_.read("mats\\" + key + ".pmd")) {
        const assets::PmdMaterial pmd = assets::parsePmd(*data);
        for (const char* slot : {"Alpha Texture", "Alpha Test Texture", "Texture", "Opaque Texture"}) {
            const std::string path = pmd.get(slot);
            if (!path.empty()) {
                call.texture = texture(path, call.sampler);
                break;
            }
        }
        if (pmd.program == "Vert-Col Alpha Test") {
            call.blend = gfx::BlendMode::AlphaTest;
        } else if (pmd.program == "Vert-Col Alpha Blend") {
            if (core::toLower(pmd.get("Additive")) == "true") call.blend = gfx::BlendMode::Additive;
        } else {
            core::logWarning("effect material " + key + ": program " + pmd.program + " drawn as Vert-Col Alpha Blend");
        }
    } else {
        core::logWarning("effect material not found: " + key);
    }
    return materials_[key] = call;
}

} // namespace scene
