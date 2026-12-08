#pragma once

// A car's light level (docs/formats/effects.md, "The car's light level"):
// how lit the ground round it is, from the track's light map (.sqh), eased
// as the car moves. It dims the car's neon by day and its projected shadow.

#include "core/math.h"

namespace assets {
class ByteMap;
}

namespace game {

class TrackZones;

class CarLight {
public:
    // One game frame (1/60 s): `position` the car's (cm), `speed` its speed
    // (cm/s) at the last frame. `map` the light map (null: dark), `zones`
    // the tunnels (null: none).
    void tick(const assets::ByteMap* map, const TrackZones* zones, core::Vec3 position, float speed);

    float level() const { return level_ < 0.0f ? 0.0f : level_; }  // 0..1
    // The share the neon and shadow take: level / 0.7, at most 1.
    float shade() const;

private:
    float level_ = -1.0f;  // -1: not sampled yet
    float target_ = 0.0f;
    core::Vec3 sampledAt_;
};

} // namespace game
