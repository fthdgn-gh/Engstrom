#pragma once

// How fast the frames come: every 10 seconds the log gets the frame rate,
// the average and the worst frame time, and the memory left
// (platform::memoryNote). For judging a target's speed from its log alone
// (a console's is the only thing it shows; docs/port/vita.md).

#include <chrono>

namespace play {

class FrameStats {
public:
    // Once a frame, at its start.
    void frame();
    // Starts counting afresh (after a load, which would count as one long frame).
    void reset();

private:
    using Clock = std::chrono::steady_clock;
    bool started_ = false;
    Clock::time_point periodStart_, last_;
    int frames_ = 0;
    double worst_ = 0.0;
};

} // namespace play
