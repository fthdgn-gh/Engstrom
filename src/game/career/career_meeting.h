#pragma once

// Going to an event (docs/formats/career.md, "At the event"): the meeting's
// ENTER and WATCH, the drivers and cars for the player's crew, the grid with
// the rivals' cars and drivers, the odds and the stakes on them, and what
// the race is set up with. Not saved (the game keeps none of it either).

#include "game/career/career.h"
#include "game/career/career_bets.h"

#include <array>
#include <vector>

namespace game::career {

class Meeting {
public:
    // The event in slot `event` of the list (the clock already on its date).
    Meeting(Career& career, int event);

    Event& event() { return career_.state().events[size_t(event_)]; }
    const Event& event() const { return career_.state().events[size_t(event_)]; }

    // --- The meeting
    // ENTER offered: the entry check lets the player race, and the money
    // covers the fee (or the player hosts it).
    bool canEnter() const;
    // WATCH offered (not a host challenge or pink slip, not a challenge or
    // Show Off).
    bool canWatch() const;
    // ENTER asks first ("Enter race event? Fee:") when there is a fee to pay.
    bool asksFee() const { return event().fee != 0 && event().host != 0; }
    // ENTER: the fee charged. True when the crew's drivers are to be chosen
    // next (more than one crew member and a race that takes them), false
    // when the player drives alone (straight to the cars).
    bool enter();
    // WATCH: a spectator.
    void watch();

    // --- Drivers and cars
    int driversPerCrew() const { return event().race.driversPerCrew; }
    // The drivers chosen: crew-mate slots (0 = the player).
    void setDrivers(const std::vector<int>& slots);
    bool playerDrives() const { return drives_; }
    const std::vector<int>& drivers() const { return drivers_; }
    bool watching() const { return watching_; }
    // ENTER was chosen (the player drives, or picked the drivers).
    bool entered() const { return entered_; }
    // The garage's cars that may race here, most powerful first (garage
    // indices).
    const std::vector<int>& eligibleCars() const { return eligible_; }
    // A car that must be repaired before it races, and the repair's cost.
    bool needsRepair(int garageIndex) const;
    float repairCostOf(int garageIndex) const;
    // Repaired for its cost (false: the money does not cover it).
    bool repair(int garageIndex);
    // OK on the cars: the player's crew put into the race. False when not
    // as many cars as drivers are chosen.
    bool chooseCars(const std::vector<int>& garageIndices);
    // One car in all: the race starts at once (no grid walk).
    bool solo() const { return event().race.cars == 1; }

    // --- The grid
    struct GridEntry {
        int crew = 0;
        int member = 0;    // the crew's member (crew 0: the crew-mate slot)
        int car = 0;       // crew 0: the garage index; else the rival pool's index
        int carTable = 0;  // the car's index in the car table
        std::string name;  // the driver's short name
    };
    void buildGrid();
    const std::vector<GridEntry>& grid() const { return grid_; }

    // The odds on each crew's leader (watching only), num:den.
    struct Odds {
        int num = 0, den = 1;
    };
    const std::array<Odds, kCrews>& odds() const { return odds_; }
    // The player's stake on a crew (watching).
    std::array<int, kCrews>& stakes() { return stakes_; }
    const std::array<int, kCrews>& stakes() const { return stakes_; }
    // The race's side bet (docs/formats/career.md, "Side bets").
    SideBet& sideBet() { return sideBet_; }
    const SideBet& sideBet() const { return sideBet_; }
    // A championship's next race: no bets on it yet (a side bet just decided
    // stays until the leader's scene has paid it).
    void clearBets() {
        stakes_.fill(0);
        if (!sideBet_.agreed) sideBet_.clear();
    }
    // The player's car has a new garage index (a pink slip's car put back).
    void playerCarMoved(int garageIndex);

    // --- The race
    struct RaceSettings {
        int routeId = 0;  // config/record-routes.toml slot
        int laps = 1;
        int type = 4;        // EventType
        int timeOfDay = 1;   // 1 morning, 2 afternoon, 3 evening, 4 night
        int weather = 1;     // 1 dry, 2 wet
        int challenge = -1;  // a crew challenge: its type (assets::CrewChallengeFile::Type), else -1
        int challengeTarget = 0;
    };
    // The settings the race is started with (its time and weather may be
    // drawn again for a full grid).
    RaceSettings startRace();

    // The stakes as a percentage of the money when the race started (the
    // bets' respect reads it).
    float stakePercent() const { return stakePercent_; }

    // Leaving: the event is closed (the respect it costs comes with the
    // results).
    void leave();

private:
    void findEligible();
    int pickRivalCar(int crew);
    int pickMember(int crew, size_t built) const;
    void computeOdds();

    Career& career_;
    int event_;
    bool drives_ = false, entered_ = false, watching_ = false;
    std::vector<int> drivers_;  // crew-mate slots
    std::vector<int> cars_;     // garage indices
    std::vector<int> eligible_;
    std::vector<GridEntry> grid_;
    std::array<Odds, kCrews> odds_{};
    std::array<int, kCrews> stakes_{};
    SideBet sideBet_;
    float stakePercent_ = 0;
    std::array<std::array<int, 3>, kCrews> rivalPicks_{};  // pool indices chosen this race (-1 none)
};

} // namespace game::career
