#include "scene/track/sun.h"

#include "assets/graphics/ddt_texture.h"
#include "core/log.h"
#include "core/text.h"
#include "scene/effects/light_flares.h"
#include "scene/gpu_upload.h"

#include <cmath>

namespace scene {

namespace {

constexpr float kDistance = 200000.0f;  // cm from the camera (the flare block's distance)

} // namespace

Sun::Sun(gfx::Device& device, core::GameFiles& files, const assets::AtmosphereFile& atm, const core::Vec3& light)
    : device_(device) {
    const float elevation = atm.number("SunAngle") * 0.017453292f;
    if (elevation != 0.0f) {
        const float a = std::atan2(light.x, light.z);
        direction_ = {std::cos(elevation) * std::sin(a), -std::sin(elevation), std::cos(elevation) * std::cos(a)};
    } else {
        direction_ = light;
    }
    // No SunFlare, no sun (the race setup makes none); a missing reflection
    // texture just leaves the reflection out.
    const std::string flare = atm.word("SunFlare");
    if (flare.empty()) return;
    flare_ = load(files, flare, flareSampler_);
    if (!flare_) return;
    flareHalfSize_ = 1000.0f * atm.number("SunFlareSize");
    const std::string reflection = atm.word("SunReflection");
    if (!reflection.empty()) reflection_ = load(files, reflection, reflectionSampler_);
    // The block's reflection size is 2000 x SunReflectionSize (x
    // the distance); the pass halves it and scales the sun's by 200000 x 2e-5.
    reflectionHalfSize_ = 0.5f * 2000.0f * atm.number("SunReflectionSize") * kDistance * 2e-5f;
}

Sun::~Sun() {
    for (gfx::MeshId m : {flareMesh_, reflectionMesh_}) {
        if (m) device_.destroyMesh(m);
    }
    for (gfx::TextureId t : {flare_, reflection_}) {
        if (t) device_.destroyTexture(t);
    }
}

gfx::TextureId Sun::load(core::GameFiles& files, const std::string& name, gfx::Sampler& sampler) {
    files.mount("textures.dat");
    auto data = files.read("textures\\" + core::toLower(name) + ".ddt");
    if (!data) data = files.read(core::toLower(name) + ".ddt");
    if (!data) {
        core::logWarning("no sun texture " + name);
        return 0;
    }
    const assets::DdtTexture t = assets::parseDdt(*data, name + ".ddt");
    sampler = samplerFor(t);
    return uploadTexture(device_, t);
}

void Sun::drawQuad(gfx::Device& device, gfx::MeshId& mesh, const std::array<core::Vec3, 4>& corners,
                   gfx::TextureId texture, const gfx::Sampler& sampler, const core::Vec3* test) {
    // Corners in the order (0,1), (0,0), (1,1), (1,0) of uv; white. With a
    // test point, all or nothing by the occlusion test (the sun's flare).
    std::vector<gfx::Vertex> v(4);
    const float uvs[4][2] = {{0, 1}, {0, 0}, {1, 1}, {1, 0}};
    for (size_t i = 0; i < 4; ++i) {
        v[i].position[0] = corners[i].x, v[i].position[1] = corners[i].y, v[i].position[2] = corners[i].z;
        v[i].normal[1] = 1;
        if (test) {
            v[i].normal[0] = test->x, v[i].normal[1] = test->y, v[i].normal[2] = test->z;
            v[i].uv2[0] = 2.0f;
        }
        v[i].colour[0] = v[i].colour[1] = v[i].colour[2] = v[i].colour[3] = 255;
        v[i].uv[0] = uvs[i][0], v[i].uv[1] = uvs[i][1];
    }
    if (mesh) device_.destroyMesh(mesh);
    mesh = device_.createMesh(v, {0, 1, 2, 2, 1, 3});
    gfx::DrawCall call;
    call.mesh = mesh;
    call.indexCount = 6;
    call.texture = texture;
    call.sampler = sampler;
    call.blend = gfx::BlendMode::Additive;
    call.shading = gfx::Shading::Unlit;
    call.fog = false;
    call.doubleSided = true;
    call.depthTest = false;
    call.occlusion = test != nullptr;
    device.draw(call);
}

void Sun::drawFlare(gfx::Device& device, const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up) {
    if (!flare_ || flareHalfSize_ <= 0.0f) return;
    const core::Vec3 p = eye - direction_ * kDistance;
    const core::Vec3 r = right * flareHalfSize_, u = up * flareHalfSize_;
    drawQuad(device, flareMesh_, {p - r - u, p - r + u, p + r - u, p + r + u}, flare_, flareSampler_, &p);
}

void Sun::drawReflection(gfx::Device& device, const core::Vec3& centre) {
    if (!reflection_ || reflectionHalfSize_ <= 0.0f) return;
    const core::Vec3 p = centre - direction_ * kDistance;
    const auto c = flareReflectionCorners(p, centre, reflectionHalfSize_);
    // flareReflectionCorners gives uv (0,0), (1,0), (0,1), (1,1); drawQuad
    // wants (0,1), (0,0), (1,1), (1,0).
    drawQuad(device, reflectionMesh_, {c[2], c[0], c[3], c[1]}, reflection_, reflectionSampler_);
}

} // namespace scene
