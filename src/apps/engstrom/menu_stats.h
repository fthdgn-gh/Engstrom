#pragma once

// How fast the menus' frames come (play::FrameStats is the race's): every
// 10 seconds the log gets the frame rate and where a frame's time went:
// input, the front end's 1/60 s steps (and how many a frame took), its
// drawing, the device's share of that drawing (gfx::Device::takeCost) and
// the worst frame; a frame over 250 ms is logged as it happens (a stall).
// For judging a target's menus from its log alone.

#include "core/log.h"
#include "gfx/device.h"

#include <chrono>
#include <cstdint>

namespace engstrom {

class MenuStats {
public:
    using Clock = std::chrono::steady_clock;
    enum class Part { Input, Steps, Draw, Count };

    // A menu frame starts; each lap then ends the part named (they come in
    // Part order), and frame() closes it with the steps it ran and the
    // device's share of it.
    void begin() {
        if (core::diagnosticsOn()) lapStart_ = Clock::now();
    }
    void lap(Part part);
    void frame(int steps, const gfx::Device::Cost& device);
    // A race came between: the next frame starts a period afresh.
    void reset() { started_ = false; }

private:
    bool started_ = false;
    Clock::time_point lapStart_;
    Clock::time_point periodStart_;
    Clock::time_point frameStart_;  // the last frame's end
    uint32_t frames_ = 0;
    uint64_t steps_ = 0;
    double worst_ = 0.0;  // ms
    double parts_[int(Part::Count)] = {};
    gfx::Device::Cost device_;
};

} // namespace engstrom
