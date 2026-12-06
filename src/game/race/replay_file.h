#pragma once

// The game's replay files: a header (.hdr) with the race and its cars as
// they started, and their keyframes (.dat) (docs/formats/replays.md). The
// attract demo plays them; the cars are put where the keys say.

#include "core/math.h"
#include "game/career/career_state.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace game {

struct ReplayKey {
    float time = 0;                        // seconds from the recording's start
    float qx = 0, qy = 0, qz = 0, qw = 1;  // the body's orientation
    core::Vec3 position;                   // the centre of gravity, world (m)
    std::array<float, 4> wheelSpin{};      // rad/s
    float rpm = 0, throttle = 0, steering = 0;
    int gear = 1;  // the game's index: 0 reverse, 1 neutral, 2.. first on
    bool nitro = false, brake = false, horn = false;
    float sound = 0;  // the engine sound's level, 0..1
};

struct ReplayFile {
    float length = 0;       // seconds recorded
    std::string routeName;  // e.g. "DOWNTOWN ANGEL CITY"
    std::string route;      // the route id, e.g. "Downtown_R1"
    int timeOfDay = 1;      // 1 morning .. 4 night
    int weather = 1;        // 1 clear, 2 wet
    int raceType = 5;       // as the race files number them
    int laps = 1;
    std::vector<career::CarRecord> cars;       // as they started
    std::vector<std::vector<ReplayKey>> keys;  // per car, in time order
};

// Reads a .hdr and .dat pair's bytes. Throws core::ParseError (bad or
// short data) when they do not hold a replay.
ReplayFile readReplayFile(const std::vector<uint8_t>& hdr, const std::vector<uint8_t>& dat);

// Car `car`'s state at `time` (seconds from the recording's start), as the
// game interpolates its keys (docs/formats/replays.md, "Playing a replay");
// false when the car has no keys.
bool sampleReplay(const ReplayFile& replay, size_t car, float time, ReplayKey& out);

} // namespace game
