#pragma once

// A recording of the player's input through one arcade race, step by step
// (RaceSession's fixed 60 Hz steps), so the race can be run again exactly:
// the AI and the physics are deterministic, so the same steps give the same
// race (on the same build and machine; elsewhere close, see replaycheck).
//
// What a step holds is what reached the player's car: the controls after
// the input shaping (quantized to 16 bits, also while playing, so a replay
// sees the very values the live run used), the gear and gearbox mode, and
// whether the car was put back on the line. File (.jrp): "JRPL", version,
// race number, step count, body size, (version 2) the start hold as a
// float, (version 3) flags (1: autopilot; bits 1-2: the Sprint heat), then the steps run-length coded
// and deflated. With the autopilot the AI drove the player's car: the steps
// only give the length, a replay lets the AI drive it again.

#include "physics/vehicle.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace game {

struct ReplayStep {
    uint16_t throttle = 0, brake = 0;  // 0..65535 for 0..1
    int16_t steering = 0;              // -32767..32767 for -1..1
    int8_t gear = 2;                   // physics::Vehicle::gear()
    uint8_t flags = 0;                 // kHandbrake | kNitro | kAutomatic | kRecover | kHardAi

    // kHardAi: the A.I. DIFFICULTY option was HARD in this step (the game
    // reads it live, so the pause's OPTIONS can change it mid-race).
    static constexpr uint8_t kHandbrake = 1, kNitro = 2, kAutomatic = 4, kRecover = 8, kHardAi = 16;

    static ReplayStep from(const physics::VehicleControls& c);
    physics::VehicleControls controls() const;
    bool operator==(const ReplayStep& o) const;
};

struct Replay {
    // 1: no start hold (6 s); 2 adds it; 3 the flags; 4 player 2's steps.
    static constexpr uint32_t kVersion = 4;

    int race = 0;  // arcaderaces.txt number
    // Seconds from the race's setup to the go: 6 after the track intro, 4
    // when it was skipped (RaceSession::startCountdown).
    float startHold = 6.0f;
    bool autopilot = false;  // the AI drove the player's car (RaceSession::setAutopilot)
    int heat = 0;            // a Sprint's heat (0..3), which sets the grid
    std::vector<ReplayStep> steps;
    // Split screen's player 2, step for step with `steps` (empty: one player).
    std::vector<ReplayStep> secondSteps;

    float seconds() const;  // steps x the session's step
    bool save(const std::string& path) const;
    static std::optional<Replay> load(const std::string& path, std::string* error = nullptr);
};

} // namespace game
