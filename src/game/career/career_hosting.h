#pragma once

// Hosting an event of the player's own (docs/formats/career.md, "Hosting"):
// the meet's settings (type, location crew, a car criterion, class), its
// race (type, route, laps, drivers per crew, prize tier), what may stop it
// (respect, money, the criterion, the crews coming), and the event made on
// the chosen day.

#include "game/career/career.h"

#include <array>
#include <vector>

namespace game::career {

class Hosting {
public:
    // Hosting on `date` (a free day after today).
    Hosting(Career& career, Date date);
    Date date() const { return date_; }

    // The meet's settings (CMSHostMeetingSetup); new each time it opens.
    int meetType = 3;      // 3 point-to-point, 4 circuit, 5 sprint
    int location = 0;      // the crew whose district it is in (0..8)
    int criteriaType = 0;  // 0 none, 1 a country, 2 a make
    int country = 1, make = 1;
    int carClass = 7;
    // The race's (CMSHostMeetingSetupRace).
    int raceType = 3;
    // How it is run, Engstrom's own where mods offer more than the game's:
    // the last car dropping out until one is left (docs/port/elimination.md;
    // not a sprint, one driver a crew, the laps by the cars), several races
    // for points (docs/port/championship.md; likewise, the laps each race's),
    // or a pink slip
    // one-on-one with a rival crew's leader (docs/port/career-options.md; the
    // class is both cars', the criterion the rival's alone).
    enum class Rule { Standard, Elimination, Championship, PinkSlip };
    Rule rule = Rule::Standard;
    int route = 0;
    int lapsIndex = 0;  // into the laps choices
    int drivers = 1;    // per crew
    int rival = 1;      // a pink slip's crew (1..8), changed as the drivers are
    int races = 3;      // a championship's, likewise
    // A championship's races after the first, which is the meet's own: each in
    // any crew's district, on a circuit or (counted on after them) a
    // point-to-point of it.
    struct Stop {
        int location = 0, route = 0;
        int lapsIndex = -1;  // into the laps choices; -1: as the race before
    };
    std::vector<Stop> stops;
    // Those the player has not changed (from `chosenStops` on) drawn in the
    // meet's district, as a rival crew's are. `routes`: config/record-routes.toml.
    void proposeStops(const std::vector<std::string>& routes);
    enum class StopSetting { Location, Route, Laps };
    void changeStop(size_t stop, StopSetting setting, int delta);
    const RouteRef* stopRoute(size_t stop) const;  // null: none
    bool stopCircuit(size_t stop) const;           // else a point-to-point, of one lap
    int stopLapsIndex(size_t stop) const;
    int stopLaps(size_t stop) const;
    size_t chosenStops = 0;
    int prizeTier = 0;

    std::vector<Rule> rules() const;  // those offered; Standard first
    bool pinkSlip() const { return rule == Rule::PinkSlip; }
    bool elimination() const { return rule == Rule::Elimination; }
    bool championship() const { return rule == Rule::Championship; }
    bool oneDriver() const { return pinkSlip() || elimination() || championship(); }  // a crew

    // The race's settings start from the meet's (the prize tier is the
    // location).
    void startRace();

    // LEFT / RIGHT (delta -1 / +1) on a setting, as the setup screens change
    // it (docs/formats/career.md, "Hosting").
    enum class Setting {
        MeetType,
        Location,
        CriteriaType,
        Criteria,
        CarClass,
        RaceType,
        Rule,
        Route,
        Laps,
        Drivers,
        Prize
    };
    void change(Setting setting, int delta);

    // What stops it, in the game's codes: 0 none, 1 no HOST right or under
    // 1000 respect with the location's crew, 2 not enough money, 4 fewer
    // than 2 crews coming, 5 no rival car meets the criterion. A pink slip's
    // own: 6 the crew has raced for its three, 7 the garage is full, 8 no car
    // of the class in it, 9 no PINK SLIP right with the crew.
    int meetError() const;
    // The crew's HOST right and 1000 respect: needed where any of the races is.
    bool mayHost(int crew) const;
    int stopError(size_t stop) const;  // a championship's later race, likewise
    int raceError() const;             // (and a pink slip's own)
    int finalError() const;
    int trackCost() const;  // (a championship's for each race, where it is)
    std::array<int, 3> prizes() const;
    std::array<int, 3> shownPrizes() const;  // as this career pays them (a championship's by its races)
    int routeCount() const;
    int laps() const;  // (an elimination's: one fewer than the cars)
    float routeKm() const;
    // The crews that would come (1..8 flags) and how many.
    int attendance(std::array<bool, kCrews>* coming = nullptr) const;
    int crewsNeeded() const { return pinkSlip() ? 1 : 2; }

    // "Create event": the cost paid, the event made and the clock walked
    // to it. Its slot, -1 when the list is full.
    int create();

private:
    Event meetRecord() const;
    bool rivalCarFits() const;       // one of the class and the criterion
    int rivalWould(int crew) const;  // 0: race for pinks; else why not
    int place(const Event& e);       // into the list, the clock walked to it
    bool comes(int crew, const Event& e) const;

    Career& career_;
    Date date_;
};

} // namespace game::career
