#include "game/race/car_light.h"

#include "assets/track/byte_map.h"
#include "game/race/track_zones.h"

#include <algorithm>

namespace game {

namespace {

constexpr float kResample = 100.0f;  // cm moved before the map is read again
constexpr float kOffset = 140.0f;    // the four samples: +-x and +-z of the car, cm
constexpr float kRate = 4e-5f;       // the most it moves a frame, per cm/s
constexpr float kSlowest = 500.0f;   // cm/s: the rate's floor
constexpr float kFull = 0.7f;        // the level that gives a full shade

} // namespace

void CarLight::tick(const assets::ByteMap* map, const TrackZones* zones, core::Vec3 p, float speed) {
    // docs/formats/effects.md, "The car's light level": the map is read
    // again once the car is over a metre from where it was last read; the
    // mean of four texels at world x +-140 cm and z +-140 cm (the cross does
    // not turn with the car); 0 in a tunnel or with no map.
    const core::Vec3 moved = p - sampledAt_;
    if (level_ < 0.0f || core::dot(moved, moved) > kResample * kResample) {
        sampledAt_ = p;
        target_ = 0.0f;
        if (map) {
            target_ = 0.25f * (map->sample(p.x + kOffset, p.z) + map->sample(p.x - kOffset, p.z) +
                               map->sample(p.x, p.z + kOffset) + map->sample(p.x, p.z - kOffset));
            if (zones && zones->inside(TrackZones::Kind::Tunnel, p)) target_ = 0.0f;
        }
    }
    if (level_ < 0.0f) {
        level_ = target_;
    } else {
        const float step = kRate * std::max(speed, kSlowest);
        level_ += std::clamp(target_ - level_, -step, step);
    }
    level_ = std::clamp(level_, 0.0f, 1.0f);
}

float CarLight::shade() const {
    return std::min(level() / kFull, 1.0f);
}

} // namespace game
