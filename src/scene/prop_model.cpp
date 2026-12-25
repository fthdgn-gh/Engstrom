#include "scene/prop_model.h"

#include "assets/graphics/d8m_mesh.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace scene {

PropModel::PropModel(gfx::Device& device, core::GameFiles& files, const std::string& name)
    : device_(device), files_(files), name_(name), materials_(device, files, name) {
    auto boh = files_.read(core::toLower(name) + ".boh");
    if (!boh) boh = files_.read("models\\" + core::toLower(name) + ".boh");
    if (!boh) throw std::runtime_error("no model " + name + ".boh");
    addNode(assets::parseBoh(*boh, name + ".boh"), core::Mat4::identity());
}

PropModel::~PropModel() {
    for (const Part& p : parts_) device_.destroyMesh(p.call.mesh);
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
                materials_.apply(g.material, call, part.wind, uint32_t(parts_.size()) + 1u);
                parts_.push_back(part);
            }
        } else {
            core::logWarning("model " + name_ + ": no mesh " + node.mesh);
        }
    }
    for (const assets::BohNode& child : node.children) addNode(child, transform);
}

void PropModel::draw(gfx::Device& device, const core::Mat4& placement, const float* tint, bool mirrored, bool additive,
                     bool lit) const {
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
            if (p.wind) {
                // The object's weights by where it stands, its light from them.
                const std::array<float, 4> w = treeWeights(call.model.transformPoint({0, 0, 0}));
                std::copy(w.begin(), w.end(), call.tree.weights);
                p.wind->light(call.tree.weights, call.tree.diffuse, call.tree.ambient);
            }
            if (additive) {
                call.blend = gfx::BlendMode::Additive;
                if (!lit) call.shading = gfx::Shading::Unlit;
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
