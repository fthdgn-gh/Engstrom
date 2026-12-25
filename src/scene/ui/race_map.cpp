#include "scene/ui/race_map.h"

#include "assets/graphics/d8m_mesh.h"
#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/pmd_material.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace scene {

namespace {

// The map camera: kMapHeight above the ground (cm; a global the
// game clamps to 8000..200000), kMapBack times that behind the player,
// pitched kMapPitch (radians, down), its view kMapFov wide (the game's
// 3D UI view: 0.35 pi times a zoom of 1).
constexpr float kMapHeight = 12000.0f;
constexpr float kMapBack = 1.75f;
constexpr float kMapPitch = 0.5f;
constexpr float kMapFov = 0.35f * 3.14159f;
// Markers: the ui_map_car model (its node scales the 6 m ball by 2.65)
// kMarkerLift above y = 0. The game also writes 3.0 into the marker's model
//; drawn as a scale on top of the node's, markers come out twice the
// size of those in photos of the game, so it is not applied.
constexpr float kMarkerLift = 10.0f;
// Free roam's ribbons: as wide as the map models', half of it.
constexpr float kRibbonHalf = 1000.0f;
// and its camera higher, to see the turns ahead.
constexpr float kDistrictHeight = 20000.0f;

} // namespace

RaceMap::RaceMap(gfx::Device& device, const std::string& installDir, const std::string& world)
    : device_(device), files_(installDir), height_(kMapHeight) {
    openFiles();
    map_ = loadModel("ui_" + core::toLower(world) + "_map");
    marker_ = loadModel("ui_map_car");
}

RaceMap::RaceMap(gfx::Device& device, const std::string& installDir,
                 const std::vector<std::vector<std::array<float, 3>>>& roads)
    : device_(device), files_(installDir), height_(kDistrictHeight) {
    openFiles();
    marker_ = loadModel("ui_map_car");
    map_.push_back(ribbons(roads));
}

void RaceMap::openFiles() {
    files_.mount("textures.dat");
    files_.mount("ui.dat");
    files_.mount("mesh.dat");
    files_.mount("models.dat");
}

RaceMap::Part RaceMap::ribbons(const std::vector<std::vector<std::array<float, 3>>>& roads) {
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    for (const auto& line : roads) {
        if (line.size() < 2) continue;
        if (vertices.size() + 2 * line.size() > 65535) break;
        for (size_t i = 0; i < line.size(); ++i) {
            // Across the way from the point before to the one after.
            const auto &a = line[i ? i - 1 : 0], &b = line[std::min(i + 1, line.size() - 1)];
            const float x = b[0] - a[0], z = b[2] - a[2], length = std::max(std::sqrt(x * x + z * z), 1.0f);
            for (const float side : {-kRibbonHalf, kRibbonHalf}) {
                gfx::Vertex v{};
                v.position[0] = line[i][0] - z / length * side;
                v.position[2] = line[i][2] + x / length * side;
                v.normal[1] = 1;
                for (uint8_t& c : v.colour) c = 255;
                vertices.push_back(v);
            }
            if (i == 0) continue;
            const size_t n = vertices.size() - 4;
            for (const size_t k : {0, 1, 2, 2, 1, 3}) indices.push_back(uint16_t(n + k));
        }
    }
    if (indices.empty()) throw std::runtime_error("no roads to map");
    Part part;
    part.mesh = device_.createMesh(vertices, indices);
    part.indexCount = uint32_t(indices.size());
    return part;
}

RaceMap::~RaceMap() {
    for (const auto* parts : {&map_, &marker_}) {
        for (const Part& p : *parts) device_.destroyMesh(p.mesh);
    }
    for (auto& [name, tex] : textures_) {
        if (tex) device_.destroyTexture(tex);
    }
}

std::vector<RaceMap::Part> RaceMap::loadModel(const std::string& name) {
    auto boh = files_.read(name + ".boh");
    if (!boh) throw std::runtime_error("no map model " + name + ".boh");
    std::vector<Part> parts;
    addNode(assets::parseBoh(*boh, name + ".boh"), core::Mat4::identity(), parts);
    return parts;
}

void RaceMap::addNode(const assets::BohNode& node, const core::Mat4& parent, std::vector<Part>& parts) {
    const core::Mat4 transform = parent * core::Mat4::fromArray(node.matrix);
    if (node.type == assets::BohNode::Type::Mesh && !node.isAttachmentPoint()) {
        if (auto data = files_.read(node.mesh + ".d8m")) {
            const assets::D8mMesh mesh = assets::parseD8m(*data, node.mesh + ".d8m");
            for (const assets::D8mGroup& g : mesh.groups) {
                Part part;
                part.transform = transform;
                const std::vector<uint16_t> indices = assets::triangleList(mesh, g);
                std::vector<gfx::Vertex> vertices =
                    convertVertices(g.elements, g.stride, g.vertexCount, g.vertices.data());
                part.mesh = device_.createMesh(vertices, indices);
                part.indexCount = uint32_t(indices.size());
                if (auto pmdData = files_.read("mats\\" + g.material + ".pmd")) {
                    const assets::PmdMaterial pmd = assets::parsePmd(*pmdData);
                    if (pmd.get("Material Program") == "Coloured Spec ABlend") {
                        part.lit = true;
                        part.vertices = std::move(vertices);
                        part.indices = indices;
                    }
                    const float white[3] = {1, 1, 1};
                    pmd.colour("Colour", part.colour, white);
                    for (const char* slot : {"Texture", "Opaque Texture", "Alpha Texture", "Alpha Test Texture"}) {
                        const std::string path = pmd.get(slot);
                        if (!path.empty()) part.texture = texture(path);
                    }
                }
                parts.push_back(part);
            }
        } else {
            core::logWarning("map mesh not found: " + node.mesh);
        }
    }
    for (const assets::BohNode& child : node.children) addNode(child, transform, parts);
}

gfx::TextureId RaceMap::texture(const std::string& path) {
    // "X:\data\textures\ui_map_white.ptd": the file's base name.
    std::string base = core::toLower(path.substr(path.find_last_of("\\/") + 1));
    base = base.substr(0, base.rfind('.'));
    auto it = textures_.find(base);
    if (it != textures_.end()) return it->second;
    gfx::TextureId id = 0;
    auto data = files_.read("textures\\" + base + ".ddt");
    if (!data) data = files_.read(base + ".ddt");
    if (data) {
        id = uploadTexture(device_, assets::parseDdt(*data, base + ".ddt"));
    } else {
        core::logWarning("map texture not found: " + base);
    }
    return textures_[base] = id;
}

void RaceMap::draw(gfx::Device& device, const float rect[4], float screenWidth, float screenHeight, float aspect,
                   core::Vec3 player, core::Vec3 facing, const std::vector<Marker>& markers) const {
    // The camera: behind the player and above the ground, looking down at
    // it (the game turns it by the angle a whose forward is (sin a, cos a)).
    const float a = std::atan2(facing.x, facing.z);
    const core::Vec3 forward{std::sin(a), 0.0f, std::cos(a)};
    const core::Vec3 eye{player.x - forward.x * kMapBack * height_, height_, player.z - forward.z * kMapBack * height_};
    const core::Vec3 look{forward.x * std::cos(kMapPitch), -std::sin(kMapPitch), forward.z * std::cos(kMapPitch)};
    const core::Mat4 view = core::Mat4::lookAt(eye, eye + look, {0, 1, 0});
    const core::Mat4 projection = core::Mat4::perspective(kMapFov, aspect, 10.0f, 1.0e6f);
    // Clip space into the rectangle: x' = x sx + w ox (and y alike).
    const float x0 = rect[0] / screenWidth * 2 - 1, x1 = (rect[0] + rect[2]) / screenWidth * 2 - 1;
    const float y0 = 1 - rect[1] / screenHeight * 2, y1 = 1 - (rect[1] + rect[3]) / screenHeight * 2;
    core::Mat4 toRect = core::Mat4::identity();
    toRect.m[0] = (x1 - x0) / 2;
    toRect.m[3] = (x1 + x0) / 2;
    toRect.m[5] = (y0 - y1) / 2;
    toRect.m[7] = (y0 + y1) / 2;
    const core::Mat4 viewProjection = toRect * projection * view;

    const auto drawPart = [&](const Part& p, const core::Mat4& model, const float colour[4]) {
        gfx::DrawCall call;
        call.mesh = p.mesh;
        call.indexCount = p.indexCount;
        call.texture = p.texture;
        call.sampler = {gfx::Filter::Linear, gfx::Filter::Linear, gfx::Filter::Linear, gfx::AddressMode::Clamp,
                        gfx::AddressMode::Clamp};
        // Lit parts carry their light in the vertex colours (setLights).
        call.shading = p.lit ? gfx::Shading::Prelit : gfx::Shading::Unlit;
        call.blend = gfx::BlendMode::AlphaBlend;
        call.overlay = true;
        call.fog = false;
        // The markers are balls: drawn without depth, so only their front
        // faces (the game culls back faces; its other map parts are flat).
        call.doubleSided = !p.lit;
        call.model = viewProjection * model * p.transform;
        for (int i = 0; i < 4; ++i) call.tint[i] = colour[i];
        call.scissor[0] = rect[0] / screenWidth;
        call.scissor[1] = rect[1] / screenHeight;
        call.scissor[2] = rect[2] / screenWidth;
        call.scissor[3] = rect[3] / screenHeight;
        call.scissorEllipse = true;
        device.draw(call);
    };
    for (const Part& p : map_) drawPart(p, core::Mat4::identity(), p.colour);
    for (const Marker& m : markers) {
        const core::Mat4 model = core::Mat4::translation({m.position.x, kMarkerLift, m.position.z});
        float colour[4] = {m.colour[0], m.colour[1], m.colour[2], 1.0f};
        for (const Part& p : marker_) {
            // Coloured Spec ABlend's pixel shader: texture x light x colour x 2.
            const float scale = p.lit ? 2.0f : 1.0f;
            const float tinted[4] = {colour[0] * scale, colour[1] * scale, colour[2] * scale, colour[3]};
            drawPart(p, model, tinted);
        }
    }
}

void RaceMap::setLights(const gfx::Atmosphere& atmosphere) {
    // Coloured Spec ABlend's vertex shader: ambient plus the three lights'
    // diffuse terms, saturated into the vertex colour (oD0); the specular
    // term is 0 for ui_map_car (Shininess and Specular Highlight 0). The
    // markers only move, never turn, so the light is the same every frame.
    for (Part& p : marker_) {
        if (!p.lit || p.vertices.empty()) continue;
        for (gfx::Vertex& v : p.vertices) {
            const core::Mat4& m = p.transform;
            const core::Vec3 n = core::normalize({m.m[0] * v.normal[0] + m.m[1] * v.normal[1] + m.m[2] * v.normal[2],
                                                  m.m[4] * v.normal[0] + m.m[5] * v.normal[1] + m.m[6] * v.normal[2],
                                                  m.m[8] * v.normal[0] + m.m[9] * v.normal[1] + m.m[10] * v.normal[2]});
            for (int c = 0; c < 3; ++c) {
                float light = atmosphere.ambient[c];
                for (const gfx::Atmosphere::Light& l : atmosphere.lights) {
                    light += std::max(0.0f, -core::dot(n, l.direction)) * l.colour[c];
                }
                v.colour[c] = uint8_t(std::lround(std::clamp(light, 0.0f, 1.0f) * 255.0f));
            }
            v.colour[3] = 255;
        }
        device_.destroyMesh(p.mesh);
        p.mesh = device_.createMesh(p.vertices, p.indices);
    }
}

} // namespace scene
