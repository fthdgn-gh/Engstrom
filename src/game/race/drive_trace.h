#pragma once

// A drive trace: one car's state and controls through a drive, sample by
// sample, from wherever it was driven (the original game, the attract
// demo's keys, Engstrom itself). The fidelity check (docs/port/fidelity.md)
// puts Engstrom's car in a sample's state, drives it with the trace's
// controls and compares where it ends up with the trace.
//
// The file is text: a header of `key value` lines, then one `s` line per
// sample (docs/port/fidelity.md, "Drive traces").

#include "core/math.h"
#include "game/race/fitted_parts.h"
#include "physics/vehicle.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace game {

struct ReplayFile;

struct TraceSample {
    float time = 0;  // seconds from the trace's start
    // The state at `time`.
    core::Vec3 centre;                               // the centre of gravity, world (m)
    std::array<float, 4> orientation{0, 0, 0, 1};    // x, y, z, w
    bool hasVelocity = false;                        // else made from the samples around (fillVelocities)
    core::Vec3 localVelocity, localAngularVelocity;  // the car's frame (m/s, rad/s)
    std::array<float, 4> wheelSpin{};                // rad/s
    float rpm = 0;
    int gear = 2;       // the game's index: 0 reverse, 1 neutral, 2.. first on
    float clutch = -1;  // 0 open .. 1 locked; -1 not known (locked in gear, open in neutral)
    // The wear's grip as the car has it (every wheel's BrakeMu, every
    // tyre's lateral mu); -1: the car file's own.
    float brakeMu = -1, tyreLateralMu = -1;
    // The controls from this sample to the next (after the game's shaping).
    physics::VehicleControls controls;
};

struct DriveTrace {
    std::string source;       // where it came from, free text
    std::string route;        // the route id, e.g. "Downtown_R1"
    std::string car;          // the car id, e.g. "350Z"
    FittedParts parts;        // the car as raced (stock without a `parts` line)
    bool partsGiven = false;  // a `parts` line was read (or the trace was made with them)
    // The arcade race it was driven in (0: none); without a `parts` line
    // the car is dressed as that race dresses the player's.
    int race = 0;
    bool player = true;  // the race's tuning: the player's or an opponent's
    bool wet = false;
    // Whether the controls change between samples the way the game's
    // replay blends its keys (steering, throttle linear; brake, nitro, gear
    // the earlier's until half way) or are held (a sample every frame).
    bool blendControls = false;
    std::vector<TraceSample> samples;  // in time order
};

// Reads a trace file's text; nullopt (and `error`) when it is not one.
std::optional<DriveTrace> parseDriveTrace(const std::string& text, std::string* error = nullptr);
std::string formatDriveTrace(const DriveTrace& trace);

// Velocities for the samples without (`hasVelocity` false): from the
// positions and orientations of the samples either side.
void fillVelocities(DriveTrace& trace);

// The traces of a replay file's cars (the attract demo): their keys as
// samples, blended controls. `cars`: each car's id and parts, as the
// file's records name them.
std::vector<DriveTrace> replayTraces(const ReplayFile& replay, const std::vector<std::string>& cars,
                                     const std::vector<FittedParts>& parts, const std::string& source);

} // namespace game
