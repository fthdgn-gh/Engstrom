#pragma once

// Hosting an event of the player's own (docs/formats/career.md, "Hosting"):
// the meet's settings (type, location crew, a car criterion, class), its
// race (type, route, laps, drivers per crew, prize tier), what may stop it
// (respect, money, the criterion, the crews coming), and the event made on
// the chosen day.

#include "game/career/career.h"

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
    int route = 0;
    int lapsIndex = 0;  // into the laps choices
    int drivers = 1;    // per crew
    int prizeTier = 0;

    // The race's settings start from the meet's (the prize tier is the
    // location).
    void startRace();

    // LEFT / RIGHT (delta -1 / +1) on a setting, as the setup screens change
    // it (docs/formats/career.md, "Hosting").
    enum class Setting { MeetType, Location, CriteriaType, Criteria, CarClass, RaceType, Route, Laps, Drivers, Prize };
    void change(Setting setting, int delta);

    // What stops it, in the game's codes: 0 none, 1 no HOST right or under
    // 1000 respect with the location's crew, 2 not enough money, 4 fewer
    // than 2 crews coming, 5 no rival car meets the criterion.
    int meetError() const;
    int raceError() const;
    int finalError() const;
    int trackCost() const;
    std::array<int, 3> prizes() const;
    int routeCount() const;
    int laps() const;
    float routeKm() const;
    // The crews that would come (1..8 flags) and how many.
    int attendance(std::array<bool, kCrews>* coming = nullptr) const;

    // "Create event": the cost paid, the event made and the clock walked
    // to it. Its slot, -1 when the list is full.
    int create();

private:
    Event meetRecord() const;
    bool comes(int crew, const Event& e) const;

    Career& career_;
    Date date_;
};

} // namespace game::career
