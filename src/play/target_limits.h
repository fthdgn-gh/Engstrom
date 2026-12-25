#pragma once

// What a small target draws less of, every run, whatever the options say:
// config/limits/<target>.toml (docs/port/vita.md, "Speed"). Effects and
// how much of the city free roam has; the cars, the rules and the physics stay the game's.

namespace play {

struct TargetLimits {
    // The car's reflection cube: the most faces drawn a frame (of six).
    int reflectionFaces = 6;
    // The particle effects' detail factor (scene::kEffectDetail, the
    // game's: 8 on capable hardware, 0.5 on weak): how many particles each
    // definition gets.
    float effectDetail = 8.0f;
    // The exposure's reading (play::Exposure's `late`): measurements behind.
    int exposureLate = 0;
    // Free roam over the whole city at once, or the district alone.
    bool wholeCity = true;
};

// This target's limits (read once; none: no limits).
const TargetLimits& targetLimits();

} // namespace play
