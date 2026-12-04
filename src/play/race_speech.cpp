#include "play/race_speech.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "play/streamed_sound.h"

#include <stdexcept>

namespace play {

namespace {

constexpr float kDelay = 0.3f;  // from the queue to the line

} // namespace

RaceSpeech::RaceSpeech(const std::string& installDir, const std::string& letter) {
    output_ = audio::openOutput(mixer_);
    if (!output_->active()) return;
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/speech/race" + letter + "/race" + letter;
        auto dat = files.readLoose(dir + ".dat");
        const auto dsb = files.findLoose(dir + ".dsb");
        if (!dat || !dsb) throw std::runtime_error("no speech bank " + dir);
        dsb_ = *dsb;
        // (Only the bank's count of entries: the bytes after are an older
        // table's.)
        for (const assets::AudioStreamEntry& e : assets::parseAudioBank(*dat, true, dir + ".dat").streams)
            lines_.push_back({core::toLower(e.name), e.start, e.duration});
        core::logInfo("race speech: " + std::to_string(lines_.size()) + " lines");
    } catch (const std::exception& e) {
        core::logWarning(std::string("race speech: ") + e.what());
    }
}

RaceSpeech::~RaceSpeech() {
    stop();
    output_.reset();
}

void RaceSpeech::queue(int entry) {
    if (volume_ <= 0.0f || entry < 0 || entry >= int(lines_.size())) return;
    pending_ = entry;
    wait_ = kDelay;
}

bool RaceSpeech::busy() const {
    return pending_ >= 0 || (voice_ && mixer_.playing(voice_));
}

void RaceSpeech::update(float dt) {
    if (voice_ && !mixer_.playing(voice_)) {
        mixer_.destroySound(sound_);
        sound_ = 0;
        voice_ = 0;
    }
    if (pending_ < 0) return;
    wait_ -= dt;
    if (wait_ >= 0.0f) return;
    const Line& l = lines_[size_t(pending_)];
    pending_ = -1;
    core::logDiagnostic("race speech: " + l.name);
    sound_ = mixer_.createStream(streamFile(dsb_, l.start, l.duration), false);
    audio::VoiceParams params;
    params.volume = volume_;
    voice_ = mixer_.play(sound_, params);
}

void RaceSpeech::stop() {
    pending_ = -1;
    if (voice_) mixer_.stop(voice_);
    if (sound_) mixer_.destroySound(sound_);
    voice_ = 0;
    sound_ = 0;
}

} // namespace play
