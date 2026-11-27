#include "scene/effects/ground_rush_effect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace scene {

namespace {

constexpr int kMaxCards = 500;         // what the Xbox game holds
constexpr float kJump = 1.0e6f;        // a camera move of over 10 m in a frame
constexpr float kAhead = 0.707f;       // x RANDOM_DRIFT ahead and to the side
constexpr float kScatter = 1.5f;       // the square cards wait in (x RANDOM_DRIFT)
constexpr float kGroundFrom = 1.0e6f;  // the ground ray's start
constexpr float kGroundSink = 2.0f;    // cm into the ground
constexpr float kUprightSink = 10.0f;  // ... and more for upright ones
constexpr float kLitScale = 0.75f;
constexpr float kAlpha = 192.0f;
constexpr float kNightAlpha = 150.0f;
constexpr float kTwoPi = 6.2831855f;

// Which slot shows on each collision surface type:
// 0 tarmac and 3 the litter; 1 sand, 2 grass, 4, 5 the scrub.
constexpr int kSlotForSurface[6] = {0, 1, 1, 0, 1, 1};

uint8_t toByte(float v) {
    return uint8_t(std::clamp(int(v), 0, 255));  // the game's ftol, then a byte
}

} // namespace

GroundRushEffect::GroundRushEffect(const assets::EffectDef& def, EffectContext& context)
    : ParticleEffect(def),
      groundSurface_(context.groundSurface),
      wall_(context.wall),
      lightMap_(context.lightMap),
      radius_(def.randomDrift),
      height_(std::fabs(def.bounciness)),
      upsideDown_(def.bounciness < 0),
      night_(context.night),
      cards_(size_t(std::clamp(def.points, 0, kMaxCards))),
      material_(context.materials.get(def.material)),
      batch_(context.device) {
    // Each card's cell of the bitmap, 4 across (the constructor).
    const int cells = std::max(1, def.textures);
    const float cw = 1.0f / float(((cells - 1) & 3) + 1), ch = 1.0f / float(((cells - 1) >> 2) + 1);
    for (Card& card : cards_) {
        if (cells <= 1) {
            card.cell[2] = card.cell[3] = 1;
            continue;
        }
        const int cell = int(random_() % 32768) % cells;
        card.cell[0] = float(cell & 3) * cw;
        card.cell[1] = float(cell >> 2) * ch;
        card.cell[2] = card.cell[0] + cw;
        card.cell[3] = card.cell[1] + ch;
    }
}

void GroundRushEffect::place(Card& card, const core::Vec3& eye, const core::Vec3& motion, bool jumped,
                             const EffectFrame& frame) {
    float size = def_.startSize + unit() * def_.growthRate;
    core::Vec3 p;
    bool hit = false;
    if (!jumped) {
        // From ahead along the motion, a line to a random side; a wall on it
        // is where the litter gathers.
        const float k = radius_ * kAhead;
        const core::Vec3 n = motion * (1.0f / (std::sqrt(core::dot(motion, motion)) + 1.1920929e-7f));
        const core::Vec3 from = eye + n * k;
        core::Vec3 side{n.z * k, 0, -n.x * k};
        if (random_() & 1) side = side * -1.0f;
        core::Vec3 at;
        if (wall_ && wall_(from, from + side, at)) {
            const float u = unit(), f = u * u * u;
            p = at - side * (def_.followFade * f);
            size *= 1.0f - f;
            hit = true;
        }
    }
    if (!hit) {
        // Somewhere near, unseen, until it is left behind.
        size = 0;
        const float x = unit() - 0.5f, z = unit() - 0.5f;
        p = eye + core::Vec3{x * radius_ * kScatter, 0, z * radius_ * kScatter};
    }
    float y = 0;
    int surface = 0;
    const bool ground = groundSurface_ && groundSurface_(p.x, p.z, kGroundFrom, y, surface);
    if (ground) p.y = y;
    p.y -= kGroundSink;
    if (!ground || surface < 0 || surface > 5 || kSlotForSurface[surface] != slot_) size = 0;

    // By day lit by the light map where it lies: 0.75 x (shade to lit by
    // the light), alpha 192; at night half of lit + shade, alpha 150.
    if (night_) {
        for (int c = 0; c < 3; ++c)
            card.colour[c] = toByte(std::min((frame.colour[c] + frame.shade[c]) * 0.5f, 255.0f));
        card.colour[3] = toByte(kNightAlpha);
    } else {
        const float light = lightMap_ ? lightMap_->sample(p.x, p.z) : 1.0f;
        for (int c = 0; c < 3; ++c) {
            card.colour[c] = toByte((frame.shade[c] * (1.0f - light) + frame.colour[c] * light) * kLitScale);
        }
        card.colour[3] = toByte(kAlpha);
    }

    // A random yaw; the edge that carries the height depends on BOUNCINESS's
    // sign (upright ones sink a further 10 cm).
    const float angle = float(random_() % 32768) * (kTwoPi / 32767.0f);
    const float a = std::cos(angle) * size, b = std::sin(angle) * size;
    if (upsideDown_) {
        card.axis = {a, 0, b};
        card.other = {-b, size, a};
    } else {
        card.axis = {a, size, b};
        card.other = {-b, 0, a};
        p.y -= kUprightSink;
    }
    card.position = p;
    card.shown = size > 0;
}

void GroundRushEffect::draw(gfx::Device& device, const EffectFrame& frame) {
    // The camera's move since the last frame; a jump (or the first
    // frame) re-places every card.
    const core::Vec3 eye = frame.eye;
    const core::Vec3 motion = haveEye_ ? eye - lastEye_ : core::Vec3{};
    const bool jumped = !haveEye_ || motion.x * motion.x + motion.z * motion.z > kJump;
    const float reach = 2.0f * radius_ * radius_;
    for (Card& card : cards_) {
        const float dx = card.position.x - eye.x, dz = card.position.z - eye.z;
        if (jumped || dx * dx + dz * dz > reach) place(card, eye, motion, jumped, frame);
    }
    lastEye_ = eye;
    haveEye_ = true;

    // Two triangles a card, folded along the vertical edge at its foot, as
    // the Xbox strip's (v0, v1, v2), (v1, v2, v3).
    batch_.begin();
    for (const Card& card : cards_) {
        if (!card.shown) continue;
        const core::Vec3& q = card.position;
        const float top = height_ * card.axis.y;
        const core::Vec3 v0 = q + core::Vec3{card.axis.x, top, card.axis.z};
        const core::Vec3 v1 = q + core::Vec3{0, top, 0};
        const core::Vec3 v2 = q + core::Vec3{0, height_ * card.other.y, 0};
        const core::Vec3 v3 = q + core::Vec3{card.other.x, top, card.other.z};
        batch_.add(v0, v1, v2, v3, card.colour);
        const float u0 = card.cell[0], t0 = card.cell[1], u1 = card.cell[2], t1 = card.cell[3];
        batch_.setLastUvs(u1, t0, u1, t1, u0, t0, u0, t1);
    }
    batch_.draw(device, material_);
}

} // namespace scene
