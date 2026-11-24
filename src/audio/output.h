#pragma once

// The audio backend: plays what an audio::Mixer mixes on the platform's
// sound output, pulling frames from its own thread. Selected with
// ENGSTROM_AUDIO (docs/port/architecture.md); SDL3 audio on every target
// SDL runs on.

#include "audio/mixer.h"

#include <memory>

namespace audio {

class Output {
public:
    virtual ~Output() = default;
    virtual bool active() const = 0;  // false: no sound device (the mixer is still driven by nobody)
};

// Opens the default output and starts pulling from `mixer` (which must
// outlive it), setting the mixer's output rate. Never throws: without a
// sound device it returns an inactive output and the game runs silent.
std::unique_ptr<Output> openOutput(Mixer& mixer);

} // namespace audio
