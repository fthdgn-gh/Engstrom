#include "scene/city/city_scene.h"

#include "core/log.h"
#include "scene/track/track_model.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace scene {

namespace {

// The reflections see the city as far as the tracks' own objects.
constexpr float kReflected = 20000.0f;  // cm

constexpr float kSmallest = 0.006f;  // a mesh's radius by its distance, not to be drawn under

bool isBlended(gfx::BlendMode mode) {
    return mode == gfx::BlendMode::AlphaBlend || mode == gfx::BlendMode::Additive || mode == gfx::BlendMode::AddOne;
}

} // namespace

CityScene::CityScene(gfx::Device& device, const std::string& installDir, assets::CityLayout layout,
                     std::vector<Part> parts)
    : device_(device),
      installDir_(installDir),
      files_(installDir),
      layout_(std::move(layout)),
      parts_(std::move(parts)),
      materials_(device, files_, "angel_city") {
    for (const char* archive : {"textures.dat", "mesh.dat", "models.dat"}) files_.mount(archive);
    std::vector<CityGround::Part> placed;
    for (const Part& p : parts_) {
        const assets::CityLayout::Place* at = layout_.find(p.track);
        if (!at) throw std::runtime_error(p.track + " has no place in the city");
        placed.push_back({p.track, at->place, &p.district});
    }
    ground_ = std::make_unique<CityGround>(installDir, layout_, placed);
    for (size_t i = 0; i < parts_.size(); ++i) {
        parts_[i].district.setStreets([this, i](float x, float z) { return ground_->street(i, x, z); });
    }
}

CityScene::~CityScene() {
    for (const Mesh& m : meshes_) device_.destroyMesh(m.call.mesh);
    if (barrierTexture_) device_.destroyTexture(barrierTexture_);
}

void CityScene::load(TrackModel& start, const std::string& timeOfDay, bool wet, const std::string& atmosphere) {
    makeMeshes();
    for (size_t i = 1; i < parts_.size(); ++i) {
        const Part& p = parts_[i];
        Placed placed;
        placed.track = std::make_unique<TrackModel>(device_, installDir_, p.track, p.route, timeOfDay, wet, atmosphere,
                                                    &p.district, &layout_);
        const core::Mat4 place = ground_->toWorld() * layout_.find(p.track)->place;
        placed.track->setPlace(place);
        placed.centre = place.transformPoint((placed.track->boundsMin() + placed.track->boundsMax()) * 0.5f);
        start.addPlacedFrom(*placed.track, place);
        tracks_.push_back(std::move(placed));
    }
}

void CityScene::makeMeshes() {
    std::vector<uint8_t> texels;
    for (const auto& c : kBarrierColours) texels.insert(texels.end(), {c[0], c[1], c[2], 255});
    barrierTexture_ = device_.createTexture(gfx::TextureFormat::RGBA8,
                                            {{int(kBarrierColours.size()), 1, texels.data(), texels.size()}});
    for (const CityGround::Mesh& m : ground_->takeMeshes()) {
        Mesh mesh;
        mesh.centre = m.centre;
        mesh.radius = m.radius;
        mesh.call.mesh = device_.createMesh(m.vertices, m.indices);
        mesh.call.indexCount = uint32_t(m.indices.size());
        mesh.call.shading = gfx::Shading::Textured;
        mesh.call.blend = gfx::BlendMode::Opaque;
        if (m.material.empty()) {
            mesh.call.texture = barrierTexture_;
            mesh.call.doubleSided = true;
        } else {
            materials_.apply(m.material, mesh.call, mesh.wind, uint32_t(meshes_.size()) + 1u);
        }
        if (mesh.wind) {
            const std::array<float, 4> w = treeWeights(m.centre);
            std::copy(w.begin(), w.end(), mesh.call.tree.weights);
            mesh.wind->light(mesh.call.tree.weights, mesh.call.tree.diffuse, mesh.call.tree.ambient);
        }
        meshes_.push_back(std::move(mesh));
    }
}

void CityScene::update(double seconds) {
    for (Placed& p : tracks_) p.track->update(seconds);
}

void CityScene::animate(float seconds) {
    for (Placed& p : tracks_) p.track->animate(seconds);
}

void CityScene::setDistanceCulling(bool on) {
    for (Placed& p : tracks_) p.track->setDistanceCulling(on);
}

void CityScene::setDetail(float scale, float renderer) {
    for (Placed& p : tracks_) {
        p.track->setDetailScale(scale);
        p.track->setRendererDetail(renderer);
    }
}

void CityScene::setView(const gfx::FrameParams& frame) {
    camera_ = frame.cameraPosition;
    const float aspect = frame.fovX > 0.0f ? std::tan(frame.fovX * 0.5f) / std::tan(frame.fovY * 0.5f)
                                           : std::max(2.5f, device_.frameAspect());
    frustum_ = Frustum(core::Mat4::perspective(frame.fovY, aspect, frame.zNear, frame.zFar) * frame.view);
    for (Placed& p : tracks_) p.track->setView(frame);
}

void CityScene::drawMeshes(gfx::Device& device, bool blended) const {
    for (const Mesh& m : meshes_) {
        const core::Vec3 v = m.centre - camera_;
        if (isBlended(m.call.blend) == blended && frustum_.mayShow(m.centre, m.radius) &&
            m.radius * m.radius > core::dot(v, v) * kSmallest * kSmallest)
            device.draw(m.call);
    }
}

void CityScene::draw(gfx::Device& device, const TrackModel& start) const {
    start.drawSky(device);
    drawMeshes(device, false);
    // What a track blends goes over the tracks behind it.
    std::vector<std::pair<float, const TrackModel*>> order;
    const auto add = [&](const TrackModel& track, const core::Vec3& centre) {
        const core::Vec3 v = centre - camera_;
        order.emplace_back(core::dot(v, v), &track);
    };
    add(start, (start.boundsMin() + start.boundsMax()) * 0.5f);
    for (const Placed& p : tracks_) add(*p.track, p.centre);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [distance, track] : order) track->drawObjects(device);
    drawMeshes(device, true);
}

void CityScene::drawEnvironment(gfx::Device& device, const core::Vec3& centre, const CubeFace& face) const {
    for (const Placed& p : tracks_) p.track->drawEnvironment(device, centre, face);
    for (const Mesh& m : meshes_) {
        const core::Vec3 v = m.centre - centre;
        if (std::sqrt(core::dot(v, v)) - m.radius < kReflected && face.mayShow(v, m.radius)) device.draw(m.call);
    }
}

} // namespace scene
