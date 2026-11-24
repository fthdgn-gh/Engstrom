#pragma once

// A car's sounds other than its engine, as the game drives them every
// frame: the transmission whine, the turbo's whistle and
// blow-off, nitro, gear clunks
// , exhaust pops and road noise
// . It computes volumes, pitches and one-shot events;
// game::RaceAudio plays them. Details: docs/formats/audio-banks.md, "Car
// sounds".

#include "game/audio/engine_sound.h"
#include "physics/vehicle.h"

#include <cstdint>
#include <random>

namespace game {

class CarSounds {
public:
    // What the car has fitted (the game reads the car record's parts).
    struct Parts {
        bool turbo = false;
        bool nitro = false;
        bool exhaust = false;  // an exhaust above the second level: pops when lifting off
        int dump = 1;          // which blow-off sample (dump1..4), from the turbo's level
    };

    // `transmissionGain`: the engine tables' block 2, row 2's first value
    // (0: the game's 0.64).
    CarSounds(const physics::Vehicle& car, bool player, const Parts& parts, float transmissionGain, uint32_t seed = 1);

    // One frame, after the engine sound's (it shares its throttle, gains
    // and master volume).
    void update(const physics::Vehicle& car, const EngineSound& engine, float dt);

    // Loops (volume 0 when silent).
    float transmissionOn = 0, transmissionOff = 0;  // trans_on / trans_off
    int transmissionPitch = 48000;
    float turboVolume = 0;  // turbowhine
    int turboPitch = 48000;
    float roadVolume = 0;  // tarmac (dry: tarmacdry; wet: the wet bank's tarmac) or sand
    bool roadSand = false;
    bool nitroLoop = false;  // nitroloop playing
    float nitroVolume = 0;

    // One-shots this frame.
    bool gearUp = false, gearDown = false;
    bool nitroStart = false, nitroStop = false;
    int blowOff = 0;  // 0 none, -1 dumpmed, 1..4 dump<n>
    float blowOffVolume = 0;
    int blowOffPitch = 48000;
    int splutter = 0;  // 0 none, 1 or 2

private:
    float random01();
    void tryBlowOff(const physics::Vehicle& car, const EngineSound& engine, bool force);
    float boost(const physics::Vehicle& car) const;

    bool player_;
    Parts parts_;
    float transmissionGain_;
    std::minstd_rand random_;
    int gear_ = -1;
    bool blowOffArmed_ = true;
    bool nitroWasOn_ = false;
    float nitroDelay_ = 0;
    float lastThrottle_ = 0;  // last frame's average of pedal and sound throttle
    float splutterCooldown_ = 0;
};

} // namespace game
