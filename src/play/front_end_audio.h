#pragma once

// The front end's sound: the UI bank's named sounds (select, click, Swoosh,
// No, warning...) and the menu music, the 9.7 s `music1` loop
// (docs/formats/front-end.md, "The boot" and "Menus"). Its own mixer and
// sound output; a race opens its own. Sound packs (core/sound_files.h) may
// replace the UI sounds (sounds/ui/, play/sound_replacements.h) and the
// menu music: the files of the last source with a music/menu/ play in turn
// in place of the loop.

#include "audio/mixer.h"
#include "audio/output.h"
#include "video/decoder.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace play {

class FrontEndAudio {
public:
    explicit FrontEndAudio(const std::string& installDir);
    ~FrontEndAudio();
    FrontEndAudio(const FrontEndAudio&) = delete;
    FrontEndAudio& operator=(const FrontEndAudio&) = delete;

    // A UI sound by its name in the bank (any case); unknown names are ignored.
    void play(const std::string& name);
    void startMusic();
    void stopMusic();
    // A movie's sound from its start (play::MoviePlayer::SoundOut); null
    // stops it.
    void playMovieSound(std::shared_ptr<audio::Stream> sound);
    // The movie's volume, 0..1 (the window's code sets it): now, and for the
    // next movie's sound.
    void setMovieVolume(float volume);
    // The AUDIO page's MUSIC (the menu music) and SFX (the UI sounds), 0..1.
    void setVolumes(float music, float sfx);
    // The menu music's share of MUSIC, 0..1, at once (SOUNDTRACKS' audition
    // fades it itself; the windows that set it outright).
    void setMusicShare(float share);
    // Or fading to it, as the game's front end fades `music1`: 6 % of the
    // way each 1/60 s, held within 0.001..1 and set outright once at or
    // below 0.001 (the workshop's car menu, the dyno). stepMusic() runs it.
    void fadeMusicShare(float target);
    void stepMusic(float seconds);

    // The front end's speech (the UI speech bank of the language, `letter`:
    // docs/formats/audio-banks.md, "Speech"): the crew leaders' lines, the
    // city map's narration. A line by its entry number or its name, at the
    // SPEECH volume; a new line stops the last. false: nothing plays (no
    // such line, no bank, no sound device).
    void loadSpeech(const std::string& installDir, const std::string& letter);
    bool playSpeech(int entry);
    bool playSpeech(const std::string& name);
    void stopSpeech();
    bool speechPlaying() const;  // the last line still playing
    // One sound by name that can be stopped (the horns' preview): a new
    // one stops the last; "" only stops.
    void playStoppable(const std::string& name);
    void setSpeechVolume(float volume) { speechVolume_ = volume; }

private:
    void loadBank(const std::string& installDir, const std::string& bank, const std::string& replacements = {});
    void startMenuTrack();  // the next of menuTracks_, streamed

    audio::Mixer mixer_;
    std::unique_ptr<audio::Output> output_;
    std::map<std::string, audio::SoundId> named_;  // by lower-case name
    audio::VoiceId music_ = 0;
    std::vector<std::string> menuTracks_;        // a sound pack's menu music (paths); none: the loop
    size_t menuTrack_ = 0;                       // the next to play
    audio::SoundId menuSound_ = 0;               // the playing one's sound
    std::shared_ptr<audio::Stream> menuStream_;  // and its stream (failed: dropped from the list)
    bool musicOn_ = false;                       // started and not stopped (a track's end starts the next)
    audio::SoundId movieSound_ = 0;
    audio::VoiceId movieVoice_ = 0;
    float movieVolume_ = 1.0f;
    float musicVolume_ = 1.0f, sfxVolume_ = 1.0f;
    float musicShare_ = 1.0f, musicShareTarget_ = 1.0f;
    double musicClock_ = 0;
    struct SpeechLine {
        std::string name;
        float start = 0, duration = 0;
    };
    std::string speechDsb_;
    std::vector<SpeechLine> speech_;
    audio::SoundId speechSound_ = 0;
    audio::VoiceId speechVoice_ = 0;
    audio::VoiceId stoppable_ = 0;
    float speechVolume_ = 1.0f;
    void applyMusicVolume();
};

} // namespace play
