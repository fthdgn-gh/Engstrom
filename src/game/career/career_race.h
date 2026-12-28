#pragma once

// A career event as a race (docs/formats/career.md, "The race's settings"):
// its route, laps, type, time of day and weather, the opponents' level, and
// the grid's cars with their own parts, dress and drivers. The race itself
// runs as any other (play::TrackSession); its finishes come back as a
// RaceOutcome.

#include "assets/car/car_look.h"
#include "game/career/career_meeting.h"
#include "game/race/race_car.h"
#include "game/race/race_spec.h"

#include <string>
#include <vector>

namespace game::career {

struct CareerRace {
    RaceSpec spec;
    std::vector<RaceEntry> entries;      // in grid order
    std::vector<assets::CarLook> looks;  // the same order
    std::vector<int> gridIndex;          // entry i is Meeting::grid()[gridIndex[i]]
    float playerBodyDamage = 0.0f;       // the player's car's body damage (bodyDamage) as it starts
    bool teamRace = false;               // more than one driver per crew
};

// Whether the event is run as an elimination (docs/port/elimination.md),
// where a mod asks for some: a rival crew's own circuit or point-to-point
// with one driver a crew, no pink slip, host or crew challenge, nor the
// intro. By the event's date, place and route, so that it is the same each
// time it is looked at and the save (the game's format) holds nothing of it.
bool isElimination(const Career& career, const Event& event);
// One the player hosts is marked in the parts prize's number, which the game
// reads only with a parts prize: the save keeps its own format.
constexpr int32_t kHostedElimination = 1;

// `routes`: config/record-routes.toml by slot (the route ids' table).
CareerRace careerRace(const Career& career, const Meeting& meeting, const Meeting::RaceSettings& settings,
                      const std::vector<std::string>& routes);

// A garage car's TEST DRIVE (docs/formats/career.md, "Test drive"): alone
// on Speedway_R1, morning, dry, laps without end (only ABANDON RACE ends
// it); the solo run's HUD; nothing paid, won or recorded.
CareerRace testDriveRace(const Career& career, int garageIndex);

// A car record's dress (its visual slots, paint, rims, exhaust, neon,
// tint, ride height); its rims, exhaust and stickers from `catalogue`.
assets::CarLook recordLook(const CarRecord& car, const CareerData& data);
assets::CarLook recordLook(const CarRecord& car, const assets::PartCatalogue& catalogue);

} // namespace game::career
