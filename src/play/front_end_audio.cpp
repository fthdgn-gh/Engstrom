#include "play/front_end_audio.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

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

void FrontEndAudio::play(const std::string& name) {
    const auto it = named_.find(core::toLower(name));
    if (it == named_.end()) return;
    audio::VoiceParams params;  // once, as recorded, at the SFX volume
    params.volume = sfxVolume_;
    mixer_.play(it->second, params);
}

void FrontEndAudio::playMovieSound(const video::Audio* sound) {
    if (movieVoice_) mixer_.stop(movieVoice_);
    if (movieSound_) mixer_.destroySound(movieSound_);
    movieVoice_ = 0;
    movieSound_ = 0;
    if (!sound || sound->empty()) return;
    movieSound_ = mixer_.createSound(sound->samples, sound->rate, sound->channels);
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
    musicShare_ = share;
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
}

void FrontEndAudio::stopMusic() {
    if (music_) mixer_.stop(music_);
    music_ = 0;
}

} // namespace play
