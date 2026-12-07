#pragma once

// A race's sound, heard from the camera (game::RaceAudio over the mixer and
// the audio output), and --record-audio: everything mixed, saved as a
// 16-bit stereo WAV when the viewer ends.

#include "assets/effects/effect_defs.h"
#include "audio/mixer.h"
#include "audio/output.h"
#include "game/audio/race_audio.h"
#include "game/race/weather.h"
#include "physics/collision_mesh.h"
#include "play/race_driver.h"
#include "scene/track/track_model.h"

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace play {

class RaceSound {
public:
    // `recordTo`: a WAV to write at the end ("" for none).
    RaceSound(const std::string& installDir, RaceDriver& driver, const game::WeatherPreset& weather, bool wet,
              const std::string& recordTo);

    // The listener is the camera (the game's: one per view).
    // `crashBursts`: each car's crash sparks in a burst (CarVisuals), which
    // holds off its crash sound; empty: none drawn, no hold.
    // Split screen: `second` the second view's camera (its eye and view);
    // each sound is heard from the nearer camera.
    struct Camera {
        core::Vec3 eye;
        core::Mat4 view;
    };
    void update(const core::Vec3& eye, const core::Mat4& view, const game::Weather* weather, bool sheltered,
                const std::vector<bool>& crashBursts = {}, const Camera* second = nullptr);
    // The track's puddle map (game::RaceAudio::setPuddles).
    void setPuddles(const assets::ByteMap* puddles) {
        if (raceAudio_) raceAudio_->setPuddles(puddles);
    }
    // The track's collision, for the ground under the camera (the rain loop
    // fades with the camera's height above it; null: no fade).
    void setGround(const physics::CollisionMesh* ground) { ground_ = ground; }
    // The replay screen silences the race while paused, slowed or fast
    // forwarded (GUESS that it is all of the race's sound).
    void setMuted(bool muted) {
        muted_ = muted;
        mixer_.setMasterVolume(muted ? 0.0f : volume_);
    }
    // The AUDIO page's SFX, 0..1 (the game's sound system takes it).
    void setVolume(float volume) {
        volume_ = volume;
        setMuted(muted_);
    }
    // The race started again (RaceDriver::restart).
    void restart() {
        if (raceAudio_) raceAudio_->restart();
        audioTime_ = driver_.time();
    }
    // The track's sound-only effects (the aircraft's engines), followed
    // each update when they move.
    void setTrackSounds(const scene::TrackModel& track, const assets::EffectDefs& defs);

private:
    struct WavRecording {
        std::string path;
        uint32_t rate = 48000;
        std::mutex mutex;
        std::vector<int16_t> samples;
        ~WavRecording();
    };

    // Destroyed bottom up: the race's voices, the output (its callback
    // stops), the mixer, then the WAV is written.
    WavRecording wav_;
    audio::Mixer mixer_;
    std::unique_ptr<audio::Output> output_;
    std::unique_ptr<game::RaceAudio> raceAudio_;
    RaceDriver& driver_;
    float audioTime_ = 0;
    float volume_ = 1.0f;
    bool muted_ = false;
    const physics::CollisionMesh* ground_ = nullptr;
    float groundY_ = 0;  // the last ground found under the camera
    const scene::TrackModel* track_ = nullptr;
    std::vector<std::pair<size_t, size_t>> movingSounds_;  // the track's placed effect -> the audio's sound
};

} // namespace play
