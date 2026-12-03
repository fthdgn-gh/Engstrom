#pragma once

// A car's engine heard in a front-end scene (the dynamometer, the test
// drive's cut scene): its bank's voices on a mixer and output of their own,
// driven by the car's physics as in a race, not placed in 3D.

#include "audio/mixer.h"
#include "audio/output.h"
#include "game/audio/engine_voices.h"
#include "physics/vehicle.h"

#include <memory>
#include <string>

namespace engstrom {

class FrontEndEngine {
public:
    FrontEndEngine() = default;
    ~FrontEndEngine() { stop(); }
    FrontEndEngine(const FrontEndEngine&) = delete;
    FrontEndEngine& operator=(const FrontEndEngine&) = delete;

    // `bank`: cars\<bank> (with the "b" suffix when an exhaust is fitted).
    // `car` must outlive the sound (stop() first).
    void start(const std::string& gameDir, const std::string& bank, const physics::Vehicle& car);
    void stop();
    // This frame: the voices follow `car`, at `volume` (0..1) of their own.
    void update(const physics::Vehicle& car, float seconds, float volume);

private:
    std::unique_ptr<audio::Mixer> mixer_;
    std::unique_ptr<audio::Output> output_;
    std::unique_ptr<game::EngineBank> bank_;
    std::unique_ptr<game::EngineVoices> engine_;
};

} // namespace engstrom
