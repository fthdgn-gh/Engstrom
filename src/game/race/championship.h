#pragma once

// A championship (docs/port/championship.md): several races with the same
// cars, points for each place, the most points at the end wins. Engstrom's
// own, offered in the custom race and the career only where a mod's
// config/championship.toml says so.

#include "game/race/race_spec.h"

#include <cstdint>
#include <string>
#include <vector>

namespace game {

struct ChampionshipSettings {
    bool customRace = false;                        // a race type of the custom race
    int career = 0;                                 // one in this many of the career's races that can be; 0 none
    bool hosting = false;                           // a RACE TYPE of the career's HOST
    std::vector<int> races = {2, 3, 4, 5};          // the lengths there are, each 2..6
    float prize = 1.5f;                             // a career one's prizes: the event's x this x its races
    std::vector<int> points = {10, 8, 6, 4, 2, 1};  // by place, the winner's first
};

// One file's keys over `to`. Throws core::ParseError on a wrong one.
void addChampionshipSettings(ChampionshipSettings& to, const std::string& text, const std::string& source);
// Every mod's, later ones over earlier ones; a wrong file is reported and skipped.
ChampionshipSettings readChampionshipSettings();

// Its routes: `first` (none: a drawn one), then others of `pool` in an order
// `seed` sets, each once before any comes again and a road the other way round
// after the other roads. Empty with no route at all.
std::vector<std::string> championshipRoutes(const std::string& first, std::vector<std::string> pool, int races,
                                            uint32_t seed);

class Championship {
public:
    // `laps`: each race's on a circuit (a point-to-point has one); the last
    // for any races after them.
    Championship(std::vector<std::string> routes, std::vector<int> laps, std::vector<int> pointsByPlace);

    int races() const { return int(routes_.size()); }
    int race() const { return race_; }  // the one being run (0 first); races() once over
    bool over() const { return race_ >= races(); }
    // The race being run: its route, laps and type in `spec`, whose cars and
    // conditions stay.
    void set(RaceSpec& spec) const;

    // The race run: each car's place (1 first), in the race's order of cars.
    void add(const std::vector<int>& places);
    int points(size_t car) const { return car < points_.size() ? points_[car] : 0; }
    // The cars by their points; level on points, the better place in the
    // last race first. Empty before the first race is over.
    std::vector<int> standings() const;

private:
    std::vector<std::string> routes_;
    std::vector<int> laps_;
    std::vector<int> pointsByPlace_;
    int race_ = 0;
    std::vector<int> points_, lastPlaces_;
};

} // namespace game
