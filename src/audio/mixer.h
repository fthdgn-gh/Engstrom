#pragma once

// The port's software mixer: 16-bit sounds (mono, or stereo) played by voices, each
// with its own pitch (playback rate), volume and pan, mixed to stereo
// float. A sound is held whole, or streamed (audio::Stream: decoded as it
// plays, by audio::Feeder). The game drove DirectSound buffers (frequency, volume, 3D
// position); the game code here computes those per voice and the mixer
// plays them the same on every platform. The audio backend
// (audio::Output) pulls the mixed frames from its own thread.

#include "audio/stream.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace audio {

using SoundId = uint32_t;  // 0: none
using VoiceId = uint32_t;  // 0: none

struct VoiceParams {
    float volume = 1.0f;  // linear gain
    float pitch = 1.0f;   // playback rate over the sound's own (2: an octave up)
    float pan = 0.0f;     // -1 left .. 1 right (DirectSound's law: the far side turned down)
    bool loop = false;
    float start = 0.0f;   // play(): where it starts, a fraction of the sound (0..1)
    bool paused = false;  // held where it is, silent
};

class Mixer {
public:
    explicit Mixer(uint32_t outputRate = 48000) : outputRate_(outputRate) {}

    uint32_t outputRate() const { return outputRate_; }
    void setOutputRate(uint32_t rate);  // the backend's, once it is open

    // Sounds stay until destroyed; voices playing one stop with it.
    // `samples`: 16-bit, `channels` (1 or 2) interleaved.
    SoundId createSound(std::vector<int16_t> samples, uint32_t sampleRate, int channels = 1);
    void destroySound(SoundId sound);
    // A streamed sound: played once through (`loop` and `start` do not
    // apply; nor setSound). While the stream runs dry the voice is silent;
    // `keepTime` (a movie's sound, kept with its pictures) then skips what
    // it missed once there is more, else it carries on where it was (the
    // soundtrack, losing none of a track). It ends with its stream.
    SoundId createStream(std::shared_ptr<Stream> stream, bool keepTime);

    // Starts a voice from the sound's beginning. Returns 0 for an unknown sound.
    VoiceId play(SoundId sound, const VoiceParams& params);
    // New settings take effect over the next mix, volume and pan ramped
    // across it (no clicks).
    void set(VoiceId voice, const VoiceParams& params);
    void stop(VoiceId voice);
    // Plays another sound in the voice from where it is (wrapped to the new
    // sound's length), as the game does when it sets a new sample on a playing source.
    void setSound(VoiceId voice, SoundId sound);
    bool playing(VoiceId voice) const;  // false once a one-shot ends or it is stopped
    void stopAll();

    void setMasterVolume(float volume);

    // Mixes `frames` stereo frames (interleaved left, right) into `out`,
    // overwriting it, its peaks above 0.8 rounded off rather than clipped.
    // Called by the backend's audio thread.
    void mix(float* out, size_t frames);

    // Called with every mixed block, on the audio thread (recording what
    // plays). Empty: none.
    using Tap = std::function<void(const float* frames, size_t count)>;
    void setTap(Tap tap);

private:
    struct Sound {
        std::vector<int16_t> samples;
        uint32_t sampleRate = 0;
        int channels = 1;
        std::shared_ptr<Stream> stream;  // a streamed sound (samples empty)
        bool keepTime = false;
    };
    struct Voice {
        SoundId sound = 0;
        VoiceParams params;
        double position = 0;                // in the sound's frames (a stream's: in window)
        float gainLeft = 0, gainRight = 0;  // last mixed, for ramps
        bool started = false;
        std::vector<int16_t> window;  // a stream's frames taken from it, not yet played past
        size_t debt = 0;              // a keepTime stream's frames missed, to skip
    };
    // One voice into `out`, its gains ramped from (gainLeft, gainRight) by
    // (dl, dr) a frame; true when it has ended.
    bool mixSound(Voice& v, const Sound& s, float* out, size_t frames, float dl, float dr);
    bool mixStream(Voice& v, const Sound& s, float* out, size_t frames, float dl, float dr);

    mutable std::mutex mutex_;
    uint32_t outputRate_;
    float masterVolume_ = 1.0f;
    Tap tap_;
    std::unordered_map<SoundId, Sound> sounds_;
    std::unordered_map<VoiceId, Voice> voices_;
    SoundId nextSound_ = 1;
    VoiceId nextVoice_ = 1;
};

} // namespace audio
