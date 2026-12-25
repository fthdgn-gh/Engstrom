#include "scene/car/car_model.h"

#include "assets/car/car_tool_settings.h"
#include "assets/graphics/d8m_mesh.h"
#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/game_texture.h"
#include "assets/graphics/pmd_material.h"
#include "core/fast_rand.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace scene {

namespace {

// The car's own archive: cars/<car>.dat, or the menus' copy.
std::string ownArchive(const std::string& car, bool menuCopy) {
    return "cars/" + car + (menuCopy ? "_ui" : "") + ".dat";
}

// Guesses how a material blends from its program name and flags. The game
// presumably maps its 36 programs to shaders in code we have not read yet;
// this is close enough to judge the models (docs/formats/materials.md).
gfx::BlendMode blendModeFor(const assets::PmdMaterial& m) {
    const std::string program = core::toLower(m.program);
    auto has = [&](const char* s) { return program.find(s) != std::string::npos; };
    if (core::toLower(m.get("Additive")) == "true" || has("alpha-add") || has("additive")) {
        return gfx::BlendMode::Additive;
    }
    if (has("ablend") || has("alpha blend") || has("glass")) return gfx::BlendMode::AlphaBlend;
    if (has("alpha test") || has("atest") || has("tree") || has("sprite")) return gfx::BlendMode::AlphaTest;
    if (!m.get("Alpha Test Texture").empty()) return gfx::BlendMode::AlphaTest;
    if (!m.get("Alpha Texture").empty()) return gfx::BlendMode::AlphaBlend;
    return gfx::BlendMode::Opaque;
}

} // namespace

std::string CarModel::paintedAs(const std::string& material) const {
    // A part's primer (its own car's, or a borrowed car's, or the borrowed
    // car's paint): the car's paint.
    if (!partMesh_) return material;
    const std::string lower = core::toLower(material);
    return std::find(primers_.begin(), primers_.end(), lower) != primers_.end() ? car_ + "_body" : material;
}

std::vector<assets::Paint> loadPaints(const std::string& installDir) {
    try {
        core::GameFiles files(installDir);
        files.mount("scripts.dat");
        if (auto data = assets::readCarDefsText(files)) return assets::parseCarDefs(*data).paints;
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    return {};
}

std::shared_ptr<const core::ArchiveContents> CarModel::readAhead(const std::string& installDir, const std::string& car,
                                                                 bool menuCopy) {
    core::GameFiles files(installDir);
    auto own = files.readAhead(ownArchive(core::toLower(car), menuCopy));
    // No menus' copy (a car cut before it had one): the car itself.
    if (!own && menuCopy) own = files.readAhead(ownArchive(core::toLower(car), false));
    return own;
}

CarModel::CarModel(gfx::Device& device, const std::string& installDir, const std::string& car,
                   const assets::Paint* paint, const assets::CarLook* look, bool menuCopy,
                   std::shared_ptr<const core::ArchiveContents> own, CarModel* previous)
    : device_(device),
      files_(installDir),
      car_(core::toLower(car)),
      paint_(paint),
      previous_(previous && previous->car_ == core::toLower(car) ? previous : nullptr) {
    static core::Section& building = core::section("load: a car model");
    const core::SectionTimer timer(building);
    // Later mounts are searched first: the car's own archive wins.
    for (const char* archive :
         {"effects.dat", "scripts.dat", "textures.dat", "cartextures.dat", "mesh.dat", "carmesh.dat"}) {
        files_.mount(archive);
    }
    if (look) look_ = *look;

    if (previous_) {
        // (a vector moved keeps its elements where they were)
        carDefs_ = std::move(previous_->carDefs_);
        previous_->definition_ = nullptr;
        definition_ = carDefs_.find(car_);
    } else if (auto defs = assets::loadCarDefs(files_)) {
        carDefs_ = std::move(*defs);
        definition_ = carDefs_.find(car_);
    }
    if (!definition_) core::logWarning("cardefs.txt has no entry for " + car_ + "; no stock parts");
    // The cars it borrows from, under its own archive (searched after it).
    if (definition_) {
        for (const std::string& other : definition_->borrow) {
            try {
                files_.mount(ownArchive(core::toLower(other), false));
            } catch (const std::exception& e) {
                core::logWarning(car_ + ": BORROW " + other + ": " + e.what());
            }
        }
    }
    // A borrowed part's primer or paint takes this car's paint, as its own
    // primer does.
    primers_ = {car_ + "_primer"};
    if (definition_) {
        for (const std::string& other : definition_->borrow) {
            primers_.push_back(core::toLower(other) + "_primer");
            primers_.push_back(core::toLower(other) + "_body");
        }
    }
    // Its own archive, searched first; the menus' copy, else (a car cut
    // before it had one) the car itself.
    try {
        files_.mount(ownArchive(car_, menuCopy), std::move(own));
    } catch (const std::exception&) {
        if (!menuCopy) throw;
        files_.mount(ownArchive(car_, false));
    }

    const std::string modelName = "models\\" + car_ + "_stock.boh";
    auto data = files_.read(modelName);
    if (!data) throw std::runtime_error("cars/" + car_ + ".dat has no " + modelName);
    const assets::BohNode root = assets::parseBoh(*data, modelName);
    addNode(root, core::Mat4::identity());
    addExhaustFlames();

    {
        // Opaque first, blended after; each call keeps its detail range.
        std::vector<size_t> order(drawCalls_.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        auto late = [](gfx::BlendMode m) { return m == gfx::BlendMode::AlphaBlend || m == gfx::BlendMode::Additive; };
        std::stable_sort(order.begin(), order.end(),
                         [&](size_t a, size_t b) { return !late(drawCalls_[a].blend) && late(drawCalls_[b].blend); });
        std::vector<gfx::DrawCall> calls;
        std::vector<LodRange> lods;
        calls.reserve(order.size());
        lods.reserve(order.size());
        for (size_t i : order) {
            calls.push_back(drawCalls_[i]);
            lods.push_back(lods_[i]);
        }
        drawCalls_ = std::move(calls);
        lods_ = std::move(lods);
    }
    // The wheels' draw calls, found by their meshes now the order is final.
    for (WheelPart& wheel : wheels_) {
        for (size_t i = 0; i < drawCalls_.size(); ++i) {
            if (std::find(meshes_.begin() + std::ptrdiff_t(wheel.firstMesh),
                          meshes_.begin() + std::ptrdiff_t(wheel.endMesh),
                          drawCalls_[i].mesh) != meshes_.begin() + std::ptrdiff_t(wheel.endMesh)) {
                wheel.calls.push_back(i);
            }
        }
    }
    for (LoosePart& part : looseParts_) {
        for (size_t i = 0; i < drawCalls_.size(); ++i) {
            if (std::find(meshes_.begin() + std::ptrdiff_t(part.firstMesh),
                          meshes_.begin() + std::ptrdiff_t(part.endMesh),
                          drawCalls_[i].mesh) != meshes_.begin() + std::ptrdiff_t(part.endMesh)) {
                part.calls.push_back(i);
                part.rest.push_back(drawCalls_[i].model);
            }
        }
    }
    for (int light = 0; light < 3; ++light) {
        for (size_t i = 0; i < drawCalls_.size(); ++i) {
            const auto& meshes = lightMeshes_[light];
            if (std::find(meshes.begin(), meshes.end(), drawCalls_[i].mesh) != meshes.end())
                lightCalls_[light].push_back(i);
        }
    }
    // The lamps lie 0.25 to 0.5 cm off the panel under them and have no
    // Z-Bias; the panel may have one (0.4, 0.9), which covered them from a
    // few metres away. They get the car's largest.
    float largestBias = 0.0f;
    for (const gfx::DrawCall& call : drawCalls_) largestBias = std::max(largestBias, call.depthBias);
    for (const auto& calls : lightCalls_) {
        for (size_t i : calls) drawCalls_[i].depthBias = largestBias;
    }
    lamp_.assign(drawCalls_.size(), false);
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        const auto& full = fullLightMeshes_;
        lamp_[i] = std::find(full.begin(), full.end(), drawCalls_[i].mesh) != full.end();
    }
    if (previous_) {
        // The previous model's leftovers, this model's spares (its own
        // spares go with it).
        for (const auto& [key, mesh] : previous_->fileMeshes_) {
            auto& old = previous_->meshes_;
            old.erase(std::remove(old.begin(), old.end(), mesh), old.end());
            spareMeshes_.emplace(key, mesh);
        }
        previous_->fileMeshes_.clear();
        spareTextures_ = std::move(previous_->textures_);
        previous_->textures_.clear();
    }
    previous_ = nullptr;
    setLights(false, false, false);  // as the game loads a car
    setPlacement(core::Mat4::identity());
    core::logDiagnostic("car " + car_ + ": " + std::to_string(drawCalls_.size()) + " draw calls, " +
                        std::to_string(materials_.size()) + " materials, " + std::to_string(textures_.size()) +
                        " textures, " + std::to_string(lightCalls_[0].size()) + "/" +
                        std::to_string(lightCalls_[1].size()) + "/" + std::to_string(lightCalls_[2].size()) +
                        " brake/reverse/lights-on draw calls");
}

CarModel::~CarModel() {
    for (gfx::MeshId mesh : meshes_) device_.destroyMesh(mesh);
    for (const auto& [key, mesh] : spareMeshes_) device_.destroyMesh(mesh);
    for (auto* list : {&textures_, &spareTextures_}) {
        for (auto& [name, tex] : *list) {
            if (tex.first) device_.destroyTexture(tex.first);
        }
    }
}

float CarModel::detailScale(float s, float lodFactor) {
    const float t = std::clamp((s - 0.5f) * (2.0f / 3.0f), 0.0f, 1.0f);
    return (1.0f - 0.9f * t) * lodFactor;
}

bool CarModel::shownAt(size_t i, const core::Mat4& model) const {
    const LodRange& lod = lods_[i];
    if (!lod.ranged) return true;
    if (!detailView_) return lod.minSq <= 0.0f;
    const core::Vec3 d{model.m[3] - detailEye_.x, model.m[7] - detailEye_.y, model.m[11] - detailEye_.z};
    const float d2 = detailScale_ * (d.x * d.x + d.y * d.y + d.z * d.z);
    return lod.minSq <= d2 && d2 < lod.maxSq;
}

void CarModel::draw(gfx::Device& device) const {
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (i < hidden_.size() && hidden_[i]) continue;
        gfx::DrawCall call = drawCalls_[i];
        call.model = placement_ * call.model;
        if (!shownAt(i, call.model)) continue;
        if (!lamp_[i]) call.lightScale = lightLevel_;
        device.draw(call);
    }
}

void CarModel::drawGhost(gfx::Device& device, gfx::TextureId tint, const float colour[3], float opacity) const {
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        // (The decals lie on parts drawn already; the lamps' lit meshes on theirs.)
        const gfx::DrawCall& part = drawCalls_[i];
        if ((i < hidden_.size() && hidden_[i]) || lamp_[i] || part.blend != gfx::BlendMode::Opaque) continue;
        gfx::DrawCall call;
        call.mesh = part.mesh;
        call.firstIndex = part.firstIndex;
        call.indexCount = part.indexCount;
        call.mirrored = part.mirrored;
        call.model = placement_ * part.model;
        if (!shownAt(i, call.model)) continue;
        call.blend = gfx::BlendMode::AlphaBlend;
        call.shading = gfx::Shading::Unlit;
        for (int c = 0; c < 3; ++c) call.tint[c] = colour[c];
        call.tint[3] = opacity * 0.4f;
        device.draw(call);
        call.shading = gfx::Shading::Glass;
        call.texture = tint;
        call.glass.frontFresnel = 0.0f;
        call.glass.sideFresnel = opacity;
        device.draw(call);
    }
}

void CarModel::drawSilhouette(gfx::Device& device) const {
    for (gfx::DrawCall call : casterCalls_) {
        call.model = placement_ * call.model;
        device.draw(call);
    }
}

void CarModel::enableDents(const std::function<int(core::Vec3)>& cellOf) {
    for (DentMesh& d : dentMeshes_) {
        d.byCell.assign(256, {});
        for (uint32_t i = 0; i < d.made.size(); ++i) {
            const float* p = d.made[i].position;
            const int cell = cellOf({p[0] + d.offset.x, p[1] + d.offset.y, p[2] + d.offset.z});
            if (cell >= 0 && cell < 256) d.byCell[size_t(cell)].push_back(i);
        }
    }
}

void CarModel::dent(int cell, core::Vec3 direction, float amount, float total) {
    // docs/formats/damage.md, "Dents": each vertex's damage byte (alpha)
    // takes the bits of total x 15 (truncated) when it is below it (the paint
    // and the glass show their scratches by it); a weighted vertex moves by
    // its weight (blue) x
    // the amount, the others by the amount; each axis by a random share of
    // the direction, the normal tipped by up to 0.025 in x and y. The
    // numbers come from the effects' generator seeded by where the vertex
    // is now, so the same vertex dents the same way.
    if (cell < 0 || cell >= 256 || amount <= 0.0f) return;
    const uint8_t damage = uint8_t(std::clamp(int(total * 15.0f), 0, 255));
    for (DentMesh& d : dentMeshes_) {
        if (d.byCell.empty()) continue;
        for (uint32_t i : d.byCell[size_t(cell)]) {
            gfx::Vertex& v = d.vertices[i];
            float w = amount;
            if (d.weighted) {
                if (v.colour[3] < damage) v.colour[3] |= damage;
                if (v.colour[2] == 0) continue;
                w = float(v.colour[2]) / 255.0f * amount;
            }
            core::FastRand random(
                uint32_t(int32_t(std::nearbyint((v.position[0] + v.position[1] + v.position[2]) * 0.1f))));
            v.normal[0] += (random.next() - 0.5f) * 0.05f;
            v.normal[1] += (random.next() - 0.5f) * 0.05f;
            const float length =
                std::sqrt(v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] + v.normal[2] * v.normal[2]);
            for (float& n : v.normal) n /= length + 1.1920929e-7f;
            v.position[0] += random.next() * direction.x * w;
            v.position[1] += random.next() * direction.y * w;
            v.position[2] += random.next() * direction.z * w;
            d.dirty = true;
        }
    }
}

void CarModel::flushDents() {
    for (DentMesh& d : dentMeshes_) {
        if (!d.dirty) continue;
        d.dirty = false;
        const gfx::MeshId mesh = device_.createMesh(d.vertices, d.indices);
        for (gfx::DrawCall& call : drawCalls_) {
            if (call.mesh == d.mesh) call.mesh = mesh;
        }
        std::replace(meshes_.begin(), meshes_.end(), d.mesh, mesh);
        // A dented mesh is no longer its file's: no later model takes it.
        for (auto it = fileMeshes_.begin(); it != fileMeshes_.end();) {
            it = it->second == d.mesh ? fileMeshes_.erase(it) : std::next(it);
        }
        device_.destroyMesh(d.mesh);
        d.mesh = mesh;
    }
}

void CarModel::repairDents() {
    for (DentMesh& d : dentMeshes_) {
        if (d.vertices.size() == d.made.size() && !d.made.empty()) {
            d.vertices = d.made;
            d.dirty = true;
        }
    }
    flushDents();
}

void CarModel::drawReflection(gfx::Device& device, const core::Mat4& mirror) const {
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (i < hidden_.size() && hidden_[i]) continue;
        gfx::DrawCall call = drawCalls_[i];
        if (!shownAt(i, placement_ * call.model)) continue;
        call.model = mirror * placement_ * call.model;
        call.mirrored = !call.mirrored;
        device.draw(call);
    }
}

void CarModel::setLights(bool brake, bool reverse, bool headlights) {
    hidden_.assign(drawCalls_.size(), false);
    const bool on[3] = {brake, reverse, headlights};
    for (int light = 0; light < 3; ++light) {
        lightsOn_[light] = on[light];
        for (size_t i : lightCalls_[light]) hidden_[i] = !on[light];
    }
}

void CarModel::setWheelPose(int slot, float lift, float steer, float roll) {
    if (slot < 0 || slot > 3) return;
    const WheelPart& wheel = wheels_[slot];
    const core::Vec3 centre = wheel.rest + core::Vec3{0, lift, 0};
    // The right wheels are turned round, so their x axis runs backwards.
    const core::Mat4 model = core::Mat4::translation(centre) * core::Mat4::rotationY(steer) * wheel.rotation *
                             core::Mat4::rotationX(wheel.right ? -roll : roll);
    for (size_t i : wheel.calls) drawCalls_[i].model = model;
}

void CarModel::setPlacement(const core::Mat4& placement) {
    placement_ = placement;
    placedMin_ = {1e30f, 1e30f, 1e30f};
    placedMax_ = {-1e30f, -1e30f, -1e30f};
    for (int i = 0; i < 8; ++i) {
        const core::Vec3 corner = {i & 1 ? boundsMax_.x : boundsMin_.x, i & 2 ? boundsMax_.y : boundsMin_.y,
                                   i & 4 ? boundsMax_.z : boundsMin_.z};
        const core::Vec3 p = placement.transformPoint(corner);
        placedMin_ = {std::min(placedMin_.x, p.x), std::min(placedMin_.y, p.y), std::min(placedMin_.z, p.z)};
        placedMax_ = {std::max(placedMax_.x, p.x), std::max(placedMax_.y, p.y), std::max(placedMax_.z, p.z)};
    }
}

void CarModel::addNode(const assets::BohNode& node, const core::Mat4& parent) {
    core::Mat4 local = core::Mat4::fromArray(node.matrix);
    // The ride height drops the chassis, and every part on it, by
    // MAXDROPHEIGHT x the look's height (its translation set to (0, -drop,
    // 0), each frame); the wheels hang from the root and stay.
    const std::string lowerName = core::toLower(node.name);
    if (look_ && definition_ && lowerName.size() > 6 && lowerName.compare(lowerName.size() - 6, 6, "_chass") == 0) {
        local.m[3] = 0.0f;
        local.m[7] = -definition_->maxDropHeight * look_->rideHeight;
        local.m[11] = 0.0f;
    }
    const core::Mat4 transform = parent * local;
    // The parts that hang loose when damaged: their whole subtree turns.
    const int loose = !node.isAttachmentPoint() || node.type != assets::BohNode::Type::Mesh ? -1
                      : node.name == "FBUMP"                                                ? 0
                      : node.name == "RBUMP"                                                ? 1
                      : node.name == "BONNET"                                               ? 2
                      : node.name == "SSKIRT_L"                                             ? 3
                      : node.name == "SSKIRT_R"                                             ? 4
                                                                                            : -1;
    if (loose >= 0) {
        looseParts_[loose].node = transform;
        looseParts_[loose].toNode = core::affineInverse(transform);
        looseParts_[loose].firstMesh = meshes_.size();
    }
    if (node.type == assets::BohNode::Type::Mesh) {
        if (node.isAttachmentPoint()) {
            addAttachment(node.name, transform);
        } else {
            const size_t first = meshes_.size();
            const std::string name = core::toLower(node.name);
            const auto endsWith = [&](const std::string& tail) {
                return name.size() >= tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
            };
            // The chassis dents by its vertices' weights, the sponsor decal fully.
            dentRole_ = endsWith("_chass")   ? DentRole::Weighted
                        : endsWith("_spons") ? DentRole::Unweighted
                                             : DentRole::None;
            addMesh(node.mesh, transform);
            dentRole_ = DentRole::None;
            const int light = endsWith("_brklight") ? 0 : endsWith("_revlight") ? 1 : endsWith("lightson") ? 2 : -1;
            for (size_t i = first; light >= 0 && i < meshes_.size(); ++i) lightMeshes_[light].push_back(meshes_[i]);
            // Nodes the game leaves at full light by day: the lamps and the
            // sponsor decal (setLightLevel).
            if (light >= 0 || endsWith("_spons"))
                for (size_t i = first; i < meshes_.size(); ++i) fullLightMeshes_.push_back(meshes_[i]);
        }
    } else if (node.type == assets::BohNode::Type::Light) {
        addFlareNode(node, transform);
    }
    for (const assets::BohNode& child : node.children) addNode(child, transform);
    if (loose >= 0) looseParts_[loose].endMesh = meshes_.size();
}

void CarModel::setLoosePart(int part, core::Vec3 angles) {
    if (part < 0 || part >= 5) return;
    const LoosePart& p = looseParts_[part];
    if (p.calls.empty()) return;
    // Right-handed turns about the node's axes, X then Y then Z.
    const float cz = std::cos(angles.z), sz = std::sin(angles.z);
    const core::Mat4 rz = {{cz, -sz, 0, 0, sz, cz, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    const core::Mat4 turn = p.node * core::Mat4::rotationX(angles.x) * core::Mat4::rotationY(angles.y) * rz * p.toNode;
    for (size_t k = 0; k < p.calls.size(); ++k) drawCalls_[p.calls[k]].model = turn * p.rest[k];
}

void CarModel::addFlareNode(const assets::BohNode& node, const core::Mat4& transform) {
    // The game finds a car's flares by name; every stock .boh has
    // these four and no others.
    const std::string name = core::toLower(node.name);
    FlareNode flare;
    if (name.find("_hlighton_") != std::string::npos) {
        flare.light = Light::Headlights;
    } else if (name.find("_rbrklighton_") != std::string::npos) {
        flare.light = Light::Brake;
    } else {
        core::logWarning(car_ + ": light node " + node.name + " is not a head- or brake light; skipped");
        return;
    }
    flare.keys = node.light;
    flare.local = transform;
    // Headlights (texture car_flare01) are turned -5 degrees about their own
    // X axis, which tilts the beam:
    // Y' = c Y - s Z, Z' = s Y + c Z.
    const auto texture = node.light.find("LIGHTFLARE");
    if (texture != node.light.end() && core::toLower(texture->second) == "car_flare01") {
        const float a = -0.0872665f, c = std::cos(a), s = std::sin(a);
        float* m = flare.local.m;
        for (int row = 0; row < 3; ++row) {
            const float y = m[row * 4 + 1], z = m[row * 4 + 2];
            m[row * 4 + 1] = c * y - s * z;
            m[row * 4 + 2] = s * y + c * z;
        }
    }
    flareNodes_.push_back(std::move(flare));
}

void CarModel::addExhaustFlames() {
    // The game loads exhaust_flame with the car's effects and puts an
    // instance under each exhaust node. Kept out of the model's own draw
    // calls and bounds.
    for (int e = 0; e < 2; ++e) {
        if (!exhausts_[e]) continue;
        const size_t first = drawCalls_.size();
        const core::Vec3 lo = boundsMin_, hi = boundsMax_;
        addMesh("exhaust_flame", *exhausts_[e], false, MeshSource::SharedFirst);
        boundsMin_ = lo, boundsMax_ = hi;
        // (Its most detailed level: the flames are drawn close.)
        exhaustFlames_[e].clear();
        for (size_t i = first; i < drawCalls_.size(); ++i) {
            if (!lods_[i].ranged || lods_[i].minSq <= 0.0f) exhaustFlames_[e].push_back(drawCalls_[i]);
        }
        drawCalls_.resize(first);
        lods_.resize(first);
    }
}

// Mounts the stock part for an attachment point named in the .boh
// (docs/formats/boh-model.md) using the car's cardefs.txt entry
// (docs/formats/car-defs.md). Customised parts are not supported yet.
void CarModel::addAttachment(const std::string& slot, const core::Mat4& transform) {
    // The racer keeps the exhaust nodes for the nitro flames.
    if (slot == "EXHAUST_S") exhausts_[0] = transform;
    if (slot == "EXHAUST_O") exhausts_[1] = transform;
    if (!definition_) return;
    const assets::CarDef& def = *definition_;

    // The visual slots: the look's choice,
    // or the stock part; part meshes are painted with the body.
    partMesh_ = true;
    if (slot == "FBUMP" || slot == "RBUMP" || slot == "BONNET" || slot == "SPOILER") {
        const int index = slot == "FBUMP" ? 0 : slot == "RBUMP" ? 1 : slot == "BONNET" ? 2 : 3;
        const std::string part = partMesh(index);
        dentRole_ = slot == "SPOILER" ? DentRole::None : DentRole::Weighted;
        if (!part.empty()) addMesh(part, transform, false);
    } else if (slot == "SSKIRT_L" || slot == "SSKIRT_R") {
        // One SKIRT entry names both sides: <part>_L and <part>_R.
        const std::string part = partMesh(4);
        dentRole_ = DentRole::Weighted;
        if (!part.empty()) addMesh(part + slot.substr(6), transform, false);
    } else if (slot == "DECAL") {
        dentRole_ = DentRole::Unweighted;
        // A vinyl: a shell mesh on the DECAL node; its material is named
        // from "DECAL" on (350Z_DECAL_TRIBAL_VS1: DECAL_TRIBAL_VS1).
        const std::string part = partMesh(8);
        if (!part.empty()) {
            const std::string lower = core::toLower(part);
            const size_t at = lower.find("decal");
            decalMaterial_ = at == std::string::npos ? std::string() : lower.substr(at);
            addMesh(part, transform, false);
        }
    }
    partMesh_ = false;
    dentRole_ = DentRole::None;
    if (slot == "EXHAUST_S" || slot == "EXHAUST_O") {
        // One tailpipe per node, from the shared part meshes: some car
        // archives hold stale copies with two tailpipes the game does not
        // draw (the MR2's, 104 cm apart on a car whose nodes are 97 cm
        // apart). The EXHAUST_O copy is mirrored, which keeps the pair
        // symmetric where the tailpipe sits off its node's centre (RX-8,
        // Camaro Z28). Inferred from the data; the game's part code is not
        // decoded yet.
        // The look's exhaust (exhausts.txt SHAPE), or the stock one.
        const std::string exhaust = look_ && !look_->exhaust.empty() ? look_->exhaust : def.standardExhaust;
        if (!exhaust.empty()) {
            partMesh_ = true;
            addMesh(exhaust, transform, true, MeshSource::SharedFirst, slot == "EXHAUST_O");
            partMesh_ = false;
        }
    } else if (slot.rfind("WHEEL_", 0) == 0) {
        // One wheel mesh, modelled for the left side (rim facing -x). Right
        // wheels are turned 180 degrees about the vertical axis.
        // The look's rim (wheels.txt SHAPE, carmesh.dat), else STANDARDWHEELS
        // from the car's archive; every rim is a whole wheel of
        // the same size.
        const bool custom = look_ && !look_->rim.empty();
        if (!custom && def.standardWheels.empty()) return;
        core::Mat4 placed = transform;
        const bool right = slot == "WHEEL_FR" || slot == "WHEEL_RR";
        if (right) {
            core::Mat4 turn = core::Mat4::identity();
            turn.m[0] = -1.0f;
            turn.m[10] = -1.0f;
            placed = transform * turn;
        }
        const int index = slot == "WHEEL_FL" ? 0 : slot == "WHEEL_FR" ? 1 : slot == "WHEEL_RL" ? 2 : 3;
        WheelPart& wheel = wheels_[index];
        wheel.firstMesh = meshes_.size();
        if (custom) {
            rim_ = core::toLower(look_->rim);
            addMesh(look_->rim, placed, true, MeshSource::SharedFirst);
        } else {
            addMesh(def.standardWheels, placed);
        }
        wheel.endMesh = meshes_.size();
        wheel.rotation = placed;
        wheel.rest = {placed.m[3], placed.m[7], placed.m[11]};
        wheel.rotation.m[3] = wheel.rotation.m[7] = wheel.rotation.m[11] = 0.0f;
        wheel.right = right;
    }
}

std::string CarModel::partMesh(int slot) const {
    // Stock is entry 0 when it is a
    // real STANDARD; kNone or an index past the list, nothing.
    if (!definition_) return {};
    const assets::PartList list = assets::partList(*definition_, slot);
    const int v = look_ ? look_->slots[size_t(slot)] : assets::CarLook::kStock;
    if (v == assets::CarLook::kStock) return list.firstIsStandard ? list.meshes[0] : std::string();
    if (v < 0 || v >= int(list.meshes.size())) return {};
    return list.meshes[size_t(v)];
}

void CarModel::addMesh(const std::string& meshName, const core::Mat4& transform, bool required, MeshSource source,
                       bool mirrorX) {
    const std::string lower = core::toLower(meshName);
    const std::string carPath = "mesh\\" + lower + ".d8m", sharedPath = lower + ".d8m";
    std::string path = source == MeshSource::CarFirst ? carPath : sharedPath;
    auto data = files_.read(path);
    if (!data) {
        path = source == MeshSource::CarFirst ? sharedPath : carPath;
        data = files_.read(path);
    }
    if (!data || data->empty()) {
        if (required) core::logWarning("mesh not found: " + meshName);
        return;
    }

    assets::D8mMesh mesh;
    try {
        mesh = assets::parseD8m(*data, path);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
        return;
    }

    for (const assets::D8mGroup& g : mesh.groups) {
        // Every level of detail (draw picks one: shownAt); groups flagged 1
        // are not drawn in the normal pass; the shadow casters only into the
        // projected shadow's silhouette.
        const bool caster = (g.flags & 2) != 0;
        if (!caster && (g.flags & 1) != 0) continue;

        std::vector<gfx::Vertex> vertices = convertVertices(g.elements, g.stride, g.vertexCount, g.vertices.data());
        std::vector<uint16_t> indices = assets::triangleList(mesh, g);
        if (indices.empty()) continue;
        // Paint or glass without a colour element: its damage byte starts at
        // 0 (no scratches), as the game's meshes carry it.
        const gfx::Shading shading = caster ? gfx::Shading::Unlit : material(paintedAs(g.material)).shading;
        if ((shading == gfx::Shading::Paint || shading == gfx::Shading::Glass) &&
            std::none_of(g.elements.begin(), g.elements.end(),
                         [](const assets::VertexElement& e) { return e.usage == assets::VertexElement::ColorUsage; })) {
            for (gfx::Vertex& v : vertices) v.colour[3] = 0;
        }
        if (mirrorX) {
            for (gfx::Vertex& v : vertices) {
                v.position[0] = -v.position[0];
                v.normal[0] = -v.normal[0];
            }
            // A mirror turns the triangles inside out: restore the winding.
            for (size_t i = 0; i + 2 < indices.size(); i += 3) std::swap(indices[i + 1], indices[i + 2]);
        }
        const std::string key = path + "#" + std::to_string(&g - mesh.groups.data()) + (mirrorX ? "m" : "") +
                                (vertices.empty() || vertices[0].colour[3] != 0 ? "" : "z") + (caster ? "c" : "");
        gfx::MeshId made = takeMesh(key);
        if (!made) made = device_.createMesh(vertices, indices);
        fileMeshes_.emplace(key, made);
        if (caster) {
            gfx::DrawCall call;  // <silhouette>: constant white, opaque
            call.mesh = made;
            call.indexCount = uint32_t(indices.size());
            call.shading = gfx::Shading::Unlit;
            call.doubleSided = true;
            call.fog = false;
            call.model = transform;
            meshes_.push_back(call.mesh);
            casterCalls_.push_back(call);
            continue;
        }
        for (const gfx::Vertex& v : vertices) {
            const core::Vec3 p = transform.transformPoint({v.position[0], v.position[1], v.position[2]});
            boundsMin_ = {std::min(boundsMin_.x, p.x), std::min(boundsMin_.y, p.y), std::min(boundsMin_.z, p.z)};
            boundsMax_ = {std::max(boundsMax_.x, p.x), std::max(boundsMax_.y, p.y), std::max(boundsMax_.z, p.z)};
        }
        const gfx::MeshId id = made;
        meshes_.push_back(id);
        if (dentRole_ != DentRole::None) {
            DentMesh d;
            d.mesh = id;
            d.weighted = dentRole_ == DentRole::Weighted;
            d.offset = {transform.m[3], transform.m[7], transform.m[11]};
            d.made = d.vertices = vertices;
            d.indices = indices;
            dentMeshes_.push_back(std::move(d));
        }

        const std::string lowerMaterial = core::toLower(g.material);
        const Material& m = material(paintedAs(g.material));
        gfx::DrawCall call;
        call.mesh = id;
        call.indexCount = uint32_t(indices.size());
        call.texture = m.texture;
        call.sampler = m.sampler;
        call.detailTexture = m.scratch;
        if (m.flakes) {
            call.secondTexture = m.flakes;
            // perturbSampler: wrapped, linear, no mips.
            call.secondSampler = {gfx::Filter::Linear, gfx::Filter::Linear, gfx::Filter::Nearest,
                                  gfx::AddressMode::Wrap, gfx::AddressMode::Wrap};
        }
        call.blend = m.blend;
        call.shading = m.shading;
        call.doubleSided = m.doubleSided;
        call.model = transform;
        std::memcpy(call.tint, m.tint, sizeof call.tint);
        call.depthBias = m.depthBias;
        call.glass = m.glass;
        call.paint = m.paint;
        // The lights as the file gives them, not the track's sorted set,
        // which puts a negative colour along light 2 and turns the parts
        // facing it black (the game's car is not: docs/formats/track.md).
        call.unsortedLights = true;
        drawCalls_.push_back(call);
        lods_.push_back({g.hasLodRange, g.lodMinSq, g.lodMaxSq});
    }
}

const CarModel::Material& CarModel::material(const std::string& name) {
    const std::string key = core::toLower(name);
    auto it = materials_.find(key);
    if (it != materials_.end()) return it->second;

    Material m;
    auto data = files_.read("mesh\\mats\\" + key + ".pmd");
    if (!data) data = files_.read("mats\\" + key + ".pmd");
    if (!data) {
        // Car body paint materials have no file (docs/formats/d8m-mesh.md);
        // show them in a neutral grey until paint is implemented.
        const float grey[4] = {0.55f, 0.57f, 0.6f, 1.0f};
        std::memcpy(m.tint, grey, sizeof grey);
        core::logInfo("material without file (shown grey): " + name);
        return materials_[key] = m;
    }

    const assets::PmdMaterial pmd = assets::parsePmd(*data);
    const std::string program = core::toLower(pmd.program);
    m.blend = blendModeFor(pmd);
    m.doubleSided =
        core::toLower(pmd.get("Double-sided")) == "true" || core::toLower(pmd.get("Single-sided")) == "false";
    m.depthBias = std::strtof(pmd.get("Z-Bias", "0").c_str(), nullptr);
    const float white[3] = {1, 1, 1};
    pmd.colour("Colour", m.tint, white);

    const char* textureSlots[] = {"Texture", "Opaque Texture", "Alpha Test Texture", "Alpha Texture", "Base Texture"};
    if (program == "car body") {
        // The Car Body program class (docs/formats/material-programs.md):
        // metallic paint uses 80% of the car colour as its base and the
        // metallic colour as its highlight. A palette paint replaces the
        // material's colours, and its 0-1 "shineyness" values the shininess
        // (below).
        const float black[3] = {0, 0, 0};
        float metallicColour[3];
        pmd.colour("Car Colour", m.tint, white);
        pmd.colour("Metallic Colour", metallicColour, black);
        pmd.colour("Pearlescent Colour", m.paint.pearlescent, black);
        // The look's paint on <id>_BODY,
        // shininess from the record's 0..1 values.
        const bool looked = look_ && key == car_ + "_body";
        const assets::Paint* paint = looked ? &look_->paint : paint_;
        if (paint) {
            std::memcpy(m.tint, paint->base, sizeof paint->base);
            std::memcpy(metallicColour, paint->metallic, sizeof metallicColour);
            std::memcpy(m.paint.pearlescent, paint->pearlescent, sizeof m.paint.pearlescent);
        }
        if (!hasBodyColour_) {
            std::memcpy(bodyColour_, m.tint, sizeof bodyColour_);
            hasBodyColour_ = true;
        }
        if (core::toLower(pmd.get("Metallic")) == "true") {
            for (int i = 0; i < 3; ++i) m.tint[i] *= 0.8f;
            std::memcpy(m.paint.metallic, metallicColour, sizeof metallicColour);
        }
        m.paint.metallicShininess = std::strtof(pmd.get("Metallic Shininess", "0").c_str(), nullptr);
        m.paint.pearlescentShininess = std::strtof(pmd.get("Pearlescent Shininess", "0").c_str(), nullptr);
        if (looked) {
            m.paint.metallicShininess = 30.0f - 25.0f * look_->paint.metallicShine;
            m.paint.pearlescentShininess = 6.0f * look_->paint.pearlescentShine + 0.01f;
        }
        m.paint.frontFresnel = std::strtof(pmd.get("Front Fresnel", "0").c_str(), nullptr);
        m.paint.sideFresnel = std::strtof(pmd.get("Side Fresnel", "0").c_str(), nullptr);
        m.texture = texture(assets::textureBaseName(pmd.get("Paint Work")), m.sampler);
        gfx::Sampler unused;
        m.scratch = texture(assets::textureBaseName(pmd.get("Scratch & Reflect")), unused);
        m.flakes = flakeNoise();
        m.shading = gfx::Shading::Paint;
        m.blend = gfx::BlendMode::Opaque;
        return materials_[key] = m;
    }
    if (program == "car glass") {
        // The Car Glass program class (docs/formats/material-programs.md):
        // defaults grey colour, front and side fresnel 1.0, no fade.
        auto number = [&](const char* k, const char* fallback) {
            return std::strtof(pmd.get(k, fallback).c_str(), nullptr);
        };
        const float grey[3] = {0.5f, 0.5f, 0.5f};
        pmd.colour("Colour", m.tint, grey);
        m.blend = gfx::BlendMode::AlphaBlend;
        m.shading = gfx::Shading::Glass;
        m.glass.frontFresnel = number("Front Fresnel", "1");
        m.glass.sideFresnel = number("Side Fresnel", "1");
        m.glass.baseOpacity = number("Base Opacity", "0");
        if (look_ && key == car_ + "_glass") {
            // The window tint: black, its base opacity the tint.
            m.tint[0] = m.tint[1] = m.tint[2] = 0.0f;
            m.glass.baseOpacity = look_->tint;
        }
        m.glass.fadeStart = number("Start Fade", "0");
        m.glass.fadeEnd = number("End Fade", "0");
        m.texture = texture(assets::textureBaseName(pmd.get("Texture")), m.sampler);
        gfx::Sampler unused;
        m.scratch = texture(assets::textureBaseName(pmd.get("Scratch")), unused);
        return materials_[key] = m;
    }
    // A coloured custom rim and the vinyl's tint.
    if (look_ && look_->rimColoured && !rim_.empty() &&
        (key == rim_ || key == rim_ + "_bs" || key == rim_ + "_b" || key == rim_ + "_lod")) {
        std::memcpy(m.tint, look_->rimColour, sizeof look_->rimColour);
    }
    if (look_ && !decalMaterial_.empty() && key == decalMaterial_ && program == "coloured spec ablend") {
        std::memcpy(m.tint, look_->decalColour, sizeof look_->decalColour);
    }
    // A vinyl shell sits on the body with no Z-Bias of its own; the port's
    // depth values for the two do not tie exactly, so from a grazing angle
    // the body hid it. It gets the 0.4 the game's other decals carry
    // (docs/formats/car-defs.md, "Visual parts").
    if (!decalMaterial_.empty() && key == decalMaterial_ && m.depthBias == 0.0f) m.depthBias = 0.4f;
    if (program == "chrome") {
        // Chrome (the mirrors' glass, trim): the environment where the
        // texture is clear (gfx::Shading::Chrome).
        m.shading = gfx::Shading::Chrome;
        m.blend = gfx::BlendMode::Opaque;
    }
    if (program == "unlit opaque" || program == "unlit ablend") {
        // Unlit programs (the lit lamps: <car>_BRKLIGHT, _REVLIGHT,
        // _LIGHTSON): texture x colour, no lighting, so they glow at night.
        m.shading = gfx::Shading::Unlit;
    }
    if (program.rfind("vert-col", 0) == 0) {
        // Vert-Col programs (the nitro flame): texture x vertex colour,
        // doubled, unlit (as scene::EffectMaterials).
        m.shading = gfx::Shading::Prelit;
        m.tint[0] = m.tint[1] = m.tint[2] = 2.0f;
        m.doubleSided = true;
    }
    for (const char* slot : textureSlots) {
        const std::string path = pmd.get(slot);
        if (path.empty()) continue;
        m.texture = texture(assets::textureBaseName(path), m.sampler);
        if (m.texture) break;
    }
    // A sponsor sticker (decal_spons_1..9): its part's maker's decal in the
    // stickers' colour, else the blank alpha2.
    if (look_ && key.rfind("decal_spons_", 0) == 0) {
        const int k = std::atoi(key.c_str() + 12) - 1;
        const std::string maker = k >= 0 && k < 9 ? look_->stickers[size_t(k)] : std::string();
        m.texture = texture(maker.empty() ? "alpha2" : "decal_" + core::toLower(maker), m.sampler);
        if (!maker.empty() && program == "coloured spec ablend")
            std::memcpy(m.tint, look_->stickerColour, sizeof look_->stickerColour);
    }
    return materials_[key] = m;
}

gfx::MeshId CarModel::takeMesh(const std::string& key) {
    if (!previous_) return 0;
    if (const auto it = previous_->fileMeshes_.find(key); it != previous_->fileMeshes_.end()) {
        const gfx::MeshId mesh = it->second;
        previous_->fileMeshes_.erase(it);
        // (no longer the previous model's to destroy)
        auto& old = previous_->meshes_;
        old.erase(std::remove(old.begin(), old.end(), mesh), old.end());
        return mesh;
    }
    if (const auto it = previous_->spareMeshes_.find(key); it != previous_->spareMeshes_.end()) {
        const gfx::MeshId mesh = it->second;
        previous_->spareMeshes_.erase(it);
        return mesh;
    }
    return 0;
}

gfx::TextureId CarModel::texture(const std::string& baseName, gfx::Sampler& sampler) {
    auto it = textures_.find(baseName);
    if (it != textures_.end()) {
        sampler = it->second.second;
        return it->second.first;
    }
    if (previous_) {
        for (auto* list : {&previous_->textures_, &previous_->spareTextures_}) {
            auto old = list->find(baseName);
            if (old == list->end()) continue;
            textures_[baseName] = old->second;
            sampler = old->second.second;
            list->erase(old);
            return textures_[baseName].first;
        }
    }

    gfx::TextureId id = 0;
    try {
        if (const auto t = assets::readGameTexture(files_, baseName)) {
            sampler = samplerFor(t->texture);
            id = uploadTexture(device_, t->texture);
        } else {
            core::logWarning("texture not found: " + baseName);
        }
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    textures_[baseName] = {id, sampler};
    return id;
}

gfx::TextureId CarModel::flakeNoise() {
    static const std::string kName = "noise2_DXT1.dds";
    const std::string key = "effects.dat/" + kName;  // (no car texture has a slash in its name)
    if (auto it = textures_.find(key); it != textures_.end()) return it->second.first;
    if (previous_) {
        for (auto* list : {&previous_->textures_, &previous_->spareTextures_}) {
            auto old = list->find(key);
            if (old == list->end()) continue;
            textures_[key] = old->second;
            list->erase(old);
            return textures_[key].first;
        }
    }
    gfx::TextureId id = 0;
    try {
        if (auto data = files_.read(kName)) {
            id = uploadDds(device_, *data, kName, true);
        } else {
            core::logWarning("effects.dat has no " + kName);
        }
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    textures_[key] = {id, gfx::Sampler{}};
    return id;
}

} // namespace scene
