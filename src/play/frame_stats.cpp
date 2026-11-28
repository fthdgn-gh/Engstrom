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

void FrameStats::frame() {
    const Clock::time_point now = Clock::now();
    if (!started_) {
        started_ = true;
        periodStart_ = last_ = now;
        frames_ = 0;
        worst_ = 0.0;
        return;
    }
    worst_ = std::max(worst_, std::chrono::duration<double, std::milli>(now - last_).count());
    last_ = now;
    ++frames_;
    const double seconds = std::chrono::duration<double>(now - periodStart_).count();
    if (seconds < kPeriod) return;
    char line[160];
    std::snprintf(line, sizeof line, "frames: %.1f fps, average %.1f ms, worst %.1f ms", frames_ / seconds,
                  seconds * 1000.0 / frames_, worst_);
    std::string text = line;
    if (const std::string memory = platform::memoryNote(); !memory.empty()) text += "; " + memory;
    core::logInfo(text);
    periodStart_ = now;
    frames_ = 0;
    worst_ = 0.0;
}

} // namespace play
