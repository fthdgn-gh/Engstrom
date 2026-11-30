#pragma once

// A race's speech player (docs/formats/audio-banks.md, "Race speech"): the
// race bank of the language (audio/speech/race<letter>), one line at a time.
// A queued line waits 0.3 s, then plays at the SPEECH volume (2D); from the
// queue until it ends the effects and the soundtrack are at half (the
// caller applies duck()). Its own mixer and output: the SFX volume is not
// its.

#include "audio/mixer.h"
#include "audio/output.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

class RaceSpeech {
public:
    RaceSpeech(const std::string& installDir, const std::string& letter);
    ~RaceSpeech();
    RaceSpeech(const RaceSpeech&) = delete;
    RaceSpeech& operator=(const RaceSpeech&) = delete;

    bool loaded() const { return !lines_.empty(); }
    // Entry `entry` of the bank (with SPEECH at 0 nothing is queued).
    void queue(int entry);
    // A line waiting or playing.
    bool busy() const;
    // Once a frame, `dt` s of the race.
    void update(float dt);
    void stop();
    void setVolume(float speech) { volume_ = speech; }
    // Silent while the race is paused (the line goes on unheard).
    void setMuted(bool muted) { mixer_.setMasterVolume(muted ? 0.0f : 1.0f); }
    // What the effects and the soundtrack are multiplied by now.
    float duck() const { return busy() ? 0.5f : 1.0f; }

private:
    struct Line {
        std::string name;
        float start = 0, duration = 0;
    };
    audio::Mixer mixer_;
    std::unique_ptr<audio::Output> output_;
    std::string dsb_;
    std::vector<Line> lines_;
    float volume_ = 1.0f;
    int pending_ = -1;
    float wait_ = 0;
    audio::SoundId sound_ = 0;
    audio::VoiceId voice_ = 0;
};

} // namespace play
