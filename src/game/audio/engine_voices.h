#pragma once

// A car's engine as heard: its bank (audio/cars/<name>/: the .rev and .vol
// tables, the idle sample and an on and an off sample per band), the
// game::EngineSound that sets their volumes and pitches each frame, and a
// looping voice per sample (docs/formats/audio-banks.md, "Engine sound").
// The race's cars (game::RaceAudio) and the workshop's dynamometer play it;
// where it is heard from and how loud is theirs.

#include "assets/audio/engine_sound_tables.h"
#include "audio/mixer.h"
#include "game/audio/engine_sound.h"
#include "physics/vehicle.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace game {

struct EngineBank {
    int bands = 0;
    assets::EngineSoundTables tables;
    audio::SoundId idle = 0;
    std::vector<audio::SoundId> on, off;  // by band (index 0 unused)
    uint32_t sampleRate = 24000;
};
// Bank `name` (any case) of the install's audio/cars, its samples made
// sounds of `mixer`; null (logged) when it is missing.
std::unique_ptr<EngineBank> loadEngineBank(audio::Mixer& mixer, const std::string& installDir, const std::string& name);
// Its sounds freed (once no voice plays them).
void destroyEngineBank(audio::Mixer& mixer, const EngineBank& bank);

class EngineVoices {
public:
    // `player`, `seed`: game::EngineSound's. Each loop starts at its
    // beginning, as the game's sound drivers start every buffer, and is
    // silent until it is first set.
    EngineVoices(audio::Mixer& mixer, const EngineBank& bank, const physics::Vehicle& car, bool player, uint32_t seed);
    ~EngineVoices();  // its voices stopped
    EngineVoices(const EngineVoices&) = delete;
    EngineVoices& operator=(const EngineVoices&) = delete;

    EngineSound& sound() { return sound_; }
    const EngineSound& sound() const { return sound_; }
    const EngineBank& bank() const { return bank_; }

    // Each voice with its volume and pitch (48000: as recorded) this frame,
    // after sound().update: f(voice, volume, pitch).
    template <class F>
    void forEach(F&& f) const {
        f(idle_, sound_.idleVolume(), sound_.pitch(0));
        for (int b = 1; b < sound_.bands(); ++b) {
            f(on_[size_t(b)], sound_.onVolume(b), sound_.pitch(b));
            f(off_[size_t(b)], sound_.offVolume(b), sound_.pitch(b));
        }
    }

private:
    audio::Mixer& mixer_;
    const EngineBank& bank_;
    EngineSound sound_;
    audio::VoiceId idle_ = 0;
    std::vector<audio::VoiceId> on_, off_;
};

} // namespace game
