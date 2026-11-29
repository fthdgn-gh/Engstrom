#include "audio/output.h"

#include "core/log.h"
#include "core/thread.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <string>
#include <vector>

namespace audio {

namespace {

class SdlOutput final : public Output {
public:
    explicit SdlOutput(Mixer& mixer) : mixer_(mixer) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            core::logWarning(std::string("no sound: SDL audio: ") + SDL_GetError());
            return;
        }
        initialised_ = true;
        SDL_AudioSpec spec{SDL_AUDIO_F32, 2, int(mixer.outputRate())};
        stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &SdlOutput::callback, this);
        if (!stream_) {
            core::logWarning(std::string("no sound: ") + SDL_GetError());
            return;
        }
        SDL_ResumeAudioStreamDevice(stream_);
        core::logInfo("sound: " + std::to_string(spec.freq) + " Hz stereo");
    }

    ~SdlOutput() override {
        if (stream_) SDL_DestroyAudioStream(stream_);
        if (initialised_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }

    bool active() const override { return stream_ != nullptr; }

private:
    // SDL asks for `additional` more bytes of the stream's format.
    static void SDLCALL callback(void* user, SDL_AudioStream* stream, int additional, int /*total*/) {
        auto* self = static_cast<SdlOutput*>(user);
        // SDL's thread for the sound: off the game's cores (core::CoreUse).
        static thread_local bool placed = false;
        if (!placed) {
            core::placeThisThread(core::CoreUse::Background);
            placed = true;
        }
        const size_t frames = size_t(additional) / (2 * sizeof(float));
        if (frames == 0) return;
        self->buffer_.resize(frames * 2);
        self->mixer_.mix(self->buffer_.data(), frames);
        if (muted().load(std::memory_order_relaxed)) std::fill(self->buffer_.begin(), self->buffer_.end(), 0.0f);
        SDL_PutAudioStreamData(stream, self->buffer_.data(), int(frames * 2 * sizeof(float)));
    }

    Mixer& mixer_;
    bool initialised_ = false;
    SDL_AudioStream* stream_ = nullptr;
    std::vector<float> buffer_;  // only the audio thread touches it
};

} // namespace

std::unique_ptr<Output> openOutput(Mixer& mixer) {
    return std::make_unique<SdlOutput>(mixer);
}

} // namespace audio
