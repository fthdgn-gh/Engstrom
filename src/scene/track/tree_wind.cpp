#include "scene/track/tree_wind.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>

namespace scene {

namespace {

constexpr float kMagnitudeScale = 0.01f;          // the magnitude properties' unit
constexpr float kDiffuseScale = 255.0f / 128.0f;  // "2x": byte / 128
constexpr float kAmbientScale = 255.0f / 64.0f;   // "4x": byte / 64
constexpr float kTurn = 6.2831853f;               // phases: rand x 2 pi / 32768

} // namespace

TreeWind TreeWind::make(const Properties& p, uint32_t seed) {
    TreeWind w;
    for (int c = 0; c < 3; ++c) {
        // SetProperty keeps Max - Min for the shader.
        w.diffuseMin[c] = p.diffuseMin[c] * kDiffuseScale;
        w.diffuseRange[c] = (p.diffuseMax[c] - p.diffuseMin[c]) * kDiffuseScale;
        w.ambientMin[c] = p.ambientMin[c] * kAmbientScale;
        w.ambientRange[c] = (p.ambientMax[c] - p.ambientMin[c]) * kAmbientScale;
    }
    // The wind table: per vector three magnitudes (x and z from the XZ pair, y
    // from the Y pair), three speeds and three phases, each uniform.
    const float lo[3] = {p.minXZ * kMagnitudeScale, p.minY * kMagnitudeScale, p.minXZ * kMagnitudeScale};
    const float hi[3] = {p.maxXZ * kMagnitudeScale, p.maxY * kMagnitudeScale, p.maxXZ * kMagnitudeScale};
    std::minstd_rand random(seed ? seed : 1);
    auto u = [&] { return float(random() - random.min()) / float(random.max() - random.min()); };
    for (int v = 0; v < 4; ++v) {
        for (int c = 0; c < 3; ++c) w.magnitude[v][c] = lo[c] + (hi[c] - lo[c]) * u();
        for (int c = 0; c < 3; ++c) w.speed[v][c] = p.minSpeed + (p.maxSpeed - p.minSpeed) * u();
        for (int c = 0; c < 3; ++c) w.phase[v][c] = u() * kTurn;
    }
    return w;
}

void TreeWind::sway(double seconds, float out[4][3]) const {
    for (int v = 0; v < 4; ++v) {
        for (int c = 0; c < 3; ++c) {
            out[v][c] = float(std::sin(seconds * speed[v][c] + phase[v][c])) * magnitude[v][c];
        }
    }
}

void TreeWind::light(const float weights[4], float diffuse[3], float ambient[3]) const {
    for (int c = 0; c < 3; ++c) {
        diffuse[c] = diffuseMin[c] + weights[0] * diffuseRange[c];
        ambient[c] = ambientMin[c] + weights[1] * ambientRange[c];
    }
}

bool TreeWind::moves() const {
    for (const auto& m : magnitude) {
        for (float c : m) {
            if (c != 0.0f) return true;
        }
    }
    return false;
}

std::array<float, 4> treeWeights(const core::Vec3& position) {
    uint32_t h = 2166136261u;  // FNV-1a over the position's bits
    for (float f : {position.x, position.y, position.z}) {
        uint32_t bits;
        std::memcpy(&bits, &f, sizeof bits);
        for (int i = 0; i < 4; ++i) h = (h ^ ((bits >> (8 * i)) & 0xffu)) * 16777619u;
    }
    std::minstd_rand random(h ? h : 1);
    std::array<float, 4> w{};
    for (float& v : w) v = float(random() - random.min()) / float(random.max() - random.min());
    return w;
}

} // namespace scene
