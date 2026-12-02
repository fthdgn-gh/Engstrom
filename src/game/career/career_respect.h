#pragma once

// The respect a race earns with each crew, term by term
// (docs/formats/career.md, "Respect"): the same sums for the results'
// judging and the estimate the HUD shows during the race. Each term is the
// crew's value times its factor for that category; nothing here changes
// the career.

#include "assets/career/career_files.h"
#include "game/career/career.h"
#include "game/race/race_session.h"

#include <vector>

namespace game::career::respect {

using Cat = assets::RespectCategory;

// The place tables, by the crews in the race (2..6) and the place (0
// first); 0 outside them. Table 0 crew races, 1 circuits, 2 sprints.
float placeValue(int table, int crews, int place);
// A crew's damper on gains as its respect grows: 0.6 above 700, 0.8 above 400.
float level(const CrewState& crew);
float factor(const CareerData& data, int crew, Cat category);

// A circuit or point-to-point race's place (half a gain on a
// point-to-point route), plus the gap bonus (race-respect gap, below).
float circuit(const Career& career, int crew, int place, int crews, bool pointToPoint, int gapBonus);
float sprint(const Career& career, int crew, int place, int crews, int gapBonus);
float crewRace(const Career& career, int crew, int place, int crews);
// A pink slip: the winner's gain grows with the host, second place loses.
float illegal(const Career& career, int crew, int place, int host);
// Show Off: the score against the crew's target (`host` caps a gain).
float showOff(const Career& career, int crew, float score, int host);
// The knocks the player gave the crew's cars.
float damage(const Career& career, int crew, float contacts);
// A side bet as staked (`percent` of the money) against how it stands.
float sideBet(const Career& career, int crew, bool winning, float percent);

// The best car in the garage (Omega Tau's respect, crew 5) and the
// whole garage's value (Public Chaos', crew 6) against what they were
// last judged at: the term, and what the judging then keeps.
struct BestCar {
    float value = 0;  // the term
    float score = 0;  // the best car's (8 - class) x value
    int carValue = 0;
};
BestCar bestCar(const Career& career);
struct Collection {
    float value = 0;  // the term
    int total = 0;    // the garage's capped values summed
};
Collection collection(const Career& career);

// The race-respect gap (docs/formats/career.md, "Respect in the race"), m:
// leading, how far the player's crew's slowest car is ahead of the best
// rival (negative); last, how far it is behind the last rival (up to
// 1000); else 0. `place`: the player's crew's (0 first), `last` the last place.
int gap(const std::vector<RaceSession::Standing>& cars, int place, int last);
// The bonus the gap adds to a circuit's place (per 100 m) and a sprint's (per 20 m).
int circuitGapBonus(int gap);
int sprintGapBonus(int gap);
// A crew's place (0 first) in the live standings: its last car's place,
// once every car has crossed the start; -1 before. `perCrew`: drivers
// per crew.
int crewPlace(const std::vector<RaceSession::Standing>& cars, int crew, int perCrew);

} // namespace game::career::respect
