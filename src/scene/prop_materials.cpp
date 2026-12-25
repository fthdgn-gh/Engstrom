#include "scene/prop_materials.h"

#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/game_texture.h"
#include "assets/graphics/pmd_material.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace scene {

namespace {

bool isTrue(const std::string& value) {
    return core::toLower(value) == "true";
}

} // namespace

PropMaterials::~PropMaterials() {
    for (auto& [base, id] : textures_) {
        if (id) device_.destroyTexture(id);
    }
}

void PropMaterials::apply(const std::string& material, gfx::DrawCall& call, std::optional<TreeWind>& wind,
                          uint32_t seed) {
    auto pmdData = files_.read("mats\\" + material + ".pmd");
    if (!pmdData) pmdData = files_.read("mesh\\mats\\" + material + ".pmd");
    if (pmdData) {
        const assets::PmdMaterial pmd = assets::parsePmd(*pmdData);
        const std::string program = core::toLower(pmd.program);
        const float white[3] = {1, 1, 1};
        pmd.colour("Colour", call.tint, white);
        for (const char* slot : {"Texture", "Opaque Texture", "Alpha Texture", "Alpha Test Texture"}) {
            const std::string path = pmd.get(slot);
            if (!path.empty()) call.texture = texture(path, call.sampler);
        }
        if (program == "standard alpha test") {
            call.blend = gfx::BlendMode::AlphaTest;
        } else if (program == "standard alpha blend") {
            call.blend = gfx::BlendMode::AlphaBlend;
        } else if (program == "unlit opaque") {
            call.shading = gfx::Shading::Unlit;  // (the showrooms' roofs, lamps, sky)
        } else if (program == "unlit ablend") {
            call.blend = gfx::BlendMode::AlphaBlend;
            call.shading = gfx::Shading::Unlit;
        } else if (program == "sprite (unlit)" || program == "sprite (lit)") {
            call.blend = gfx::BlendMode::AlphaTest;
            call.doubleSided = true;
            if (program == "sprite (unlit)") call.shading = gfx::Shading::Unlit;
        } else if (program == "coloured spec ablend") {
            call.blend = gfx::BlendMode::AlphaBlend;
        } else if (program == "building") {
            // Building (0x0a; docs/formats/material-programs.md,
            // "Building"): glass blended over the scene, no depth
            // writes, both colour and opacity by a fresnel between
            // Side and Front: Shiny Opaque's colour, its alpha the
            // Opacity faded to 1 from 0.8 x Fade Start to 0.8 x
            // Fade End of view depth, and 1 where the texture is
            // opaque. Its night effect (no front-end atmosphere
            // has Night) is not drawn.
            const auto number = [&](const char* key) { return std::strtof(pmd.get(key, "0").c_str(), nullptr); };
            call.blend = gfx::BlendMode::AlphaBlend;
            call.lighting = gfx::Lighting::Window;
            call.lightParams[0] = number("Front Fresnel");
            call.lightParams[1] = number("Side Fresnel");
            call.lightParams[2] = number("Opacity");
            call.fade[0] = 0.8f * number("Fade Start");
            call.fade[1] = 0.8f * number("Fade End");
            call.alpha = gfx::WrittenAlpha::Zero;
        } else if (program == "shiny opaque") {
            // As on the tracks: the scene's environment by a fresnel
            // between Side and Front where the texture is clear.
            call.lighting = gfx::Lighting::Shiny;
            call.lightParams[0] = std::strtof(pmd.get("Front Fresnel", "0").c_str(), nullptr);
            call.lightParams[1] = std::strtof(pmd.get("Side Fresnel", "0").c_str(), nullptr);
        } else if (program == "ambientlit") {
            // As on the tracks: 2 x texture x saturate(ambient x
            // Ambient 4x Mult / 64), alpha-tested, both sides.
            call.blend = gfx::BlendMode::AlphaTest;
            call.doubleSided = true;
            call.lighting = gfx::Lighting::Ambient;
            float mult[3] = {0, 0, 0};
            const float none[3] = {0, 0, 0};
            pmd.colour("Ambient 4x Mult", mult, none);
            for (int c = 0; c < 3; ++c) call.lightParams[c] = mult[c] * 255.0f / 64.0f;
        } else if (program == "tree-standard" || program == "tree-sprite") {
            // As on the tracks (scene::TreeWind, gfx::Shading::Tree):
            // lit by the object's factors, alpha-tested, both sides.
            call.blend = gfx::BlendMode::AlphaTest;
            call.doubleSided = true;
            call.shading = gfx::Shading::Tree;
            call.tree.sprite = program == "tree-sprite";
            TreeWind::Properties p{};
            const float grey[3] = {128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f};
            pmd.colour("Diffuse 2x Min", p.diffuseMin, grey);
            pmd.colour("Diffuse 2x Max", p.diffuseMax, grey);
            pmd.colour("Ambient 4x Min", p.ambientMin, grey);
            pmd.colour("Ambient 4x Max", p.ambientMax, grey);
            const auto number = [&](const char* key) { return std::strtof(pmd.get(key, "0").c_str(), nullptr); };
            p.minXZ = number("Min XZ Magnitude");
            p.maxXZ = number("Max XZ Magnitude");
            p.minY = number("Min Y Magnitude");
            p.maxY = number("Max Y Magnitude");
            p.minSpeed = number("Min Speed");
            p.maxSpeed = number("Max Speed");
            wind = TreeWind::make(p, seed);
        } else if (program == "anim alpha-add") {
            // As on the tracks (docs/formats/material-programs.md,
            // "Track programs"): added ONE, ONE, both sides,
            // unfogged. The props' are single cells (the garage's
            // glow: 1 x 1, FPS 0); a sheet shows its first cell.
            call.blend = gfx::BlendMode::AddOne;
            call.shading = gfx::Shading::Unlit;
            call.doubleSided = true;
            const float cx = std::max(1.0f, std::strtof(pmd.get("X-Cells", "1").c_str(), nullptr));
            const float cy = std::max(1.0f, std::strtof(pmd.get("Y-Cells", "1").c_str(), nullptr));
            call.uvScale[0] = 1.0f / std::trunc(cx);
            call.uvScale[1] = 1.0f / std::trunc(cy);
        } else if (program != "standard opaque" && program != "specular opaque" && program != "specmap opaque" &&
                   program != "building opaque") {
            core::logWarning("model " + name_ + ": material " + material + " (" + pmd.program +
                             ") drawn as Standard Opaque");
        }
        if (isTrue(pmd.get("Double Sided"))) call.doubleSided = true;
        call.fog = !isTrue(pmd.get("Disable Fog")) && program != "anim alpha-add";
    } else {
        core::logWarning("model " + name_ + ": no material " + material);
    }
}

gfx::TextureId PropMaterials::texture(const std::string& path, gfx::Sampler& sampler) {
    const std::string base = assets::textureBaseName(path);
    const auto known = textures_.find(base);
    if (known != textures_.end()) {
        sampler = samplers_[base];
        return known->second;
    }
    gfx::TextureId id = 0;
    if (const auto t = assets::readGameTexture(files_, base)) {
        id = uploadTexture(device_, t->texture);
        samplers_[base] = samplerFor(t->texture);
        sampler = samplers_[base];
    } else {
        core::logWarning("model " + name_ + ": no texture " + base);
    }
    return textures_[base] = id;
}

} // namespace scene
