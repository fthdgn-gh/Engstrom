#include "scene/prop_model.h"

#include "assets/graphics/d8m_mesh.h"
#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/pmd_material.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

namespace scene {

namespace {

bool isTrue(const std::string& value) {
    return core::toLower(value) == "true";
}

} // namespace

PropModel::PropModel(gfx::Device& device, core::GameFiles& files, const std::string& name)
    : device_(device), files_(files), name_(name) {
    auto boh = files_.read(core::toLower(name) + ".boh");
    if (!boh) boh = files_.read("models\\" + core::toLower(name) + ".boh");
    if (!boh) throw std::runtime_error("no model " + name + ".boh");
    addNode(assets::parseBoh(*boh, name + ".boh"), core::Mat4::identity());
}

PropModel::~PropModel() {
    for (const Part& p : parts_) device_.destroyMesh(p.call.mesh);
    for (auto& [base, id] : textures_) {
        if (id) device_.destroyTexture(id);
    }
}

void PropModel::addNode(const assets::BohNode& node, const core::Mat4& parent) {
    const core::Mat4 transform = parent * core::Mat4::fromArray(node.matrix);
    const size_t index = nodes_.size();
    nodes_.push_back({core::toLower(node.name), transform, false, 0.0f});
    if (node.type == assets::BohNode::Type::Mesh && !node.isAttachmentPoint()) {
        auto data = files_.read(node.mesh + ".d8m");
        if (!data) data = files_.read("mesh\\" + node.mesh + ".d8m");
        if (data) {
            const assets::D8mMesh mesh = assets::parseD8m(*data, node.mesh + ".d8m");
            for (const assets::D8mGroup& g : mesh.groups) {
                const std::vector<uint16_t> indices = assets::triangleList(mesh, g);
                const std::vector<gfx::Vertex> vertices =
                    convertVertices(g.elements, g.stride, g.vertexCount, g.vertices.data());
                if (indices.empty() || vertices.empty()) continue;
                for (const gfx::Vertex& v : vertices) {
                    const core::Vec3 p = transform.transformPoint({v.position[0], v.position[1], v.position[2]});
                    boundsMin_ = {std::min(boundsMin_.x, p.x), std::min(boundsMin_.y, p.y),
                                  std::min(boundsMin_.z, p.z)};
                    boundsMax_ = {std::max(boundsMax_.x, p.x), std::max(boundsMax_.y, p.y),
                                  std::max(boundsMax_.z, p.z)};
                }
                Part part;
                part.node = index;
                gfx::DrawCall& call = part.call;
                call.mesh = device_.createMesh(vertices, indices);
                call.indexCount = uint32_t(indices.size());
                call.model = transform;
                call.shading = gfx::Shading::Textured;  // lit by the view's atmosphere
                call.blend = gfx::BlendMode::Opaque;
                auto pmdData = files_.read("mats\\" + g.material + ".pmd");
                if (!pmdData) pmdData = files_.read("mesh\\mats\\" + g.material + ".pmd");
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
                    } else if (program != "standard opaque" && program != "specular opaque" &&
                               program != "specmap opaque" && program != "building opaque") {
                        core::logWarning("model " + name_ + ": material " + g.material + " (" + pmd.program +
                                         ") drawn as Standard Opaque");
                    }
                    if (isTrue(pmd.get("Double Sided"))) call.doubleSided = true;
                    call.fog = !isTrue(pmd.get("Disable Fog")) && program != "anim alpha-add";
                } else {
                    core::logWarning("model " + name_ + ": no material " + g.material);
                }
                parts_.push_back(part);
            }
        } else {
            core::logWarning("model " + name_ + ": no mesh " + node.mesh);
        }
    }
    for (const assets::BohNode& child : node.children) addNode(child, transform);
}

gfx::TextureId PropModel::texture(const std::string& path, gfx::Sampler& sampler) {
    const std::string base = assets::textureBaseName(path);
    const auto known = textures_.find(base);
    if (known != textures_.end()) {
        sampler = samplers_[base];
        return known->second;
    }
    gfx::TextureId id = 0;
    auto data = files_.read("textures\\" + base + ".ddt");
    if (!data) data = files_.read(base + ".ddt");
    if (data) {
        const assets::DdtTexture ddt = assets::parseDdt(*data, base + ".ddt");
        id = uploadTexture(device_, ddt);
        samplers_[base] = samplerFor(ddt);
        sampler = samplers_[base];
    } else {
        core::logWarning("model " + name_ + ": no texture " + base);
    }
    return textures_[base] = id;
}

void PropModel::draw(gfx::Device& device, const core::Mat4& placement, const float* tint, bool mirrored,
                     bool additive) const {
    // Opaque parts first, then the blended ones, in the model's order.
    for (int blended = 0; blended < 2; ++blended) {
        for (const Part& p : parts_) {
            const bool isBlended = additive || p.call.blend == gfx::BlendMode::AlphaBlend ||
                                   p.call.blend == gfx::BlendMode::Additive || p.call.blend == gfx::BlendMode::AddOne;
            if (isBlended != (blended == 1) || nodes_[p.node].hidden) continue;
            gfx::DrawCall call = p.call;
            const float spin = nodes_[p.node].spin;
            call.model = spin != 0.0f ? placement * call.model * core::Mat4::rotationX(spin) : placement * call.model;
            call.mirrored = mirrored;
            if (additive) {
                call.blend = gfx::BlendMode::Additive;
                call.shading = gfx::Shading::Unlit;
            }
            if (tint) {
                for (int i = 0; i < 4; ++i) call.tint[i] *= tint[i];
            }
            device.draw(call);
        }
    }
}

std::optional<core::Mat4> PropModel::nodeTransform(const std::string& part) const {
    const std::string wanted = core::toLower(part);
    for (const Node& n : nodes_) {
        if (n.name.find(wanted) != std::string::npos) return n.transform;
    }
    return std::nullopt;
}

void PropModel::setSpin(const std::string& part, float angle) {
    const std::string wanted = core::toLower(part);
    for (Node& n : nodes_) {
        if (n.name.find(wanted) != std::string::npos) n.spin = angle;
    }
}

void PropModel::setHidden(const std::string& part, bool hidden) {
    const std::string wanted = core::toLower(part);
    for (Node& n : nodes_) {
        if (n.name.find(wanted) != std::string::npos) n.hidden = hidden;
    }
}

} // namespace scene
