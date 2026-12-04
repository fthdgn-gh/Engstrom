#include "gfx/vitagl/draw_profile.h"

#include "core/log.h"

#include <psp2/kernel/processmgr.h>

#include <cstdio>

namespace gfx::vitagl {

namespace {

constexpr uint64_t kPeriodMicros = 10'000'000;
// The probes (one pixel, no draws) cycle only when this is on: they settled
// that a race is the CPU's, not the GPU's (2026-11-29), and blacken the screen.
constexpr bool kCycleProbes = false;

const char* const kPartNames[] = {"state", "textures", "uniforms", "send", "vitaGL"};
const char* const kCounterNames[] = {"draws", "programs", "meshes", "texture binds", "samplers", "uniforms sent"};
const char* const kProbeNames[] = {"normal", "one pixel", "no draws"};

} // namespace

DrawProfile::DrawProfile() {
    // The clock's own price, so the parts can be read against it.
    constexpr int kReads = 10000;
    const uint64_t start = sceKernelGetProcessTimeWide();
    volatile uint32_t sink = 0;
    for (int i = 0; i < kReads; ++i) sink = sink + sceKernelGetProcessTimeLow();
    clockMicros_ = double(sceKernelGetProcessTimeWide() - start) / kReads;
    char text[96];
    std::snprintf(text, sizeof text, "gfx: draw profile on; a clock read costs %.2f us", clockMicros_);
    core::logDiagnostic(text);
    periodStart_ = sceKernelGetProcessTimeWide();
}

void DrawProfile::begin(bool reflection) {
    reflection_ = reflection;
    raced_ = raced_ || reflection;
    ++totals_[reflection].counts[int(Counter::Draws)];
    last_ = sceKernelGetProcessTimeLow();
}

void DrawProfile::mark(Part part) {
    const uint32_t now = sceKernelGetProcessTimeLow();
    totals_[reflection_].micros[int(part)] += now - last_;
    last_ = now;
}

void DrawProfile::count(Counter counter, uint32_t n) {
    totals_[reflection_].counts[int(counter)] += n;
}

std::string DrawProfile::line(const Totals& t) const {
    const double frames = frames_ ? double(frames_) : 1.0;
    const uint64_t draws = t.counts[int(Counter::Draws)];
    std::string text;
    char part[96];
    uint64_t all = 0;
    for (int p = 0; p < int(Part::Count); ++p) all += t.micros[p];
    std::snprintf(part, sizeof part, "%.1f ms a frame, %.1f us a draw (", double(all) / 1000.0 / frames,
                  draws ? double(all) / double(draws) : 0.0);
    text += part;
    for (int p = 0; p < int(Part::Count); ++p) {
        std::snprintf(part, sizeof part, "%s%s %.1f", p ? ", " : "", kPartNames[p],
                      draws ? double(t.micros[p]) / double(draws) : 0.0);
        text += part;
    }
    text += "); a frame:";
    for (int c = 0; c < int(Counter::Count); ++c) {
        std::snprintf(part, sizeof part, "%s %s %.0f", c ? "," : "", kCounterNames[c], double(t.counts[c]) / frames);
        text += part;
    }
    return text;
}

void DrawProfile::frame() {
    ++frames_;
    const uint64_t now = sceKernelGetProcessTimeWide();
    if (now - periodStart_ < kPeriodMicros) return;
    core::logDiagnostic(std::string("gfx: draws, probe ") + kProbeNames[int(probe_)] + ", " + std::to_string(frames_) +
                        " frames in " + std::to_string((now - periodStart_) / 1000) + " ms; main: " + line(totals_[0]) +
                        "; reflection: " + line(totals_[1]));
    totals_[0] = {};
    totals_[1] = {};
    frames_ = 0;
    periodStart_ = now;
    if (kCycleProbes && raced_) probe_ = Probe((int(probe_) + 1) % int(Probe::Count));
}

} // namespace gfx::vitagl
