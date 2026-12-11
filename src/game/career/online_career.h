#pragma once

// The online career game's rules (docs/formats/front-end.md, "Online
// career"): the CREATE and SEARCH records, their fields' steps, and the
// garage tests that say whether the player can enter a game.

#include <vector>

namespace game::career {

inline constexpr int kOnlineAny = 9999;  // a SEARCH field's "Any"

// CREATE's record (settings.dat 0x1b1), as hosted: classes are indices
// (0 the strongest), UPPER <= LOWER.
struct OnlineCareerGame {
    int access = 0;  // 0 public, 1 private
    int team = 1;    // drivers per crew, 1..3
    int lower = 7, upper = 0;
    int criteriaType = 0;  // 0 none, 1 territory, 2 make, 3 model
    int criteria = 0;
    int pinkSlip = 0;
    int collision = 1;
};

// SEARCH's record (settings.dat 0x1f9); kOnlineAny where "Any".
struct OnlineCareerSearch {
    int minPlayers = 1;
    int status = kOnlineAny;  // 0 waiting, 1 racing
    int team = kOnlineAny;
    int lower = 7, upper = 0;
    int criteriaType = kOnlineAny;
    int criteria = kOnlineAny;
    int pinkSlip = 0;
    int collision = kOnlineAny;
};

// What the tests read of the career: each garage car's class, territory
// (`countries` index), make and model (the car table's index), the crew's
// drivers (the player included) and whether the garage is full.
struct OnlineGarage {
    struct Car {
        int carClass = 7, territory = 0, make = 0, model = 0;
    };
    std::vector<Car> cars;
    int crew = 1;
    bool full = false;  // 55 cars
};

// CAR CRITERIA's values for a type: 1..n (territory 3: Australia cannot be
// chosen; make 17; model 52); 0 for none.
int criteriaCount(int type);
// The garage holds `team` cars matching the criterion (any type but 1..3
// matches; `value` kOnlineAny matches all).
bool hasCriterionCars(const OnlineGarage& g, int team, int type, int value);
// ... that also lie in the class range.
bool hasQualifyingCars(const OnlineGarage& g, int team, int lower, int upper, int type, int value);
// Why the player cannot enter a game of these settings: english.txt's line
// (665 no cars, 661 crew mates, 662 power range, 663 territory, 664 make or
// model, 1614 a pink slip with a full garage), or 0.
int entryProblem(const OnlineGarage& g, int team, int lower, int upper, int type, int value, bool pinkSlip);
inline int entryProblem(const OnlineGarage& g, const OnlineCareerGame& c) {
    return entryProblem(g, c.team, c.lower, c.upper, c.criteriaType, c.criteria, c.pinkSlip != 0);
}
int entryProblem(const OnlineGarage& g, const OnlineCareerSearch& s);

// The classes kept within the garage's on opening: UPPER no stronger than
// the weakest car's class allows, LOWER no weaker than the best car's
// (`best` / `worst`: their classes; an empty garage gives 7 for both).
void fitClasses(int& lower, int& upper, int bestClass, int worstClass);

// LEFT (-1) / RIGHT (+1) on a field; false when nothing changed (no CLICK).
enum class CareerField { Access, MinPlayers, Status, Team, Upper, Lower, CriteriaType, Criteria, PinkSlip, Collision };
bool stepField(OnlineCareerGame& c, CareerField f, int d);
bool stepField(OnlineCareerSearch& s, CareerField f, int d);

} // namespace game::career
