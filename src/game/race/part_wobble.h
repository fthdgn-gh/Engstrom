#pragma once

// A damaged car's loose body parts (docs/formats/damage.md, "Loose parts"):
// the front and rear bumpers, the bonnet and the side skirts swing on their
// mounts by how much damage they took, faster with the car's speed and
// kicked by jolts. Nothing comes off. Stepped with the race (1/60 s);
// the car model turns each part's node by angles().

#include "core/math.h"
#include "game/race/car_damage.h"

#include <array>

namespace game {

class PartWobble {
public:
    static constexpr int kParts = DentGrid::kParts;  // FBUMP, RBUMP, BONNET, SSKIRT_L, SSKIRT_R

    // One step: `placement` the car's (world, cm), `damage` its damage (its
    // parts' sums and node origins), `dt` the step.
    void step(const core::Mat4& placement, const CarDamage& damage, float dt);

    // A part's turn about its node's origin (radians, about the node's X, Y
    // and Z, applied X then Y then Z), 0 for an undamaged part.
    core::Vec3 angles(DamageShape::Part part) const { return parts_[size_t(part)].angles; }

private:
    struct State {
        float phase = 0;
        core::Vec3 angles;
        // The node's motion, as the game's moving objects keep it: the last
        // position and velocity, the speed, the change of velocity and its
        // size across the ground (the jolt).
        bool started = false;
        core::Vec3 lastPosition, lastVelocity, velocityChange;
        float speed = 0, jolt = 0;
    };
    std::array<State, kParts> parts_{};
};

} // namespace game
