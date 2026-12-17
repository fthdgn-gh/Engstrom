#pragma once

// A car's effect amounts, what the game's car effects object works out each
// frame (docs/formats/audio-banks.md, "Effect sounds"): per wheel how much
// it spins and slides, the skid sound's amount and pitch, the
// scrape and crashes and the
// suspension's crunch. The amounts also drive the smoke and sparks (not
// ported) and the opponents' nitro (the cars' average slide).
//
// Updated once per simulation step; the game ran these per frame, at 60 a
// second, and its smoothing is per frame (GUESS on its frame rate).

#include "physics/vehicle.h"

#include <array>
#include <cstdint>
#include <random>

namespace game {

class CarEffects {
public:
    struct Wheel {
        bool contact = false;                        // on level enough ground (flat > 0.5)
        int surface = -1;                            // the ground's type: 0 tarmac, 1 sand, 2 grass
        float spin = 0;                              // wheelspin, 0..1, smoothed
        float slide = 0;                             // sliding, 0..1, smoothed
        float lateral = 0;                           // the slip's sideways share, 0..1
        core::Vec3 point;                            // where it touches, world, cm
        float compression = 0, lastCompression = 0;  // m, while in contact
    };

    explicit CarEffects(uint32_t seed = 1) : random_(seed ? seed : 1) {}

    // What a wheel's (crash + slide + spin) is scaled by for its tyre smoke
    // and its tyre wear: 0.4, 1.0 in Show Off.
    static float wheelFactor(bool showOff) { return showOff ? 1.0f : 0.4f; }

    // One step: `seconds` long, `player` the player's car (the crunch is
    // its alone). `contactTick`: the race's every other tick, the only ones
    // whose body contacts knock, crash and scrape (the velocity a knock is
    // measured from is kept on every one).
    void update(const physics::Vehicle& car, float seconds, bool player, bool contactTick = true);

    const std::array<Wheel, 4>& wheels() const { return wheels_; }
    // The four wheels' averages.
    float averageSpin() const { return averageSpin_; }
    float averageSlide() const { return averageSlide_; }
    float averageLateral() const { return averageLateral_; }
    // On its side: exactly two wheels down, and wheels 0 and 2, or 1 and 3,
    // both off the ground (docs/formats/opponents.md, "Speed").
    bool onItsSide() const { return onItsSide_; }

    // The skid sound (one per car): its amount (4 x lateral + slide + spin
    // of the wheel skidding most), on sand or grass (else tarmac), and its
    // pitch (48000 = as recorded): 200 x speed + 30000 + a random offset.
    float skidAmount() const { return skidAmount_; }
    bool skidOffRoad() const { return skidOffRoad_; }
    int skidPitch() const { return skidPitch_; }

    // The scrape: its level (0..1; it decays 5 a second) and pitch; it
    // stops when the level reaches 0.
    float scrapeLevel() const { return scrapeLevel_; }
    int scrapePitch() const { return scrapePitch_; }

    // Crashes: a count that goes up with each one and the last one's amount
    // (0..1: 0.0004 x the impulse), place (world, m) and sample (0 colsmall,
    // 1 colmedium, 2 colbig, by the amount).
    int crashes() const { return crashes_; }
    float crashAmount() const { return crashAmount_; }
    int crashSize() const { return crashSize_; }
    core::Vec3 crashPoint() const { return crashPoint_; }
    // This step's knock: its impulse (2 x the change of velocity, cm/s, x4
    // against a car; at most 1e5), 0 if none. The damage takes it.
    float knockImpulse() const { return knockImpulse_; }
    // The crunch: a count per wheel that goes up when its suspension jumps
    // 8.5 cm in a step (the player's car).
    int crunches(int wheel) const { return crunches_[size_t(wheel)]; }

private:
    std::array<Wheel, 4> wheels_;
    float averageSpin_ = 0, averageSlide_ = 0, averageLateral_ = 0;
    bool onItsSide_ = false;
    float skidAmount_ = 0;
    bool skidOffRoad_ = false;
    int skidPitch_ = 30000;
    float pitchOffset_ = 0;  // the skid's random pitch offset, 0 until drawn
    float scrapeLevel_ = 0;
    int scrapePitch_ = 30000;
    int crashes_ = 0, crashSize_ = 0;
    float crashAmount_ = 0, knockImpulse_ = 0;
    core::Vec3 crashPoint_;
    std::array<int, 4> crunches_{};
    core::Vec3 lastVelocity_;  // m/s, the step before
    bool started_ = false;
    std::minstd_rand random_;
};

// Sand and grass drag the car and jolt it. Per wheel
// on them: a drag factor eases 0.1 a wheel a frame towards the surface's
// (sand -20, wet sand -10, grass -5), back to 0 on tarmac; the force is
// the car's velocity x that x its speed (the front wheels' 0.3 of it), in
// the car's frame; and with a chance of speed / 5 x dt a random push of up
// to 250 N on every axis. Its torque (scaled down a lot) uses the wheel's
// point in the car's frame (GUESS on the game's lever).
class OffroadDrag {
public:
    explicit OffroadDrag(uint32_t seed = 1) : random_(seed ? seed : 1) {}

    // Before a step of `seconds`: adds the drag to `car`, from its wheels'
    // contacts of the step before. `wet`: the race's weather.
    void apply(physics::Vehicle& car, float seconds, bool wet);
    float level() const { return level_; }  // the drag factor
    // The last step's chance of a jolt (a wheel on sand or grass: speed / 5
    // x the step, at most 1; 0 when none is) and whether one came.
    float joltChance() const { return joltChance_; }
    bool jolted() const { return jolted_; }

private:
    float level_ = 0;
    float joltChance_ = 0;
    bool jolted_ = false;
    std::minstd_rand random_;
};

} // namespace game
