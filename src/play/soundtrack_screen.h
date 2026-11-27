#pragma once

// The SOUNDTRACKS page (opts_songlist, from AUDIO; docs/formats/front-end.md,
// "Options"): the music bank's tracks by title with a tick each (SONGMENU and
// the parallel TICKMENU), then DONE. SELECT ticks a track in or out of the
// soundtrack at once (BACK does not undo it); SELECT2 (PGDN, AUDITION TRACK)
// plays the track from its start, the menu music fading out as it fades in,
// both at 3.15 a second, and back as the selection moves or the page is
// left. Leaving makes a new playlist from the ticks.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/options/options.h"
#include "play/front_end_audio.h"
#include "play/front_end_window.h"
#include "play/music_player.h"

#include <string>
#include <vector>

namespace play {

class SoundtrackScreen {
public:
    SoundtrackScreen(game::Options& options, MusicPlayer& music, FrontEndAudio& audio,
                     const std::vector<std::string>& strings);

    void open(FrontEndWindow& w);
    enum class Result { None, Done, Back };
    // One step (1/60 s); `code` after the window's menus have moved.
    Result step(FrontEndWindow& w, frontend::UiCode code, bool moved, frontend::UiSounds& sounds, float seconds);
    // The page left: the audition stops, the menu music comes back, the
    // playlist follows the ticks.
    void close();

private:
    void showTicks(FrontEndWindow& w);
    bool included(size_t track) const;

    game::Options& options_;
    MusicPlayer& music_;
    FrontEndAudio& audio_;
    std::vector<std::string> strings_;
    bool auditioning_ = false;
    float fade_ = 0;  // 0 the menu music, 1 the audition
};

} // namespace play
