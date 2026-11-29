#include "menu_stats.h"

#include "core/log.h"
#include "core/sections.h"

#include <algorithm>
#include <cstdio>

namespace engstrom {

namespace {

constexpr double kPeriod = 10.0;  // seconds between log lines

} // namespace

void MenuStats::lap(Part part) {
    const Clock::time_point now = Clock::now();
    parts_[int(part)] += std::chrono::duration<double, std::milli>(now - lapStart_).count();
    lapStart_ = now;
}

void MenuStats::frame(int steps, const gfx::Device::Cost& device) {
    const Clock::time_point now = Clock::now();
    if (!started_) {
        started_ = true;
        periodStart_ = now;
        frames_ = 0;
        steps_ = 0;
        std::fill(std::begin(parts_), std::end(parts_), 0.0);
        device_ = {};
        return;
    }
    ++frames_;
    steps_ += uint64_t(steps);
    device_.drawMs += device.drawMs;
    device_.submitMs += device.submitMs;
    device_.draws += device.draws;
    const double seconds = std::chrono::duration<double>(now - periodStart_).count();
    if (seconds < kPeriod) return;
    const auto part = [&](Part p) { return parts_[int(p)] / frames_; };
    char line[320];
    std::snprintf(line, sizeof line,
                  "menu frames: %.1f fps, average %.1f ms (input %.1f, steps %.1f: %.1f a frame, draw %.1f; device: "
                  "%.0f draws, recording %.1f, submitting %.1f)",
                  frames_ / seconds, seconds * 1000.0 / frames_, part(Part::Input), part(Part::Steps),
                  double(steps_) / frames_, part(Part::Draw), double(device_.draws) / frames_,
                  device_.drawMs / frames_, device_.submitMs / frames_);
    std::string text = line;
    // The busiest timed sections (core/sections.h), a frame's share.
    const std::vector<core::SectionTime> sections = core::takeSections();
    for (size_t i = 0; i < sections.size() && i < 12; ++i) {
        char part[160];
        std::snprintf(part, sizeof part, "%s %s %.1f ms (%.1f a frame)", i ? "," : ";", sections[i].name.c_str(),
                      sections[i].ms / frames_, double(sections[i].count) / frames_);
        text += part;
    }
    core::logInfo(text);
    periodStart_ = now;
    frames_ = 0;
    steps_ = 0;
    std::fill(std::begin(parts_), std::end(parts_), 0.0);
    device_ = {};
}

} // namespace engstrom
