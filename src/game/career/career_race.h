#pragma once

// A career event as a race (docs/formats/career.md, "The race's settings"):
// its route, laps, type, time of day and weather, the opponents' level, and
// the grid's cars with their own parts, dress and drivers. The race itself
// runs as any other (play::TrackSession); its finishes come back as a
// RaceOutcome.

#include "assets/car/car_look.h"
#include "game/career/career_meeting.h"
#include "game/race/championship.h"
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

// Whether the event is run as a championship (docs/port/championship.md):
// as an elimination is chosen, and never one of those.
bool isChampionship(const Career& career, const Event& event);
constexpr int32_t kHostedChampionship = 10;  // + its number of races (2..6), in the low byte
// The routes the player chose for a hosted one's second race on (slots of
// config/record-routes.toml; 0: drawn), in the bits a parts prize would use.
void setHostedRoutes(Event& event, const std::vector<int>& ids);
int hostedRoute(const Event& event, int race);  // `race` 1..5
// Their laps, likewise: places in CareerData::hostLaps (-1: none kept, the
// first race's), for the second race to the fifth.
void setHostedLaps(Event& event, const std::vector<int>& lapsIndices);
int hostedLaps(const Event& event, int race);  // `race` 1..4
// How many races it has (1: not a championship).
int championshipRaces(const Career& career, const Event& event);
// The prize for a place (0 first): the event's as this career has it, a
// championship's by its races.
int prizeOf(const Career& career, const Event& event, int place);
// Its races: the event's route, then others of the host's district. `routes`
// as for careerRace.
// Each race's route (slots of config/record-routes.toml, whose names `routes` has).
std::vector<int> championshipRouteIds(const Career& career, const Event& event, const std::vector<std::string>& routes);
Championship careerChampionship(const Career& career, const Event& event, const std::vector<std::string>& routes);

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
