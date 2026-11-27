#include "scene/effects/light_flares.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr float kDegrees = 0.017452778f;  // the loader's degrees to radians
// The renderer's detail scale, 1 normally: it scales the
// fade distances.
constexpr float kDetail = 1.0f;
constexpr float kFullTo = 20000.0f * kDetail;    // full strength within 200 m
constexpr float kFadeOver = 10000.0f * kDetail;  // then gone 100 m later
constexpr float kReflectedWithin = 5000.0f;      // lamps reflect within 50 m
constexpr float kStreaksWithin = 20000.0f;       // streaks show within 200 m

// A flare vertex; `test` is the occlusion test's point (carried in the
// normal, gfx::DrawCall::occlusion), or none.
gfx::Vertex flareVertex(const core::Vec3& p, uint8_t alpha, float u, float v, const core::Vec3* test = nullptr) {
    gfx::Vertex out{};
    out.position[0] = p.x, out.position[1] = p.y, out.position[2] = p.z;
    out.normal[1] = 1;
    if (test) {
        out.normal[0] = test->x, out.normal[1] = test->y, out.normal[2] = test->z;
        out.uv2[0] = 1.0f;  // alpha x the share in front
    }
    out.colour[0] = out.colour[1] = out.colour[2] = 255;
    out.colour[3] = alpha;
    out.uv[0] = u, out.uv[1] = v;
    return out;
}

} // namespace

std::array<core::Vec3, 4> flareReflectionCorners(const core::Vec3& p, const core::Vec3& eye, float half) {
    // A billboard facing the
    // eye, turned 45 degrees: A = level axis across the view, B = n x A.
    const core::Vec3 toEye = eye - p;
    const float d = std::sqrt(core::dot(toEye, toEye));
    const core::Vec3 n = d > 0.0f ? toEye * (1.0f / d) : core::Vec3{0, 0, 1};
    const core::Vec3 a = core::normalize(core::Vec3{n.z, 0.0f, -n.x});
    const core::Vec3 b = core::cross(n, a);
    return {p - a * half, p - b * half, p + b * half, p + a * half};
}

LightFlares::~LightFlares() {
    for (Batch& b : batches_) {
        for (gfx::MeshId m : b.meshes) {
            if (m) device_.destroyMesh(m);
        }
    }
}

size_t LightFlares::batchFor(const std::string& texture) {
    // Flares with the same texture share a batch, as in the game.
    const std::string name = core::toLower(texture);
    auto it = std::find(batchTextures_.begin(), batchTextures_.end(), name);
    if (it != batchTextures_.end()) return size_t(it - batchTextures_.begin());
    Batch b;
    b.texture = materials_.texture(name, b.sampler);
    batches_.push_back(b);
    batchTextures_.push_back(name);
    return batches_.size() - 1;
}

size_t LightFlares::add(const assets::LightFlareDesc& desc, const core::Mat4& world) {
    Flare f;
    f.cosMin = std::cos(desc.falloffMin * kDegrees);
    f.cosMax = std::cos(desc.falloffMax * kDegrees);
    f.size = desc.size;
    f.offset = desc.offset;
    f.batch = batchFor(desc.texture);
    if (!desc.reflection.empty()) {
        f.reflectionBatch = long(batchFor(desc.reflection));
        f.reflectionHalf = desc.reflectionSize * 0.5f;
    }
    if (!desc.yReflection.empty()) {
        f.streakBatch = long(batchFor(desc.yReflection));
        f.streakSize[0] = desc.yReflectWidth;
        f.streakSize[1] = desc.yReflectHeight;
        f.streakAlpha[0] = desc.yReflectAlphaBottom;
        f.streakAlpha[1] = desc.yReflectAlphaTop;
    }
    flares_.push_back(f);
    place(flares_.size() - 1, world);
    return flares_.size() - 1;
}

void LightFlares::place(size_t index, const core::Mat4& world) {
    Flare& f = flares_[index];
    f.position = world.transformPoint({0, 0, 0});
    f.beam = core::normalize(core::Vec3{-world.m[1], -world.m[5], -world.m[9]});
}

void LightFlares::draw(const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up, float sinFov) {
    std::vector<std::vector<gfx::Vertex>> vertices(batches_.size());
    for (const Flare& f : flares_) {
        if (!f.enabled || !batches_[f.batch].texture) continue;
        const core::Vec3 toEye = eye - f.position;
        const float d = std::sqrt(core::dot(toEye, toEye));
        if (d <= 0.0f) continue;
        // The angle off the beam: full within FALLOFF_MIN, gone at FALLOFF_MAX.
        float t =
            f.cosMax != f.cosMin ? (core::dot(toEye * (1.0f / d), f.beam) - f.cosMin) / (f.cosMax - f.cosMin) : 0.0f;
        t = std::max(t, 0.0f);
        if (t > 1.0f) continue;
        const float fade = std::clamp(1.0f - (d - kFullTo) / kFadeOver, 0.0f, 1.0f);
        if (fade <= 1.0f / 255.0f) continue;
        // About SIZE across far away (shrinking on screen as 1/d); near the
        // camera 1/s (up to x5) keeps it from vanishing.
        const float p = d * sinFov;
        const float s = std::clamp(0.002f * p, 0.2f, 1.0f);
        const float half = p / (p + 2000.0f) * f.size * (1.0f - t) * 0.5f / s;
        const uint8_t alpha = uint8_t(std::lround((1.0f - t) * fade * 255.0f));
        // The occlusion test's point: OFFSET along the beam, out of the
        // lamp's own geometry (P - Y x OFFSET).
        const core::Vec3 test = f.position + f.beam * f.offset;

        // Corners as the Light Flare vertex shader spreads them: along the
        // camera's right and up axes; uv (0,0) at (-half, -half).
        const float corners[4][4] = {{-1, -1, 0, 0}, {1, -1, 1, 0}, {-1, 1, 0, 1}, {1, 1, 1, 1}};
        for (const auto& c : corners) {
            const core::Vec3 q = f.position + right * (c[0] * half) + up * (c[1] * half);
            vertices[f.batch].push_back(flareVertex(q, alpha, c[2], c[3], &test));
        }
    }
    drawBatches(vertices, Pass::Flares);
}

void LightFlares::drawReflections(const core::Vec3& centre) {
    // Per face of the cars'
    // environment cube: each lit flare with a reflection texture within 50 m,
    // white, no angle or distance fade.
    std::vector<std::vector<gfx::Vertex>> vertices(batches_.size());
    for (const Flare& f : flares_) {
        if (!f.enabled || f.reflectionBatch < 0) continue;
        const core::Vec3 toEye = centre - f.position;
        if (core::dot(toEye, toEye) > kReflectedWithin * kReflectedWithin) continue;
        const auto c = flareReflectionCorners(f.position, centre, f.reflectionHalf);
        const float uvs[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
        for (size_t k = 0; k < 4; ++k) {
            vertices[size_t(f.reflectionBatch)].push_back(flareVertex(c[k], 255, uvs[k][0], uvs[k][1]));
        }
    }
    drawBatches(vertices, Pass::Reflections);
}

void LightFlares::drawStreaks(const core::Vec3& eye, const core::Vec3& right, const core::Vec3& up,
                              const GroundQuery& ground) {
    std::vector<std::vector<gfx::Vertex>> vertices(batches_.size());
    for (Flare& f : flares_) {
        if (!f.enabled || f.streakBatch < 0) continue;
        const core::Vec3& p = f.position;
        if (!f.groundKnown || f.groundAt[0] != p.x || f.groundAt[1] != p.z) {
            // The highest ground on the light's vertical (from 500 m above
            // here); 0 without one.
            float y = 0.0f;
            f.ground = ground && ground(p.x, p.z, p.y + 50000.0f, y) ? y : 0.0f;
            f.groundAt[0] = p.x, f.groundAt[1] = p.z;
            f.groundKnown = true;
        }
        const core::Vec3 m = {p.x, f.ground - std::fabs(p.y - f.ground), p.z};  // the light mirrored below
        const core::Vec3 toEye = eye - m;
        const float d = std::sqrt(core::dot(toEye, toEye));
        if (d > kStreaksWithin || d <= 0.0f) continue;
        // The angle off the mirrored beam fades it out (no skip past MAX).
        const core::Vec3 axis = core::normalize(core::Vec3{f.beam.x, -f.beam.y, f.beam.z});
        float t =
            f.cosMax != f.cosMin ? (core::dot(toEye * (1.0f / d), axis) - f.cosMin) / (f.cosMax - f.cosMin) : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        const uint8_t bottom = uint8_t(std::lround((1.0f - t) * f.streakAlpha[0]));
        const uint8_t top = uint8_t(std::lround((1.0f - t) * f.streakAlpha[1]));
        // Camera-facing, as the Light Flare shader spreads it; uv (0, 0) at
        // the top left.
        const core::Vec3 x = right * (f.streakSize[0] * 0.5f), y = up * (f.streakSize[1] * 0.5f);
        auto& v = vertices[size_t(f.streakBatch)];
        v.push_back(flareVertex(m - x - y, bottom, 0, 1));
        v.push_back(flareVertex(m + x - y, bottom, 1, 1));
        v.push_back(flareVertex(m - x + y, top, 0, 0));
        v.push_back(flareVertex(m + x + y, top, 1, 0));
    }
    drawBatches(vertices, Pass::Streaks);
}

void LightFlares::drawBatches(const std::vector<std::vector<gfx::Vertex>>& vertices, Pass pass) {
    for (size_t i = 0; i < batches_.size(); ++i) {
        Batch& b = batches_[i];
        gfx::MeshId& mesh = b.meshes[int(pass)];
        if (mesh) device_.destroyMesh(mesh);
        mesh = 0;
        const std::vector<gfx::Vertex>& v = vertices[i];
        if (v.empty() || !b.texture) continue;
        std::vector<uint16_t> indices;
        for (size_t q = 0; q < v.size(); q += 4) {
            for (size_t k : {0, 1, 2, 2, 1, 3}) indices.push_back(uint16_t(q + k));
        }
        mesh = device_.createMesh(v, indices);
        // Program 0x11 Light Flare: texture x vertex colour, SRCALPHA/ONE,
        // no fog, no depth write, no culling; with occlusion queries no
        // depth test, the flares
        // faded by the test instead.
        gfx::DrawCall call;
        call.mesh = mesh;
        call.indexCount = uint32_t(indices.size());
        call.texture = b.texture;
        call.sampler = b.sampler;
        call.blend = gfx::BlendMode::Additive;
        call.shading = gfx::Shading::Prelit;
        call.fog = false;
        call.doubleSided = true;
        call.depthTest = false;
        call.occlusion = pass == Pass::Flares;
        device_.draw(call);
    }
}

} // namespace scene
