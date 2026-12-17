#include "play/front_end_audio.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "play/streamed_sound.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace play {

FrontEndAudio::FrontEndAudio(const std::string& installDir) {
    output_ = audio::openOutput(mixer_);
    if (!output_->active()) return;  // no sound device: silent
    loadBank(installDir, "ui/ui/ui");
    loadBank(installDir, "ui/music1/music1");
}

FrontEndAudio::~FrontEndAudio() {
    mixer_.stopAll();
    output_.reset();  // the output stops pulling from the mixer before it goes
}

void FrontEndAudio::loadBank(const std::string& installDir, const std::string& bank) {
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/" + bank;
        auto dat = files.readLoose(dir + ".dat");
        auto cfg = files.readLoose(dir + ".cfg");
        if (!dat || !cfg) throw std::runtime_error("no bank " + dir);
        const assets::AudioBank samples = assets::parseAudioBank(*dat, false, dir + ".dat");
        const std::string text(cfg->begin(), cfg->end());
        // The bank names its sounds; each plays a sample.
        for (const auto& [name, sampleName] : assets::parseBankSounds(text)) {
            const assets::AudioSample* s = samples.find(sampleName);
            if (!s) continue;
            named_[core::toLower(name)] = mixer_.createSound(s->samples, s->sampleRate, s->channels);
        }
    } catch (const std::exception& e) {
        core::logWarning(std::string("front-end sounds: ") + e.what());
    }
}

void FrontEndAudio::loadSpeech(const std::string& installDir, const std::string& letter) {
    speech_.clear();
    speechDsb_.clear();
    if (!output_ || !output_->active()) return;
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/speech/ui" + letter + "/ui" + letter;
        auto dat = files.readLoose(dir + ".dat");
        const auto dsb = files.findLoose(dir + ".dsb");
        if (!dat || !dsb) throw std::runtime_error("no speech bank " + dir);
        speechDsb_ = *dsb;
        for (const assets::AudioStreamEntry& e : assets::parseAudioBank(*dat, true, dir + ".dat").streams)
            speech_.push_back({core::toLower(e.name), e.start, e.duration});
        core::logInfo("front-end speech: " + std::to_string(speech_.size()) + " lines");
    } catch (const std::exception& e) {
        core::logWarning(std::string("front-end speech: ") + e.what());
    }
}

bool FrontEndAudio::playSpeech(int entry) {
    stopSpeech();
    if (entry < 0 || entry >= int(speech_.size()) || speechDsb_.empty()) return false;
    const SpeechLine& l = speech_[size_t(entry)];
    core::logDiagnostic("speech: " + l.name);
    speechSound_ = mixer_.createStream(streamFile(speechDsb_, l.start, l.duration), false);
    audio::VoiceParams params;
    params.volume = speechVolume_;
    speechVoice_ = mixer_.play(speechSound_, params);
    return speechVoice_ != 0;
}

bool FrontEndAudio::playSpeech(const std::string& name) {
    const std::string key = core::toLower(name);
    for (size_t i = 0; i < speech_.size(); ++i) {
        if (speech_[i].name == key) return playSpeech(int(i));
    }
    return false;
}

bool FrontEndAudio::speechPlaying() const {
    return speechVoice_ && mixer_.playing(speechVoice_);
}

void FrontEndAudio::stopSpeech() {
    if (speechVoice_) mixer_.stop(speechVoice_);
    if (speechSound_) mixer_.destroySound(speechSound_);
    speechVoice_ = 0;
    speechSound_ = 0;
}

void FrontEndAudio::play(const std::string& name) {
    const auto it = named_.find(core::toLower(name));
    if (it == named_.end()) return;
    audio::VoiceParams params;  // once, as recorded, at the SFX volume
    params.volume = sfxVolume_;
    mixer_.play(it->second, params);
}

void FrontEndAudio::playStoppable(const std::string& name) {
    if (stoppable_) mixer_.stop(stoppable_);
    stoppable_ = 0;
    if (name.empty()) return;
    const auto it = named_.find(core::toLower(name));
    if (it == named_.end()) return;
    audio::VoiceParams params;
    params.volume = sfxVolume_;
    stoppable_ = mixer_.play(it->second, params);
}

void FrontEndAudio::playMovieSound(std::shared_ptr<audio::Stream> sound) {
    if (movieVoice_) mixer_.stop(movieVoice_);
    if (movieSound_) mixer_.destroySound(movieSound_);
    movieVoice_ = 0;
    movieSound_ = 0;
    if (!sound) return;
    movieSound_ = mixer_.createStream(std::move(sound), true);
    audio::VoiceParams params;
    params.volume = movieVolume_;
    movieVoice_ = mixer_.play(movieSound_, params);
}

void FrontEndAudio::setVolumes(float music, float sfx) {
    musicVolume_ = music;
    sfxVolume_ = sfx;
    applyMusicVolume();
}

void FrontEndAudio::setMusicShare(float share) {
    musicShare_ = musicShareTarget_ = share;
    applyMusicVolume();
}

void FrontEndAudio::fadeMusicShare(float target) {
    musicShareTarget_ = target;
}

void FrontEndAudio::stepMusic(float seconds) {
    if (musicShare_ == musicShareTarget_) {
        musicClock_ = 0;
        return;
    }
    for (musicClock_ += seconds; musicClock_ >= 1.0 / 60.0; musicClock_ -= 1.0 / 60.0) {
        musicShare_ = std::clamp(musicShare_ + (musicShareTarget_ - musicShare_) * 0.06f, 0.001f, 1.0f);
        if (musicShare_ <= 0.001f) musicShare_ = musicShareTarget_;
        if (std::fabs(musicShareTarget_ - musicShare_) < 1e-4f) musicShare_ = musicShareTarget_;
    }
    applyMusicVolume();
}

void FrontEndAudio::applyMusicVolume() {
    if (!music_) return;
    audio::VoiceParams params;
    params.loop = true;  // (the settings are set whole: it keeps looping)
    params.volume = musicVolume_ * musicShare_;
    mixer_.set(music_, params);
}

void FrontEndAudio::setMovieVolume(float volume) {
    movieVolume_ = volume;
    if (!movieVoice_) return;
    audio::VoiceParams params;
    params.volume = volume;
    mixer_.set(movieVoice_, params);
}

void FrontEndAudio::startMusic() {
    if (music_ && mixer_.playing(music_)) return;
    const auto it = named_.find("music1");
    if (it == named_.end()) return;
    audio::VoiceParams p;
    p.loop = true;
    p.volume = musicVolume_ * musicShare_;
    music_ = mixer_.play(it->second, p);
    if (music_) core::logDiagnostic("front end: the menu music starts");
}

void FrontEndAudio::stopMusic() {
    if (music_) mixer_.stop(music_);
    music_ = 0;
}

} // namespace play
