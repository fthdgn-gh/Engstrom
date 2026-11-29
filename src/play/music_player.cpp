#include "play/music_player.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <new>
#include <random>

namespace play {

MusicPlayer::MusicPlayer(const std::string& installDir) {
    output_ = audio::openOutput(mixer_);
    if (!output_->active()) return;  // no sound device: silent
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/music/music";
        auto dat = files.readLoose(dir + ".dat");
        auto cfg = files.readLoose(dir + ".cfg");
        const auto dsb = files.findLoose(dir + ".dsb");
        if (!dat || !cfg || !dsb) throw std::runtime_error("no music bank");
        dsb_ = *dsb;
        const assets::AudioBank bank = assets::parseAudioBank(*dat, true, dir + ".dat");
        const auto titles = assets::parseBankTitles(std::string(cfg->begin(), cfg->end()));
        for (const assets::AudioStreamEntry& e : bank.streams) {
            Track t;
            t.name = e.name;
            const auto it = titles.find(core::toLower(e.name));
            t.title = it == titles.end() ? e.name : it->second;
            t.start = e.start;
            t.duration = e.duration;
            tracks_.push_back(t);
        }
        core::logInfo("music: " + std::to_string(tracks_.size()) + " tracks");
        setPlaylist({});
    } catch (const std::exception& e) {
        core::logWarning(std::string("music: ") + e.what());
    }
}

MusicPlayer::~MusicPlayer() {
    if (loading_.valid()) loading_.wait();
    for (auto& f : dropped_) f.wait();
    mixer_.stopAll();
    output_.reset();  // the output stops pulling from the mixer before it goes
}

void MusicPlayer::setPlaylist(const std::vector<std::string>& excluded) {
    playlist_.clear();
    for (size_t i = 0; i < tracks_.size(); ++i) {
        if (std::find(excluded.begin(), excluded.end(), tracks_[i].name) == excluded.end()) playlist_.push_back(int(i));
    }
    // The game shuffles with the C runtime's rand(); its seed is open.
    std::shuffle(playlist_.begin(), playlist_.end(), std::mt19937(std::random_device{}()));
}

void MusicPlayer::next() {
    if (playlist_.empty()) {
        stop();
        return;
    }
    position_ = (position_ + 1) % playlist_.size();
    play(playlist_[position_]);
}

void MusicPlayer::setPaused(bool paused) {
    paused_ = paused;
    if (voice_) {
        audio::VoiceParams p;
        p.volume = volume_;
        p.paused = paused_;
        mixer_.set(voice_, p);
    }
}

void MusicPlayer::play(int index) {
    stop();
    if (index < 0 || index >= int(tracks_.size()) || dsb_.empty()) return;
    current_ = index;
    if (loading_.valid()) dropped_.push_back(std::move(loading_));  // (a future waits as it goes)
    const Track t = tracks_[size_t(index)];
    const std::string dsb = dsb_;
    loading_ = std::async(std::launch::async, [dsb, t] { return video::decodeAudio(dsb, t.start, t.duration); });
}

void MusicPlayer::stop() {
    if (voice_) mixer_.stop(voice_);
    voice_ = 0;
    if (sound_) mixer_.destroySound(sound_);
    sound_ = 0;
    current_ = -1;
    if (loading_.valid()) dropped_.push_back(std::move(loading_));  // left to finish
}

bool MusicPlayer::update() {
    for (size_t i = 0; i < dropped_.size();) {
        if (dropped_[i].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            dropped_.erase(dropped_.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    if (loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        // A track too big for the memory left (a console in a race) is
        // skipped like one that cannot be decoded.
        video::Audio a;
        try {
            a = loading_.get();
        } catch (const std::bad_alloc&) {
            if (current_ >= 0) core::logWarning("music: no memory for " + tracks_[size_t(current_)].name);
        }
        if (current_ >= 0 && !a.empty()) {
            sound_ = mixer_.createSound(std::move(a.samples), a.rate, a.channels);
            audio::VoiceParams p;
            p.volume = volume_;
            p.paused = paused_;
            voice_ = mixer_.play(sound_, p);
            core::logInfo("music: " + tracks_[size_t(current_)].title);
        } else if (current_ >= 0) {
            core::logWarning("music: cannot decode " + tracks_[size_t(current_)].name);
            current_ = -1;
        }
        return false;
    }
    if (voice_ && !mixer_.playing(voice_)) {
        stop();
        return true;
    }
    return false;
}

void MusicPlayer::setVolume(float volume) {
    volume_ = volume;
    if (voice_) {
        audio::VoiceParams p;
        p.volume = volume_;
        p.paused = paused_;
        mixer_.set(voice_, p);
    }
}

} // namespace play
