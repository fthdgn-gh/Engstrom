#pragma once

// Where a draw's CPU time goes in the vitaGL backend: a measuring build only
// (ENGSTROM_VITAGL_PROFILE, tools/vita/build.sh --profile). Each draw() is
// cut into parts by the kernel's microsecond clock, summed with counts of
// the state each draw changed, and logged every 10 s, the reflection cube's
// draws apart from the rest.
//
// With kCycleProbes (draw_profile.cpp), once a race is on (the first
// reflection-cube draw), the probes cycle with
// each log line, so one race shows whether the time is the CPU's or the
// GPU's: normal draws, draws clipped to one pixel (the GPU left nearly
// idle), and draws not handed to vitaGL at all (Engstrom's own share alone).
// The screen is black under the last two; the menus never get them.

#include <cstdint>
#include <string>

namespace gfx::vitagl {

class DrawProfile {
public:
    enum class Part { State, Textures, Uniforms, Send, Draw, Count };
    enum class Probe { Normal, OnePixel, NoDraws, Count };
    enum class Counter { Draws, Programs, Meshes, TextureBinds, Samplers, UniformsSent, Count };

    DrawProfile();

    Probe probe() const { return probe_; }

    // A draw starts; `reflection`: it goes into the reflection cube.
    void begin(bool reflection);
    // The part that ends now (they come in Part order).
    void mark(Part part);
    void count(Counter counter, uint32_t n = 1);
    // Once a screen frame: logs and moves to the next probe every 10 s.
    void frame();

private:
    struct Totals {
        uint64_t micros[int(Part::Count)] = {};
        uint64_t counts[int(Counter::Count)] = {};
    };
    std::string line(const Totals& t) const;

    double clockMicros_ = 0.0;  // the price of one clock read
    Probe probe_ = Probe::Normal;
    uint64_t periodStart_ = 0;
    uint32_t frames_ = 0;
    uint32_t last_ = 0;  // the clock at the last mark
    bool reflection_ = false;
    bool raced_ = false;  // a reflection draw was seen: the probes may cycle
    Totals totals_[2];  // main, reflection
};

} // namespace gfx::vitagl
