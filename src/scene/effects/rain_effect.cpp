#include "scene/effects/rain_effect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr uint8_t kAlpha = 0x38;        // the drops' alpha
constexpr uint8_t kSplashAlpha = 0x80;  // the splashes'

// A colour channel rounded to a byte (the game does not clamp; here clamped).
uint8_t toByte(float v) {
    return uint8_t(std::clamp(std::lround(v), 0L, 255L));
}

// rand() / 32767 in the game: 0..1.
float unit(std::minstd_rand& random) {
    return float(random() % 32768) / 32767.0f;
}

} // namespace

RainEffect::RainEffect(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def),
      points_(std::max(0, def.points)),
      height_(def.startSize),
      width_(std::fabs(def.bounciness)),
      distance_(def.randomDrift),
      material_(context.materials.get(def.material)),
      batch_(context.device) {}

void RainEffect::draw(gfx::Device& device, const EffectFrame& frame) {
    batch_.begin();

    // How far the camera moved since the last frame: the top
    // of every streak is displaced by it.
    const core::Vec3 moved = hasPrevious_ ? frame.eye - previousEye_ : core::Vec3{};
    previousEye_ = frame.eye;
    hasPrevious_ = true;

    const int count = int(float(points_) * std::clamp(amount_, 0.0f, 1.0f));
    if (count <= 0) return;

    const float r = distance_;
    const core::Vec3 side = frame.right * width_;
    const core::Vec3 up = moved + core::Vec3{0, height_, 0};
    const uint8_t rgba[4] = {toByte(frame.colour[0]), toByte(frame.colour[1]), toByte(frame.colour[2]), kAlpha};
    for (int i = 0; i < count; ++i) {
        // The game draws three numbers in this order: the height's, then
        // the two across.
        const float a = unit(random_);
        const float b = unit(random_) - 0.5f;
        const float c = unit(random_) - 0.5f;
        const core::Vec3 base = frame.eye + frame.forward * r + core::Vec3{b, (a - 0.5f) * 0.75f, c} * (r * 1.5f);
        batch_.add(base, base + up, base + side, base + side + up, rgba);
    }
    batch_.draw(device, material_);
}

RainSplashes::RainSplashes(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def),
      frames_(std::max(1, def.textures)),
      rate_(def.followFade),
      height_(def.startSize),
      width_(std::fabs(def.bounciness)),
      distance_(def.randomDrift),
      ground_(context.ground),
      material_(context.materials.get(def.material)),
      batch_(context.device),
      splashes_(size_t(std::max(0, def.points))) {
    // Each starts at a random frame.
    for (Splash& s : splashes_) s.frame = float(random_() % 32768 % uint32_t(frames_));
}

void RainSplashes::place(Splash& s, const core::Vec3& eye, const core::Vec3& moved) {
    // A random spot: two numbers, the first for z, then x; dropped onto the
    // topmost surface (the game's ground query looks down from y = 1e6: under a bridge
    // the splashes land on it, out of sight).
    const float a = unit(random_);
    const float b = unit(random_);
    const float r = distance_;
    const core::Vec3 offset{(b - 0.5f) * 1.5f * r, 0.0f, (a - 0.5f) * 1.5f * r};
    core::Vec3 p = eye + moved * 0.1f + offset;
    float y = 0;
    s.placed = ground_ && ground_(p.x, p.z, 1e6f, y);
    if (!s.placed) {  // again at half the distance
        p = p - offset * 0.5f;
        s.placed = ground_ && ground_(p.x, p.z, 1e6f, y);
    }
    s.position = {p.x, y - 2.0f, p.z};  // 2 cm into the ground
}

void RainSplashes::draw(gfx::Device& device, const EffectFrame& frame) {
    batch_.begin();

    const core::Vec3 moved = hasPrevious_ ? frame.eye - previousEye_ : core::Vec3{};
    // A cut: the camera moved more than 10 m across in a frame.
    const bool jumped = !hasPrevious_ || moved.x * moved.x + moved.z * moved.z > 1.0e6f;
    previousEye_ = frame.eye;
    hasPrevious_ = true;

    const int count = std::min(int(splashes_.size()), int(float(splashes_.size()) * std::clamp(amount_, 0.0f, 1.0f)));
    if (count <= 0) return;

    const int columns = ((frames_ - 1) & 3) + 1, rows = ((frames_ - 1) >> 2) + 1;
    const float cellU = 1.0f / float(columns), cellV = 1.0f / float(rows);
    const core::Vec3 side = frame.right * width_;
    const core::Vec3 up{0, height_, 0};
    const float step = rate_ * frame.seconds * 60.0f;
    const uint8_t rgba[4] = {toByte(frame.colour[0]), toByte(frame.colour[1]), toByte(frame.colour[2]), kSplashAlpha};

    for (int i = 0; i < count; ++i) {
        Splash& s = splashes_[size_t(i)];
        int cell = int(std::lround(s.frame));
        if (cell >= frames_) {
            s.frame = 0;
            cell = 0;
        }
        s.frame += step;
        if (jumped || cell == 0) place(s, frame.eye, moved);
        if (!s.placed) continue;
        const float u0 = float(cell & 3) * cellU, v0 = float(cell >> 2) * cellV;
        batch_.add(s.position, s.position + up, s.position + side, s.position + side + up, rgba, u0, v0, u0 + cellU,
                   v0 + cellV);
    }
    batch_.draw(device, material_);
}

} // namespace scene
