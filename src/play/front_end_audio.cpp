#include "play/front_end_audio.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/sound_files.h"
#include "core/text.h"
#include "play/sound_replacements.h"
#include "play/streamed_sound.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace play {

FrontEndAudio::FrontEndAudio(const std::string& installDir) {
    output_ = audio::openOutput(mixer_);
    if (!output_->active()) return;  // no sound device: silent
    loadBank(installDir, "ui/ui/ui", "sounds/ui");
    loadBank(installDir, "ui/music1/music1");
    // The menu music: the last source's (the player's over the mods', a
    // later mod's over an earlier's), as a later layer wins.
    const std::vector<core::SoundFile> menu = core::soundFiles("music/menu");
    if (!menu.empty()) {
        const std::string source = menu.back().id.substr(0, menu.back().id.find('/'));
        for (const core::SoundFile& f : menu) {
            if (f.id.substr(0, f.id.find('/')) == source) menuTracks_.push_back(f.path);
        }
        core::logInfo("menu music: " + std::to_string(menuTracks_.size()) + " tracks from " + source);
    }
}

FrontEndAudio::~FrontEndAudio() {
    mixer_.stopAll();
    output_.reset();  // the output stops pulling from the mixer before it goes
}

void FrontEndAudio::loadBank(const std::string& installDir, const std::string& bank, const std::string& replacements) {
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/" + bank;
        auto dat = files.readLoose(dir + ".dat");
        auto cfg = files.readLoose(dir + ".cfg");
        if (!dat || !cfg) throw std::runtime_error("no bank " + dir);
        const assets::AudioBank samples = assets::parseAudioBank(*dat, false, dir + ".dat");
        const std::string text(cfg->begin(), cfg->end());
        const std::map<std::string, std::string> replaced =
            replacements.empty() ? std::map<std::string, std::string>() : core::replacementSounds(replacements);
        // The bank names its sounds; each plays a sample.
        for (const auto& [name, sampleName] : assets::parseBankSounds(text)) {
            const std::string key = core::toLower(name);
            // The workshop's horns are the cars': they stay the game's.
            if (const auto r = replaced.find(key); r != replaced.end() && key.rfind("carhorn", 0) != 0) {
                if (const std::optional<assets::AudioSample> s = decodeSoundFile(r->second)) {
                    core::logInfo("sound packs: " + name + " from " + r->second);
                    named_[key] = mixer_.createSound(s->samples, s->sampleRate, s->channels);
                    continue;
                }
            }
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
    // A sound pack's menu track has ended: the next (the loop loops itself).
    // One that cannot be read is dropped, not tried again each step; with
    // none left the game's loop plays.
    if (musicOn_ && !menuTracks_.empty() && (!music_ || !mixer_.playing(music_))) {
        if (menuStream_ && menuStream_->failed()) {
            core::logWarning("menu music: cannot decode " + menuTracks_[menuTrack_]);
            menuTracks_.erase(menuTracks_.begin() + std::ptrdiff_t(menuTrack_));
        } else {
            ++menuTrack_;
        }
        if (!menuTracks_.empty()) {
            startMenuTrack();
        } else {
            stopMusic();
            startMusic();
        }
    }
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
    params.loop =
        menuTracks_.empty();  // the game's loop keeps looping (the settings are set whole); a track plays once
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

void FrontEndAudio::startMenuTrack() {
    if (music_) mixer_.stop(music_);
    if (menuSound_) mixer_.destroySound(menuSound_);
    music_ = 0;
    menuSound_ = 0;
    menuTrack_ %= menuTracks_.size();
    menuStream_ = streamFile(menuTracks_[menuTrack_], 0.0, 1e12);
    menuSound_ = mixer_.createStream(menuStream_, false);
    audio::VoiceParams p;
    p.volume = musicVolume_ * musicShare_;
    music_ = mixer_.play(menuSound_, p);
    core::logDiagnostic("front end: menu music " + menuTracks_[menuTrack_]);
}

void FrontEndAudio::startMusic() {
    if (!menuTracks_.empty()) {
        musicOn_ = true;
        if (!music_ || !mixer_.playing(music_)) startMenuTrack();
        return;
    }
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
    musicOn_ = false;
    if (music_) mixer_.stop(music_);
    music_ = 0;
    if (menuSound_) mixer_.destroySound(menuSound_);
    menuSound_ = 0;
    menuStream_.reset();
}

} // namespace play
