#include "play/frame_stats.h"

#include "core/log.h"
#include "platform/platform.h"

#include <algorithm>
#include <cstdio>
#include <string>

namespace play {

namespace {

constexpr double kPeriod = 10.0;  // seconds between log lines

} // namespace

void FrameStats::reset() {
    started_ = false;
}

void FrameStats::frame(uint64_t physicsSteps, const gfx::Device::Cost& device) {
    const Clock::time_point now = Clock::now();
    device_.drawMs += device.drawMs;
    device_.submitMs += device.submitMs;
    device_.draws += device.draws;
    if (!started_) {
        started_ = true;
        periodStart_ = last_ = now;
        frames_ = 0;
        worst_ = 0.0;
        std::fill(std::begin(parts_), std::end(parts_), 0.0);
        device_ = {};
        firstSteps_ = physicsSteps;
        return;
    }
    worst_ = std::max(worst_, std::chrono::duration<double, std::milli>(now - last_).count());
    last_ = now;
    ++frames_;
    const double seconds = std::chrono::duration<double>(now - periodStart_).count();
    if (seconds < kPeriod) return;
    // The device's share (recording draws, handing frames over) is in
    // update (the reflection) and draw alike; the scene's is the rest.
    char line[320];
    std::snprintf(line, sizeof line,
                  "frames: %.1f fps, average %.1f ms (update %.1f: physics %.1f, reflection %.1f; draw %.1f; device: "
                  "%.0f draws, recording %.1f, submitting %.1f), worst %.1f ms, %.1f physics steps a frame",
                  frames_ / seconds, seconds * 1000.0 / frames_, parts_[int(Part::Update)] / frames_,
                  parts_[int(Part::Physics)] / frames_, parts_[int(Part::Reflection)] / frames_,
                  parts_[int(Part::Draw)] / frames_, double(device_.draws) / frames_, device_.drawMs / frames_,
                  device_.submitMs / frames_, worst_, double(physicsSteps - firstSteps_) / frames_);
    std::string text = line;
    if (const std::string memory = platform::memoryNote(); !memory.empty()) text += "; " + memory;
    core::logInfo(text);
    periodStart_ = now;
    frames_ = 0;
    worst_ = 0.0;
    std::fill(std::begin(parts_), std::end(parts_), 0.0);
    device_ = {};
    firstSteps_ = physicsSteps;
}

} // namespace play
