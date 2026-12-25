#pragma once

// A ghost: where the player's car was through its best run of a race driven
// alone, to race against. Engstrom's own (the original has none), on only
// where a mod's config/ghosts.toml asks for it. docs/port/ghosts.md.

#include "core/math.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace game {

// config/ghosts.toml, a later mod's keys over an earlier one's. No file: no ghosts.
struct GhostSettings {
    std::vector<std::string> races;  // the race types with a ghost, lower case (TimedLap, PerfectLap, SpeedSprint)
    float colour[3] = {0.55f, 0.8f, 1.0f};
    float opacity = 0.5f;  // 0..1

    bool on(const std::string& raceType) const;  // any case
};
// Adds one file's keys. Throws core::ParseError naming the line.
void addGhostSettings(GhostSettings& settings, const std::string& text, const std::string& source);
// Every mod's file; one that cannot be read is logged and left out.
GhostSettings readGhostSettings();

struct GhostRun {
    static constexpr float kInterval = 0.05f;  // s between samples

    struct Sample {
        float time = 0;  // s since the go
        core::Mat4 placement = core::Mat4::identity();
        float steer = 0;  // the front wheels', radians
    };

    std::string car;         // its id: another car's ghost is not raced
    bool completed = false;  // reached the finish (else out of time)
    // How good it is, more is better: a completed run's -time (a speed
    // sprint's speed over the line), one out of time's distance driven.
    float score = 0;
    std::vector<Sample> samples;

    // Keeps a sample when one is due.
    void sample(float time, const core::Mat4& placement, float steer);
    // Where it was at `time` (its first and last places outside its run).
    // Nothing without samples.
    std::optional<Sample> at(float time) const;
    float seconds() const { return samples.empty() ? 0.0f : samples.back().time; }
    // A completed run beats any other; then the score.
    bool beats(const GhostRun& other) const;

    std::vector<uint8_t> write() const;
    // Throws core::ParseError on a file that is damaged or of a later version.
    static GhostRun read(const std::vector<uint8_t>& file);
};

} // namespace game
