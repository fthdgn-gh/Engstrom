#pragma once

// A model of models.dat drawn as it is, outside a track or a car: the menus'
// 3D views (the turntable's disc and neon, the race list's city and route).
// Its nodes' meshes (mesh.dat <mesh>.d8m) with their materials
// (mats\<group>.pmd) and textures. The material programs it knows, as the
// game draws them in a lit 3D view (docs/formats/materials.md): the opaque
// programs (Standard, Specular, SpecMap, Building Opaque) lit and opaque;
// Standard Alpha Test; Standard Alpha Blend and Coloured Spec ABlend lit and
// blended, without depth writes; Unlit Opaque; Unlit ABlend; the sprites,
// two-sided and alpha tested; and as on the tracks Building (the windows),
// Shiny Opaque, AmbientLit, the trees and Anim Alpha-Add. The programs'
// specular terms are not drawn. Anything else is drawn as Standard Opaque,
// with a warning.

#include "assets/car/boh_model.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/track/tree_wind.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace scene {

class PropModel {
public:
    // `files`: the archives to read from (models.dat, mesh.dat, the textures
    // ...), already mounted. Throws std::runtime_error when the model is
    // missing.
    PropModel(gfx::Device& device, core::GameFiles& files, const std::string& name);
    ~PropModel();
    PropModel(const PropModel&) = delete;
    PropModel& operator=(const PropModel&) = delete;

    const std::string& name() const { return name_; }

    // Draws it at `placement`. `tint` multiplies every part's colour (null:
    // none); `mirrored`: the placement flips it (a reflection); `additive`:
    // every part added to what is there, unlit (the neon's glow), or with
    // `lit` its material's lighting kept (the city map's districts).
    void draw(gfx::Device& device, const core::Mat4& placement, const float* tint = nullptr, bool mirrored = false,
              bool additive = false, bool lit = false) const;

    // A node whose name contains `part` (any case): its transform in the
    // model's space. None when no node has it.
    std::optional<core::Mat4> nodeTransform(const std::string& part) const;
    // Hides or shows the meshes of the nodes whose names contain `part` (any
    // case); their children are not affected.
    void setHidden(const std::string& part, bool hidden);
    // Turns the meshes of the nodes whose names contain `part` by `angle`
    // (radians) about their own x axis (a roller); their children are not
    // affected.
    void setSpin(const std::string& part, float angle);
    // The model's extent in its own space (its meshes' vertices).
    core::Vec3 boundsMin() const { return boundsMin_; }
    core::Vec3 boundsMax() const { return boundsMax_; }

private:
    struct Part {
        gfx::DrawCall call;  // its mesh, material and node transform
        size_t node = 0;     // index into nodes_
        // Tree-Standard / Tree-Sprite: its light factors by where it is drawn
        // (scene::TreeWind; no sway: the front end's trees have none).
        std::optional<TreeWind> wind;
    };
    struct Node {
        std::string name;  // lower case
        core::Mat4 transform;
        bool hidden = false;
        float spin = 0;  // about its own x axis
    };
    void addNode(const assets::BohNode& node, const core::Mat4& parent);
    gfx::TextureId texture(const std::string& path, gfx::Sampler& sampler);

    gfx::Device& device_;
    core::GameFiles& files_;
    std::string name_;
    std::vector<Node> nodes_;
    std::vector<Part> parts_;
    std::map<std::string, gfx::TextureId> textures_;  // by base name
    std::map<std::string, gfx::Sampler> samplers_;
    core::Vec3 boundsMin_{1e30f, 1e30f, 1e30f}, boundsMax_{-1e30f, -1e30f, -1e30f};
};

} // namespace scene
