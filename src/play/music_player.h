#pragma once

// The game's soundtrack: the tracks of the music bank (audio/music: its
// .cfg names and titles them, its .dsb holds them as one WMA stream,
// docs/formats/audio-banks.md), played one at a time on a mixer and sound
// output of their own, so the AUDIO page's MUSIC sets its volume apart from
// the effects. A track is decoded on a worker thread as it is asked for and
// starts once decoded. The soundtrack's order (docs/formats/audio-banks.md,
// "The soundtrack"): the ticked tracks shuffled into a playlist, each start
// taking the next and wrapping round; when they play is the caller's (a
// race starts one as it loads and the next as one ends).

#include "audio/mixer.h"
#include "audio/output.h"
#include "video/decoder.h"

#include <future>
#include <memory>
#include <string>
#include <vector>

namespace play {

class MusicPlayer {
public:
    struct Track {
        std::string name;               // track01 ...
        std::string title;              // "Beans - Down By Law" (music.cfg's displayname)
        float start = 0, duration = 0;  // seconds into the .dsb
    };

    explicit MusicPlayer(const std::string& installDir);
    ~MusicPlayer();
    MusicPlayer(const MusicPlayer&) = delete;
    MusicPlayer& operator=(const MusicPlayer&) = delete;

    const std::vector<Track>& tracks() const { return tracks_; }

    // The tracks to play: those not named in `excluded` (the SOUNDTRACKS
    // page's unticked), shuffled; the place in the list is kept. None: no
    // soundtrack.
    void setPlaylist(const std::vector<std::string>& excluded);
    // The playlist's next track (wrapping round to its start).
    void next();
    // Held where it is, silent (the pause menu, a restart); and on again.
    void setPaused(bool paused);

    // Starts track `index` (decoding it first: it is heard a moment later);
    // any other stops.
    void play(int index);
    void stop();
    // The playing (or loading) track, -1 for none.
    int current() const { return current_; }
    // Once a frame: starts a decoded track; true the frame a track has ended
    // by itself (the caller picks the next).
    bool update();

    // 0..1: the MUSIC volume times any duck or fade the caller applies.
    void setVolume(float volume);

private:
    audio::Mixer mixer_;
    std::unique_ptr<audio::Output> output_;
    std::string dsb_;
    std::vector<Track> tracks_;
    int current_ = -1;
    std::vector<int> playlist_;
    size_t position_ = 0;
    bool paused_ = false;
    std::future<video::Audio> loading_;
    std::vector<std::future<video::Audio>> dropped_;  // decodes no longer wanted, left to finish
    audio::SoundId sound_ = 0;
    audio::VoiceId voice_ = 0;
    float volume_ = 1.0f;
};

} // namespace play
