#pragma once

// What a small target draws less of, every run, whatever the options say:
// config/limits/<target>.toml (docs/port/vita.md, "Speed"). Effects only;
// the cars, the rules and the physics stay the game's.

namespace play {

struct TargetLimits {
    // The car's reflection cube: the most faces drawn a frame (of six).
    int reflectionFaces = 6;
};

// This target's limits (read once; none: no limits).
const TargetLimits& targetLimits();

} // namespace play
