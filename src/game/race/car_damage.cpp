#include "game/race/car_damage.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kYawCells = 8.0f / kPi;    // cells a radian round the car (22.5-degree wedges)
constexpr float kRollCells = 16.0f / kPi;  // ... and over it (11.25-degree wedges)

constexpr float kDamageImpulse = 400.0f;  // knocks below this dent nothing
constexpr float kPerImpulse = 0.003f;     // amount per impulse above it
constexpr float kAiShare = 1.5f;          // AI cars take more
constexpr float kHitSize = 50.0f;         // a knock is dealt in hits of at most this
constexpr float kScatter = 50.0f;         // the hits land within +-25 cm
constexpr float kCellCap = 20.0f;         // a cell's dent at most
constexpr float kAroundShare = 0.4f;      // the cells round a hit take this share
constexpr float kLeak = 0.995f;           // the tank, per frame
constexpr float kPull = 0.05f;            // the steering pull, per frame

} // namespace

void DentGrid::setOldDent(int cell, float old) {
    cells_[size_t(cell)].old = old;
    if (old > 0.0f) cells_[size_t(cell)].exists = true;
}

void DentGrid::clearRecent() {
    for (Cell& c : cells_) c.dent = 0;
}

void DentGrid::link() {
    // The cells round each that exist, in the game's order (it matters
    // where a cap is reached): (yaw - 1, roll), (yaw + 1, roll), the row
    // before (yaw, yaw - 1, yaw + 1), then the row after; round the car
    // wrapping, over it not.
    for (std::vector<int>& a : around_) a.clear();
    for (int yaw = 0; yaw < kSide; ++yaw) {
        for (int roll = 0; roll < kSide; ++roll) {
            const int at = yaw * kSide + roll;
            if (!cells_[size_t(at)].exists) continue;
            const auto add = [&](int dy, int dr) {
                const int y = (yaw + dy + kSide) % kSide, r = roll + dr;
                if (r < 0 || r >= kSide) return;
                if (cells_[size_t(y * kSide + r)].exists) around_[size_t(at)].push_back(y * kSide + r);
            };
            add(-1, 0), add(1, 0);
            add(0, -1), add(-1, -1), add(1, -1);
            add(0, 1), add(-1, 1), add(1, 1);
        }
    }
}

void DentGrid::clear() {
    cells_.fill({});
    for (std::vector<int>& a : around_) a.clear();
    partTotals_ = {};
}

int dentCell(core::Vec3 p) {
    constexpr int kSide = 16;  // cells round the car and over it
    // Yaw round the car picks the column: 0..7 the left side back to front,
    // 8..15 the right side front to back. Roll picks the row, counted on
    // from the left side's on the right. Both cut to whole cells (the game's
    // conversion chops: a Poor car's saved cells show it).
    int yaw = int((std::atan2(p.x, p.z) + kPi) * kYawCells);
    int roll = int((std::atan2(p.x, p.y) + kPi) * kRollCells);
    if (yaw < 0) {
        yaw = 0;
    } else if (yaw >= kSide / 2) {
        yaw = std::min(yaw, kSide - 1);
        roll -= kSide;
    }
    return yaw * kSide + std::clamp(roll, 0, kSide - 1);
}

void DentGrid::build(const DamageShape& shape) {
    clear();
    for (const DamageShape::Mesh& mesh : shape.meshes) {
        for (const core::Vec3& p : mesh.points) {
            Cell& c = cells_[size_t(dentCell(p))];
            c.exists = true;
            if (mesh.part < 0) continue;
            ++c.partVertices[size_t(mesh.part)];
            ++partTotals_[size_t(mesh.part)];
        }
    }
    link();
}

int DentGrid::cellAt(core::Vec3 point) const {
    const int at = dentCell(point);
    return cells_[size_t(at)].exists ? at : -1;
}

void DentGrid::dent(int cell, core::Vec3 direction, float amount, std::array<float, kParts>& parts,
                    std::array<float, kParts>& hits, std::vector<Dent>& log) {
    Cell& c = cells_[size_t(cell)];
    for (size_t p = 0; p < size_t(kParts); ++p) {
        if (c.partVertices[p] > 0) hits[p] += amount * float(c.partVertices[p]) / float(partTotals_[p]);
    }
    if (c.old + c.dent >= kCellCap) return;
    const float took = std::min(amount, kCellCap - c.old - c.dent);
    c.dent += took;
    log.push_back({cell, direction, took, c.old + c.dent});
    for (size_t p = 0; p < size_t(kParts); ++p) {
        if (c.partVertices[p] > 0) parts[p] += c.dent * float(c.partVertices[p]) / float(partTotals_[p]);
    }
}

void CarDamage::setShape(const DamageShape& shape) {
    grid_.build(shape);
    parts_ = {};
    hits_ = {};
    partNode_ = shape.partNode;
    partOrigin_ = shape.partOrigin;
    hasFront_ = shape.front;
    hasRear_ = shape.rear;
    hasBonnet_ = shape.bonnet;
}

float CarDamage::knock(const Knock& k, bool ai, CarDamage* other) {
    // docs/formats/damage.md, "Knocks".
    const float impulse = k.upsideDown ? 3.0f * k.impulse : k.impulse;
    if (impulse <= kDamageImpulse) return 0.0f;
    float amount = (impulse - kDamageImpulse) * kPerImpulse + 1.0f + std::max(k.normal.z, 0.0f);
    if (ai) amount *= kAiShare;
    const float total = amount;

    // Dealt in full hits after the remainder, each scattered round the contact.
    const int full = int(amount / kHitSize);
    if (full > 0) amount -= kHitSize * float(full);
    const int hits = std::max(full, 1);
    for (int i = 0; i < hits; ++i) {
        const auto scatter = [this] { return (float(random_.next()) / 32767.0f - 0.5f) * kScatter; };
        const float sx = scatter(), sy = scatter(), sz = scatter();
        const core::Vec3 at{k.point.x + sx, k.point.y + sy, k.point.z + sz};
        hit(at, k.normal, amount);
        if (other) other->hit(at * -1.0f, k.normal * -1.0f, amount);
        amount = kHitSize;
    }
    return total;
}

void CarDamage::replaySaved(const std::array<float, DentGrid::kCells>& cells) {
    for (int k = 0; k < DentGrid::kCells; ++k) {
        if (cells[size_t(k)] > 0.0f) grid_.setOldDent(k, cells[size_t(k)]);
    }
    grid_.link();
    for (int k = 0; k < DentGrid::kCells; ++k) {
        const float old = grid_.oldDent(k);
        if (old == 0.0f) continue;
        // Its own damage aside while it takes the hit; a random direction
        // from three draws (second, first, third: x, y, z).
        grid_.setOldDent(k, 0.0f);
        const float r1 = float(random_.next()), r2 = float(random_.next()), r3 = float(random_.next());
        core::Vec3 d{r2 / 32767.0f - 0.5f, r1 / 32767.0f - 0.5f, r3 / 32767.0f - 0.5f};
        d = d * (1.0f / (std::sqrt(core::dot(d, d)) + 1.1920929e-7f));
        for (int n : grid_.around(k)) grid_.dent(n, d, 0.25f * old, parts_, hits_, dents_);
        grid_.dent(k, d, 0.5f * old, parts_, hits_, dents_);
        grid_.setOldDent(k, old);
    }
    grid_.clearRecent();
    for (float& s : hits_) s *= 0.2f;
}

void CarDamage::hit(core::Vec3 point, core::Vec3 direction, float amount) {
    // The cells round the hit take their share first, then the cell itself.
    const int cell = grid_.cellAt(point);
    if (cell < 0) return;
    for (int n : grid_.around(cell)) grid_.dent(n, direction, amount * kAroundShare, parts_, hits_, dents_);
    grid_.dent(cell, direction, amount, parts_, hits_, dents_);
}

void CarDamage::update(float& steering, float& nitroLeft, float& turbo, bool hasTurbo, bool hasNitro, bool player) {
    // docs/formats/damage.md, "What fails".
    const float f = part(DamageShape::FrontBumper), r = part(DamageShape::RearBumper), b = part(DamageShape::Bonnet);
    if (f > 0.8f) headlights_ = true;
    if (r > 0.5f) brakeLights_ = true;
    if (r > reversingAt_) reversing_ = true;
    if (!steering_) {
        if (hasFront_ && hasRear_ && f > 0.99f && (!hasBonnet_ || b > 0.99f) && r > 0.99f) {
            steering_ = true;
            pullRight_ = (random_.next() & 1) != 0;
        }
    } else if (player) {
        // The pull, once, on a human's steering: the opponents' steering is
        // written after the damage's pull every frame, so theirs is lost.
        const float pull = pullRight_ ? kPull : -kPull;
        steering = std::clamp(steering + pull, -1.0f, 1.0f);
    }
    if (hasTurbo && !turbo_ && f > 0.99f && b > 0.99f && r > 0.5f) {
        turbo_ = true;
        turbo = 1.0f;  // no boost
    }
    // The neon: damaged, then gone (one step apart at least).
    if (!neonDamaged_) {
        if (f > 0.5f) neonDamaged_ = true;
    } else if (f > 0.99f) {
        neonGone_ = true;
    }
    if (hasNitro) {
        if (!leak_) {
            if (f > 0.99f && nitroLeft != 0.0f) leak_ = true;
        } else if (player) {
            nitroLeft *= kLeak;
        }
    }
}

} // namespace game
