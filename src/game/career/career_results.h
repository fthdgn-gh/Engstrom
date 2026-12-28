#pragma once

// After a career race (docs/formats/career.md, "After the race"): the
// drivers who did not finish placed, the crews' order, the counters, the
// respect each crew is to change by, the stakes paid, the unlocks and the
// crew mates' learning; then the results screen's winnings and the event's
// close, where the respect is applied.

#include "game/career/career_cars.h"
#include "game/career/career_meeting.h"

#include <vector>

namespace game::career {

// How the race went for each driver of the grid (Meeting::grid order).
struct DriverFinish {
    bool finished = false;
    float time = 0;      // s
    float bestLap = -1;  // s, -1 none
    RaceDamage damage;   // what the race left on the car
    // Its tyres' and brakes' wear and its nitro tank as the race left them
    // (a tank below 0: none of them known, the car keeps its own).
    float tyreWear = 0, brakeWear = 0, nitroTank = -1;
    bool out = false;  // out of an elimination at `time`: behind every car still in it
};
struct RaceOutcome {
    std::vector<DriverFinish> drivers;  // in the order they crossed the line does not matter: by time
    bool challengePassed = false;       // a crew challenge's lap held
    float showOffScore = 0;
    float recordTime = 0;                       // the route's record (the drivers who did not finish are timed from it)
    std::array<float, kCrews> contactDamage{};  // knocks taken by each crew's cars
    // The race-respect gap (m) as it stood just before the first car
    // finished: a circuit's and a sprint's respect take its bonus
    // (RaceRespect::gapBeforeFinish).
    int gap = 0;
    // A championship: the crews as they came in its last race, which decides
    // the bets (empty: the places do); left before its end, they are lost.
    std::vector<int> raceOrder;
    bool abandoned = false;
};

// The bets of one race of a championship that has more to come, the crews in
// the order they came: the side bet decided (BetAftermath pays it), a stake on
// the winner paid. Returns what it paid, 0 none.
int settleRaceBets(Career& career, Meeting& meeting, const std::vector<int>& raceOrder);

class RaceResult {
public:
    RaceResult(Career& career, Meeting& meeting, const RaceOutcome& outcome);

    // The crews in their places (a crew's place is its last driver's in a
    // team race), with their times.
    struct Place {
        int crew = 0;
        float time = 0;
        bool out = false;  // out of an elimination at `time`
    };
    const std::vector<Place>& places() const { return places_; }
    int winnerDriver() const { return winner_; }  // a grid index, -1 none
    // Where each grid driver came (0 first) and its time, after the fill.
    const std::vector<DriverFinish>& drivers() const { return drivers_; }
    int playerPlace() const;  // -1: the player's crew not placed

    // The results screen opened: the prizes for the player's crew and the
    // stakes paid out into the money. Returns the winnings.
    int payOut();
    // A crew challenge's results: its prize the first time it is passed
    // (and it counts as won). Returns the prize (0 none).
    int payChallenge();
    // The side bet's outcome (false with none).
    bool sideBetWon() const { return meeting_.sideBet().won; }
    // Leaving the results: the event is closed and the respect applied.
    void close();

private:
    void finishOthers();
    void addFinisher(int driver, float time);
    void judge();
    std::vector<int> betOrder() const;
    void crewMates();
    void unlocks();

    Career& career_;
    Meeting& meeting_;
    RaceOutcome outcome_;
    std::vector<DriverFinish> drivers_;
    std::vector<Place> places_;
    std::array<int, kCrews> finishers_{};
    int winner_ = -1;
    bool notPlaced_ = false;
    float payout_ = 0;  // the winning crew's stake paid out
};

} // namespace game::career
