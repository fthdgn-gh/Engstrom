#include "play/frame_stats.h"

#include "core/log.h"
#include "core/sections.h"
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
        std::fill(std::begin(partDraws_), std::end(partDraws_), 0);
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
    const auto part = [&](Part p) { return parts_[int(p)] / frames_; };
    char line[480];
    std::snprintf(line, sizeof line,
                  "frames: %.1f fps, average %.1f ms (update %.1f: physics %.1f, reflection %.1f; draw %.1f: passes "
                  "%.1f, track %.1f, cars %.1f, effects %.1f, sound %.1f, hud %.1f; device: %.0f draws, recording "
                  "%.1f, submitting %.1f), worst %.1f ms, %.1f physics steps a frame",
                  frames_ / seconds, seconds * 1000.0 / frames_, part(Part::Update), part(Part::Physics),
                  part(Part::Reflection), part(Part::Draw), part(Part::Passes), part(Part::Track), part(Part::Cars),
                  part(Part::Effects), part(Part::Sound), part(Part::Hud), double(device_.draws) / frames_,
                  device_.drawMs / frames_, device_.submitMs / frames_, worst_,
                  double(physicsSteps - firstSteps_) / frames_);
    std::string text = line;
    if (watched_) {
        // Where the draws go (a draw costs the Vita ~15 us of the CPU).
        const auto draws = [&](Part p) { return double(partDraws_[int(p)]) / frames_; };
        std::snprintf(line, sizeof line,
                      "; draws a frame: reflection %.0f, passes %.0f, track %.0f, cars %.0f, effects %.0f, hud %.0f",
                      draws(Part::Reflection), draws(Part::Passes), draws(Part::Track), draws(Part::Cars),
                      draws(Part::Effects), draws(Part::Hud));
        text += line;
    }
    if (const std::string memory = platform::memoryNote(); !memory.empty()) text += "; " + memory;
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
    worst_ = 0.0;
    std::fill(std::begin(parts_), std::end(parts_), 0.0);
    std::fill(std::begin(partDraws_), std::end(partDraws_), 0);
    device_ = {};
    firstSteps_ = physicsSteps;
}

} // namespace play
