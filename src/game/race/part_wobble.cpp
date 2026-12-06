#include "game/race/part_wobble.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kSoftness = 1.2f;    // the same for every part
constexpr float kRate = 4.0f;        // the swing's rate, over (damage / softness + 0.0125)
constexpr float kJoltOver = 20.0f;   // cm/s of velocity change a step, across the ground
constexpr float kJoltKick = 0.001f;  // x damage / softness

struct PartRule {
    float swing;  // the speed's share; the turn is held within 100 x it
    bool x, y, z;
};
// FBUMP, RBUMP, BONNET, SSKIRT_L, SSKIRT_R.
constexpr PartRule kRules[PartWobble::kParts] = {
    {3e-4f, true, true, true},  {2e-4f, true, true, true},  {3e-4f, true, false, false},
    {3e-4f, true, false, true}, {3e-4f, true, false, true},
};

float wrapPi(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

} // namespace

void PartWobble::step(const core::Mat4& placement, const CarDamage& damage, float dt) {
    if (dt <= 0.0f) return;
    for (int i = 0; i < kParts; ++i) {
        const auto part = DamageShape::Part(i);
        State& st = parts_[size_t(i)];
        if (!damage.hasPartNode(part)) continue;
        const PartRule& rule = kRules[i];
        const float s = damage.looseness(part);
        st.phase = wrapPi(st.phase + dt * kRate / (s / kSoftness + 0.0125f));
        const float w =
            -std::fabs(std::sin(st.phase) + std::sin(0.3f * st.phase)) / kSoftness * s * dt * rule.swing * st.speed;
        core::Vec3 a{w, w, w};
        if (st.jolt > kJoltOver) {
            const float k = kJoltKick * s / kSoftness;
            a = a + core::Vec3{st.velocityChange.y, st.velocityChange.z, st.velocityChange.x} * k;
        }
        const float limit = 100.0f * rule.swing;
        st.angles = {rule.x ? std::clamp(a.x, -limit, limit) : 0.0f, rule.y ? std::clamp(a.y, -limit, limit) : 0.0f,
                     rule.z ? std::clamp(a.z, -limit, limit) : 0.0f};

        // Then the node's motion, for the next step (a world position, cm).
        const core::Vec3 p = placement.transformPoint(damage.partNode(part));
        if (!st.started) {
            st.started = true;
            st.lastPosition = p;
            continue;
        }
        const core::Vec3 v = (p - st.lastPosition) * (1.0f / dt);
        st.velocityChange = v - st.lastVelocity;
        st.speed = std::sqrt(core::dot(st.lastVelocity, st.lastVelocity));
        st.jolt = std::hypot(st.velocityChange.x, st.velocityChange.z);
        st.lastVelocity = v;
        st.lastPosition = p;
    }
}

} // namespace game
