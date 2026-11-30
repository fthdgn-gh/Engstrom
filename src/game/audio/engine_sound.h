#pragma once

// A car's engine sound, as the game computes it every frame
// (docs/formats/audio-banks.md, "Engine sound"): from the
// engine's rpm, the throttle and the clutch, a volume and a pitch for every
// sample of the car's engine bank. The samples loop all the time; silence
// is volume 0. Its voices are game::EngineVoices'; where they are heard
// from, game::RaceAudio's (a race) or the dynamometer's.
// Details: docs/formats/audio-banks.md, "Engine sound".

#include "assets/audio/engine_sound_tables.h"
#include "physics/vehicle.h"

#include <cstdint>
#include <random>
#include <vector>

namespace game {

class EngineSound {
public:
    // `player`: the human player's car (SetLocal): its own master volume
    // and on/off blend. `seed` picks the random shift-dip depths.
    EngineSound(const assets::EngineSoundTables& tables, const physics::Vehicle& car, bool player, uint32_t seed = 1);

    // One frame of `dt` seconds. `preStart`: before the race starts, when
    // the clutch's pull-away term applies (an assumed reading of the game's
    // condition, docs).
    void update(const physics::Vehicle& car, float dt, bool preStart);

    int bands() const { return tables_.bands; }
    // Band 0 is the idle sample (one voice for both sets); bands 1..N-1
    // have an on and an off sample.
    float idleVolume() const { return idleVolume_; }
    float onVolume(int band) const { return onVolume_[size_t(band)]; }
    float offVolume(int band) const { return offVolume_[size_t(band)]; }
    // The pitch of band `band`'s samples (on and off alike) in the game's
    // units: 48000 plays the sample as recorded.
    int pitch(int band) const { return pitch_[size_t(band)]; }

    float soundThrottle() const { return smoothed_; }  // the blended throttle, 0.4..1
    // What the car's other sounds share with the engine (.).
    float throttle() const { return throttle_; }  // the sound's throttle, 0..1
    float master() const { return master_; }
    float onGain() const { return onGain_; }
    float offGain() const { return offGain_; }

private:
    void upshift(int gear);
    void downshift();
    void gains(const physics::Vehicle& car, float dt, bool preStart);
    void volumes();
    void pitches(const physics::Vehicle& car, float dt);
    float random01();

    assets::EngineSoundTables tables_;
    bool player_;
    float master_;
    float idleRpm_, topRpm_, dipScale_;
    int forwardGears_;
    std::minstd_rand random_;

    int gear_ = -1;
    bool pullingAway_ = false, wasPullingAway_ = false;
    bool downshifted_ = false;  // blocks the clutch term and the shift dip
    // Downshift blip.
    bool blipArmed_ = false;
    float blipRpm_ = 0, blip_ = 0;
    float throttle_ = 0;     // the sound's throttle
    float smoothed_ = 0.4f;  // blended on/off throttle
    float onGain_ = 0, offGain_ = 0;
    float rpm_ = 0, previousRpm_ = 0;  // rpm with the nitro offset
    // Shift dip.
    float dip_ = 0, dipDepth_ = 0, dipDelay_ = 0;
    bool dipFalling_ = false, dipRising_ = false;
    int dipBounces_ = 0;

    float idleVolume_ = 0;
    std::vector<float> onVolume_, offVolume_;
    std::vector<int> pitch_;
};

} // namespace game
