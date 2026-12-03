#include "scene/effects/leaves_effect.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr float kTwoPi = 6.2831853f;
constexpr float kGroundLift = 2.0f;     // cm above the ground
constexpr float kReprobe = 90000.0f;    // re-find the ground after 3 m
constexpr float kLodDistance = 6.0e6f;  // x LOD_OFF_MUL, horizontal distance^2
constexpr float kSpin = 10.0f;          // tumbling: 10 x S_i rad/s
constexpr float kLyingLight = 0.5f;
constexpr float kLitScale = 0.75f;
constexpr float kShadeScale = 0.4f;
constexpr float kStep = 1.0f / 60.0f;   // the game's per-frame constants, at 60 frames a second

float unit(std::minstd_rand& r) {  // u(): 0..1
    return float(r() % 32768) / 32767.0f;
}

// The per-index angles every patch shares (3000 entries, made once by the
// first patch): yaw A, tilt B and spin S in [0.25, 0.75].
struct Tables {
    std::vector<std::array<float, 3>> a;  // A, B, S
    Tables() {
        std::minstd_rand r(7);
        for (int i = 0; i < 3000; ++i) a.push_back({unit(r) * kTwoPi, unit(r) * kTwoPi, unit(r) * 0.5f + 0.25f});
    }
};
const Tables& tables() {
    static const Tables t;
    return t;
}

uint8_t toByte(float v) {
    return uint8_t(std::clamp(v, 0.0f, 255.0f));
}

} // namespace

LeavesEffect::LeavesEffect(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def),
      radius_((1.0f + 0.4f * context.detail) * def.randomDrift),
      ground_(context.ground),
      lightMap_(context.lightMap),
      pieces_(size_t(std::max(0, std::min(def.points, 3000)))),
      material_(context.materials.get(def.material)),
      batch_(context.device) {}

bool LeavesEffect::probe(Piece& p) {
    float y = 0;
    if (!ground_ || !ground_(p.position.x, p.position.z, p.position.y, y)) return false;
    p.ground = y + kGroundLift;
    p.probed = p.position;
    // The track's light map (the .sqh), 1 without one.
    p.light = lightMap_ ? lightMap_->sample(p.position.x, p.position.z) : 1.0f;
    return true;
}

void LeavesEffect::place(Piece& p, float height) {
    const core::Vec3 offset{(unit(random_) * 0.5f - 0.25f) * radius_, height, (unit(random_) * 0.5f - 0.25f) * radius_};
    p.position = position_ + offset;
    p.alive = true;
    if (!probe(p)) {  // again at half the offset
        p.position = p.position - offset * 0.5f;
        if (!probe(p)) {
            p.alive = false;
            return;
        }
    }
}

void LeavesEffect::placeAll() {
    for (size_t i = 0; i < pieces_.size(); ++i) {
        Piece& p = pieces_[i];
        p.velocity = {};
        p.size = def_.startSize + unit(random_) * def_.growthRate;
        const float phi = unit(random_) * kTwoPi;
        p.drift = core::Vec3{std::sin(phi), 0, std::cos(phi)} * (0.05f * def_.randomDrift);
        place(p, radius_);
        if (p.alive) p.position.y = p.ground;  // lying on the ground
    }
}

void LeavesEffect::step(float dt, const EffectFrame& frame) {
    const auto& table = tables().a;
    const float r2 = radius_ * radius_;
    for (size_t i = 0; i < pieces_.size(); ++i) {
        Piece& p = pieces_[i];
        if (!p.alive) continue;
        // Velocity, per frame: damped towards the wind while in
        // the air, with gravity and the flutter of a flat piece; lying ones
        // keep still (cars do not lift them).
        const float flat = std::fabs(std::cos(kSpin * table[i][2] * frame.time + table[i][0]) *
                                     std::cos(kSpin * table[i][2] * frame.time + table[i][1]));
        p.velocity = p.velocity * (1.0f - def_.windResistance);
        float f = 0;
        if (p.position.y > p.ground) {
            p.velocity = p.velocity + windAt(p.position, {}, frame) * def_.windResistance;
            p.velocity.y -= def_.gravity + (0.7f - flat) * 20.0f;
            f = flat;
        }
        p.position = p.position + (p.velocity + p.drift * f) * dt;

        // Strayed too far, or now and then: back up into the sky.
        const float dx = p.position.x - position_.x, dz = p.position.z - position_.z;
        if (dx * dx + dz * dz > r2 || unit(random_) < def_.emitInterval) place(p, radius_ * 0.5f);
        if (!p.alive) continue;

        // The ground: found again after 3 m; landing stops the piece.
        const float px = p.position.x - p.probed.x, pz = p.position.z - p.probed.z;
        if (px * px + pz * pz > kReprobe && !probe(p)) {
            place(p, radius_ * 0.5f);
            if (!p.alive) continue;
        }
        if (p.position.y < p.ground) {
            p.position.y = p.ground;
            p.velocity = {};
        }
    }
}

void LeavesEffect::draw(gfx::Device& device, const EffectFrame& frame) {
    batch_.begin();
    if (pieces_.empty()) return;
    // Within 122.5 m (LOD_OFF_MUL 25) only; beyond, the pieces freeze.
    const float dx = frame.eye.x - position_.x, dz = frame.eye.z - position_.z;
    if (dx * dx + dz * dz > kLodDistance * def_.lodOffMul) return;

    stepTime_ += frame.seconds;
    for (int n = 0; stepTime_ >= kStep && n < 6; ++n) {
        step(kStep, frame);
        stepTime_ -= kStep;
    }
    stepTime_ = std::min(stepTime_, kStep);

    // Lit = 0.75 (manager lit + COLOUR_START), shade = 0.4 (manager shade +
    // COLOUR_START), mixed by the light: the light map's x how it faces.
    float lit[3], shade[3];
    for (int c = 0; c < 3; ++c) {
        lit[c] = kLitScale * (frame.colour[c] + def_.colourStart[size_t(c)]);
        shade[c] = kShadeScale * (frame.shade[c] + def_.colourStart[size_t(c)]);
    }
    const int cells = std::max(1, def_.textures);
    const int columns = ((cells - 1) & 3) + 1, rows = ((cells - 1) >> 2) + 1;
    const float cw = 1.0f / float(columns), ch = 1.0f / float(rows);
    const auto& table = tables().a;

    for (size_t i = 0; i < pieces_.size(); ++i) {
        const Piece& p = pieces_[i];
        if (!p.alive) continue;
        core::Vec3 a1, a2;
        float f;
        const float s = p.size;
        if (p.position.y <= p.ground) {
            // Lying flat at its own yaw.
            a1 = core::Vec3{std::cos(table[i][0]), 0, std::sin(table[i][0])} * s;
            a2 = core::Vec3{-std::sin(table[i][0]), 0, std::cos(table[i][0])} * s;
            f = kLyingLight * p.light;
        } else {
            // Tumbling with the global clock.
            const float theta = kSpin * table[i][2] * frame.time;
            const float alpha = theta + table[i][0], beta = theta + table[i][1];
            a1 = core::Vec3{std::cos(beta), -std::sin(beta), 0} * s;
            a2 = core::Vec3{std::sin(alpha) * std::sin(beta), std::sin(alpha) * std::cos(beta), std::cos(alpha)} * s;
            f = p.light * std::fabs(std::cos(alpha) * std::cos(beta));
        }
        const uint8_t colour[4] = {toByte(lit[0] * f + shade[0] * (1 - f)), toByte(lit[1] * f + shade[1] * (1 - f)),
                                   toByte(lit[2] * f + shade[2] * (1 - f)), 255};
        const int cell = int(i % size_t(cells));
        const float u0 = float(cell & 3) * cw, v0 = float(cell >> 2) * ch, u1 = u0 + cw, v1 = v0 + ch;
        // v0 = p + a1, v1 = p + a2, v2 = p - a2, v3 = p - a1; triangles
        // (0, 1, 2), (3, 2, 1) as QuadBatch's.
        batch_.add(p.position + a1, p.position + a2, p.position - a2, p.position - a1, colour);
        if (i == 0) {
            batch_.setLastUvs(u0, v0, u1, v0, u0, v1, u1, v1);
        } else {
            batch_.setLastUvs(u0, v1, u0, v0, u1, v1, u1, v0);
        }
    }
    batch_.draw(device, material_);
}

} // namespace scene
