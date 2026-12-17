#pragma once

// The game's soundtrack: the tracks of the music bank (audio/music: its
// .cfg names and titles them, its .dsb holds them as one WMA stream,
// docs/formats/audio-banks.md), then the music files the enabled mods and
// the player add (their music/ folders, core/sound_files.h), titled by
// their tags (play::MusicTags); played one at a time on a mixer and sound
// output of their own, so the AUDIO page's MUSIC sets its volume apart from
// the effects. A track is streamed (play::streamFile: decoded on the
// feeder's thread as it plays), heard a moment after it is asked for. The soundtrack's order
// (docs/formats/audio-banks.md, "The soundtrack"): the ticked tracks shuffled into a playlist, each start taking the
// next and wrapping round; when they play is the caller's (a race starts one as it loads and the next as one ends).

#include "audio/mixer.h"
#include "audio/output.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

class MusicPlayer {
public:
    struct Track {
        std::string name;               // track01 ...; an added file's id ("<mod id>/<file>", "user/<file>")
        std::string title;              // "Beans - Down By Law" (music.cfg's displayname; an added file's
                                        // "artist - title", else its title, else its name)
        float start = 0, duration = 0;  // seconds into the .dsb
        std::string path;               // an added file (UTF-8); empty: the bank's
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

    // Starts track `index` (heard a moment later, once the first of it is
    // decoded); any other stops.
    void play(int index);
    void stop();
    // The playing (or loading) track, -1 for none.
    int current() const { return current_; }
    // Once a frame: true the frame a track has ended by itself (the caller
    // picks the next).
    bool update();

    // 0..1: the MUSIC volume times any duck or fade the caller applies.
    void setVolume(float volume);

private:
    void addFiles();  // the mods' and the player's music/

    audio::Mixer mixer_;
    std::unique_ptr<audio::Output> output_;
    std::string dsb_;
    std::vector<Track> tracks_;
    int current_ = -1;
    std::vector<int> playlist_;
    size_t position_ = 0;
    bool paused_ = false;
    std::shared_ptr<audio::Stream> stream_;  // the track playing
    audio::SoundId sound_ = 0;
    audio::VoiceId voice_ = 0;
    float volume_ = 1.0f;
};

} // namespace play
