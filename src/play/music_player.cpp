#include "play/music_player.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/sound_files.h"
#include "core/text.h"
#include "play/music_tags.h"
#include "play/streamed_sound.h"
#include "play/text_font.h"

#include <algorithm>
#include <exception>
#include <random>
#include <stdexcept>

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
    } catch (const std::exception& e) {
        core::logWarning(std::string("music: ") + e.what());
    }
    const size_t bank = tracks_.size();
    addFiles();
    core::logInfo("music: " + std::to_string(bank) + " tracks, " + std::to_string(tracks_.size() - bank) + " added");
    setPlaylist({});
}

namespace {

// Every letter of `text` is ASCII or one Engstrom's own font has (the
// letters the game's fonts lack come from it: scene::UiScreen::setTextLetters).
bool drawable(const std::string& text) {
    for (const char32_t c : TextFont::codepoints(text)) {
        if (c >= 0x80 && !TextFont::covers(c)) return false;
    }
    return true;
}

} // namespace

void MusicPlayer::addFiles() {
    const std::string& user = core::layers().userDir;
    MusicTags tags(user.empty() ? std::string() : user + "music-tags.txt");
    for (const core::SoundFile& f : core::soundFiles("music")) {
        const video::Tags t = tags.get(f.path);
        Track track;
        track.name = f.id;
        track.path = f.path;
        const std::string file = f.name.substr(0, f.name.rfind('.'));
        if (!t.artist.empty() && !t.title.empty())
            track.title = t.artist + " - " + t.title;
        else if (!t.title.empty())
            track.title = t.title;
        else
            track.title = file;
        // Tags in a script no font here has (CJK, emoji) would be a row of
        // boxes: the file's name, when it can be drawn.
        if (!drawable(track.title) && drawable(file)) track.title = file;
        tracks_.push_back(track);
    }
}

MusicPlayer::~MusicPlayer() {
    stop();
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
    if (index < 0 || index >= int(tracks_.size())) return;
    const Track& t = tracks_[size_t(index)];
    if (t.path.empty() && dsb_.empty()) return;
    current_ = index;
    // An added file plays whole (to its end: an MP3's length is a guess).
    stream_ = t.path.empty() ? streamFile(dsb_, t.start, t.duration) : streamFile(t.path, 0.0, 1e12);
    sound_ = mixer_.createStream(stream_, false);
    audio::VoiceParams p;
    p.volume = volume_;
    p.paused = paused_;
    voice_ = mixer_.play(sound_, p);
    core::logInfo("music: " + t.title);
}

void MusicPlayer::stop() {
    if (voice_) mixer_.stop(voice_);
    voice_ = 0;
    if (sound_) mixer_.destroySound(sound_);  // (its stream is fed no more)
    sound_ = 0;
    stream_.reset();
    current_ = -1;
}

bool MusicPlayer::update() {
    if (!voice_ || mixer_.playing(voice_)) return false;
    // Ended: played through, or there was nothing to play (no next then:
    // a soundtrack that cannot be read would run through every track). An
    // added file that cannot be is left out of the playlist and the next
    // plays: once each, not every step.
    const bool failed = stream_ && stream_->failed();
    bool next = !failed;
    if (failed) {
        const Track& t = tracks_[size_t(current_)];
        core::logWarning("music: cannot decode " + t.name);
        if (!t.path.empty()) {
            const auto it = std::find(playlist_.begin(), playlist_.end(), current_);
            if (it != playlist_.end()) {
                const size_t at = size_t(it - playlist_.begin());
                playlist_.erase(it);
                // next() steps on from position_: to the one that followed it.
                if (!playlist_.empty() && at <= position_)
                    position_ = (position_ + playlist_.size() - 1) % playlist_.size();
                next = true;
            }
        }
    }
    stop();
    return next;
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
