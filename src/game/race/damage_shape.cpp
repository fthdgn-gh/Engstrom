#include "game/race/damage_shape.h"

#include "assets/car/boh_model.h"
#include "assets/car/car_defs.h"
#include "assets/car/car_tool_settings.h"
#include "assets/graphics/d8m_mesh.h"
#include "core/log.h"
#include "core/text.h"

#include <exception>

namespace game {

namespace {

// A mesh's every vertex (all its groups, LODs included, as the deformer
// walks them), moved by `offset`.
std::vector<core::Vec3> meshPoints(core::GameFiles& files, const std::string& meshName, core::Vec3 offset) {
    const std::string lower = core::toLower(meshName);
    auto data = files.read("mesh\\" + lower + ".d8m");
    if (!data) data = files.read(lower + ".d8m");
    std::vector<core::Vec3> out;
    if (!data || data->empty()) return out;
    try {
        const assets::D8mMesh mesh = assets::parseD8m(*data, meshName);
        for (const assets::D8mGroup& g : mesh.groups) {
            const std::vector<float> p = assets::groupPositions(g);
            for (size_t i = 0; i + 2 < p.size(); i += 3)
                out.push_back({p[i] + offset.x, p[i + 1] + offset.y, p[i + 2] + offset.z});
        }
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    return out;
}

struct Walk {
    core::GameFiles& files;
    const assets::CarDef* def;
    DamageShape& shape;

    std::string standard(const std::string& slot) const {
        if (!def) return {};
        const auto it = def->standardParts.find(slot);
        if (it == def->standardParts.end() || core::toLower(it->second) == "none") return {};
        return it->second;
    }

    void add(int part, const std::string& mesh, core::Vec3 at) {
        if (mesh.empty()) return;
        shape.meshes.push_back({part, meshPoints(files, mesh, at)});
    }

    void node(const assets::BohNode& n, const core::Mat4& parent) {
        const core::Mat4 transform = parent * core::Mat4::fromArray(n.matrix);
        // The node's translation, no rotation, as the deformer takes it.
        const core::Vec3 at{transform.m[3], transform.m[7], transform.m[11]};
        const std::string name = core::toLower(n.name);
        const auto endsWith = [&](const std::string& tail) {
            return name.size() >= tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
        };
        if (n.type == assets::BohNode::Type::Mesh) {
            // The car model's node setup: the chassis, the
            // bumpers, the bonnet, the skirts and the sponsor decal.
            if (n.isAttachmentPoint()) {
                const int slot = n.name == "FBUMP"      ? 0
                                 : n.name == "RBUMP"    ? 1
                                 : n.name == "BONNET"   ? 2
                                 : n.name == "SSKIRT_L" ? 3
                                 : n.name == "SSKIRT_R" ? 4
                                                        : -1;
                if (slot >= 0) {
                    shape.partNode[size_t(slot)] = true;
                    shape.partOrigin[size_t(slot)] = at;
                }
                if (n.name == "FBUMP") {
                    shape.front = true;
                    add(DamageShape::FrontBumper, standard("FBUMP"), at);
                } else if (n.name == "RBUMP") {
                    shape.rear = true;
                    add(DamageShape::RearBumper, standard("RBUMP"), at);
                } else if (n.name == "BONNET") {
                    shape.bonnet = true;
                    add(DamageShape::Bonnet, standard("BONNET"), at);
                } else if (n.name == "SSKIRT_L" || n.name == "SSKIRT_R") {
                    const std::string skirt = standard("SKIRT");
                    const auto part = n.name == "SSKIRT_L" ? DamageShape::SkirtLeft : DamageShape::SkirtRight;
                    if (!skirt.empty()) add(part, skirt + n.name.substr(6), at);
                }
            } else if (endsWith("_chass") || endsWith("_spons")) {
                add(DamageShape::Other, n.mesh, at);
            }
        }
        for (const assets::BohNode& child : n.children) node(child, transform);
    }
};

} // namespace

DamageShape loadDamageShape(core::GameFiles& files, const std::string& car) {
    DamageShape shape;
    const std::string lower = core::toLower(car);
    assets::CarDefs defs;
    if (auto loaded = assets::loadCarDefs(files)) defs = std::move(*loaded);
    const std::string modelName = "models\\" + lower + "_stock.boh";
    const auto data = files.read(modelName);
    if (!data) return shape;
    try {
        const assets::BohNode root = assets::parseBoh(*data, modelName);
        Walk walk{files, defs.find(lower), shape};
        walk.node(root, core::Mat4::identity());
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    return shape;
}

} // namespace game
