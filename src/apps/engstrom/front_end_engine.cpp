#include "front_end_engine.h"

#include <algorithm>

namespace engstrom {

void FrontEndEngine::start(const std::string& gameDir, const std::string& bank, const physics::Vehicle& car) {
    stop();
    mixer_ = std::make_unique<audio::Mixer>();
    output_ = audio::openOutput(*mixer_);
    if (!output_->active()) return;
    bank_ = game::loadEngineBank(*mixer_, gameDir, bank);
    if (bank_) engine_ = std::make_unique<game::EngineVoices>(*mixer_, *bank_, car, true, 1, 0);
}

void FrontEndEngine::stop() {
    engine_.reset();
    if (bank_ && mixer_) game::destroyEngineBank(*mixer_, *bank_);
    bank_.reset();
    output_.reset();
    mixer_.reset();
}

void FrontEndEngine::update(const physics::Vehicle& car, float seconds, float volume) {
    if (!engine_) return;
    engine_->sound().update(car, seconds, false);
    const float rate = float(std::max(engine_->bank().sampleRate, 1u));
    engine_->forEach([&](audio::VoiceId voice, float level, int pitch) {
        // The pitch as a playback rate (48000 as recorded, 48 kHz at most),
        // as in a race.
        audio::VoiceParams p;
        p.loop = true;
        p.volume = std::clamp(level, 0.0f, 1.0f) * volume;
        p.pitch = std::min(rate * float(pitch) / 48000.0f, 48000.0f) / rate;
        mixer_->set(voice, p);
    });
}

} // namespace engstrom
