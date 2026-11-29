#pragma once

// How fast the frames come: every 10 seconds the log gets the frame rate,
// the average and the worst frame time, where a frame's time goes (the
// game's update, its drawing) and how many physics steps a frame took, and
// the memory left (platform::memoryNote). For judging a target's speed from
// its log alone (a console's is the only thing it shows; docs/port/vita.md).

#include "gfx/device.h"

#include <chrono>
#include <cstdint>

namespace play {

class FrameStats {
public:
    // Physics and Reflection are parts of Update (the car's environment map
    // drawn; Physics: the wait for the race's steps beyond it, as they run
    // as a job meanwhile); the rest are parts of Draw: the passes before the
    // view (the puddles' mirror, the cars' shadows), the track, the cars,
    // the effects, the wait for the sound's update beyond the drawing (a job
    // too), the HUD (with the frame handed over: the device's submitting).
    // The jobs' own times are timed sections ("race: steps (job)", "race:
    // sound (job)").
    enum class Part { Update, Physics, Reflection, Draw, Passes, Track, Cars, Effects, Sound, Hud, Count };

    // Times a part of the frame for as long as it lives.
    class Timer {
    public:
        Timer(FrameStats& stats, Part part) : stats_(stats), part_(part), start_(Clock::now()) {}
        ~Timer() { stats_.add(part_, std::chrono::duration<double, std::milli>(Clock::now() - start_).count()); }
        Timer(const Timer&) = delete;
        Timer& operator=(const Timer&) = delete;

    private:
        FrameStats& stats_;
        Part part_;
        std::chrono::steady_clock::time_point start_;
    };

    // Once a frame, at its start, with the physics steps run so far and the
    // device's share of the last frame (gfx::Device::takeCost).
    void frame(uint64_t physicsSteps, const gfx::Device::Cost& device);
    // Starts counting afresh (after a load, which would count as one long frame).
    void reset();
    void add(Part part, double milliseconds) { parts_[int(part)] += milliseconds; }

private:
    using Clock = std::chrono::steady_clock;
    bool started_ = false;
    Clock::time_point periodStart_, last_;
    int frames_ = 0;
    double worst_ = 0.0;
    double parts_[int(Part::Count)] = {};
    gfx::Device::Cost device_;  // summed over the period
    uint64_t firstSteps_ = 0;
};

} // namespace play
