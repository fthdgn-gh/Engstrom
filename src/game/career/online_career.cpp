#include "game/career/online_career.h"

// docs/formats/front-end.md, "Online career".

#include <algorithm>

namespace game::career {

namespace {

// english.txt lines of the entry checks.
constexpr int kNoCars = 665, kNoMates = 661, kNoPower = 662, kNoTerritory = 663, kNoMake = 664, kGarageFull = 1614;

bool matches(const OnlineGarage::Car& c, int type, int value) {
    if (value == kOnlineAny) return true;
    switch (type) {
        case 1:
            return c.territory == value;
        case 2:
            return c.make == value;
        case 3:
            return c.model == value;
        default:
            return true;
    }
}

int needed(int team) {
    // (The original counts a team above 100, its "Any", as one.)
    return team > 100 ? 1 : std::max(team, 1);
}

// A cycle's next value: RIGHT goes along `order`, LEFT back.
bool cycle(int& v, std::initializer_list<int> order, int d) {
    const std::vector<int> o(order);
    auto it = std::find(o.begin(), o.end(), v);
    const int n = int(o.size());
    const int at = it == o.end() ? 0 : int(it - o.begin());
    v = o[size_t(((at + (d > 0 ? 1 : -1)) % n + n) % n)];
    return true;
}

bool stepClass(int& lower, int& upper, bool isUpper, int d) {
    // RIGHT makes the class stronger (a lower index); the other bound
    // follows so that UPPER <= LOWER.
    int& v = isUpper ? upper : lower;
    const int next = std::clamp(v - d, 0, 7);
    if (next == v) return false;
    v = next;
    if (isUpper) lower = std::max(lower, upper);
    if (!isUpper) upper = std::min(upper, lower);
    return true;
}

} // namespace

int criteriaCount(int type) {
    return type == 1 ? 3 : type == 2 ? 17 : type == 3 ? 52 : 0;
}

bool hasCriterionCars(const OnlineGarage& g, int team, int type, int value) {
    if (type < 1 || type > 3) return true;
    const long n = std::count_if(g.cars.begin(), g.cars.end(), [&](const auto& c) { return matches(c, type, value); });
    return n >= needed(team);
}

bool hasQualifyingCars(const OnlineGarage& g, int team, int lower, int upper, int type, int value) {
    const long n = std::count_if(g.cars.begin(), g.cars.end(), [&](const auto& c) {
        return c.carClass >= upper && c.carClass <= lower && (type < 1 || type > 3 || matches(c, type, value));
    });
    return n >= needed(team);
}

int entryProblem(const OnlineGarage& g, int team, int lower, int upper, int type, int value, bool pinkSlip) {
    if (g.cars.empty()) return kNoCars;
    if (needed(team) > g.crew) return kNoMates;
    if (!hasQualifyingCars(g, team, lower, upper, type, value)) return kNoPower;
    if (!hasCriterionCars(g, team, type, value)) return type == 1 ? kNoTerritory : kNoMake;
    if (pinkSlip && g.full) return kGarageFull;
    return 0;
}

int entryProblem(const OnlineGarage& g, const OnlineCareerSearch& s) {
    // A type with CRITERIA "Any" tests no criterion (the original compared
    // the cars with 9999 and always refused: not ported).
    return entryProblem(g, s.team, s.lower, s.upper, s.criteriaType, s.criteria, s.pinkSlip != 0);
}

void fitClasses(int& lower, int& upper, int bestClass, int worstClass) {
    upper = std::min(upper, worstClass);
    lower = std::max(lower, bestClass);
}

bool stepField(OnlineCareerGame& c, CareerField f, int d) {
    switch (f) {
        case CareerField::Access:
            c.access = c.access ? 0 : 1;
            return true;
        case CareerField::Team:
            c.team = (c.team - 1 + (d > 0 ? 1 : 2)) % 3 + 1;
            if (c.team > 1) c.pinkSlip = 0;
            return true;
        case CareerField::Upper:
            return stepClass(c.lower, c.upper, true, d);
        case CareerField::Lower:
            return stepClass(c.lower, c.upper, false, d);
        case CareerField::CriteriaType:
            c.criteriaType = (c.criteriaType + (d > 0 ? 1 : 3)) % 4;
            c.criteria = 1;
            return true;
        case CareerField::Criteria: {
            const int n = criteriaCount(c.criteriaType);
            if (n == 0) return false;
            c.criteria = (std::clamp(c.criteria, 1, n) - 1 + (d > 0 ? 1 : n - 1)) % n + 1;
            return true;
        }
        case CareerField::PinkSlip:
            c.pinkSlip = c.pinkSlip ? 0 : 1;
            if (c.pinkSlip) c.team = 1;
            return true;
        case CareerField::Collision:
            c.collision = c.collision ? 0 : 1;
            return true;
        default:
            return false;
    }
}

bool stepField(OnlineCareerSearch& s, CareerField f, int d) {
    constexpr int A = kOnlineAny;
    switch (f) {
        case CareerField::MinPlayers: {
            const int next = std::clamp(s.minPlayers + d, 1, 5);
            if (next == s.minPlayers) return false;
            s.minPlayers = next;
            if (s.minPlayers > 1) s.pinkSlip = 0;
            return true;
        }
        case CareerField::Status:
            return cycle(s.status, {0, 1, A}, d);
        case CareerField::Team:
            cycle(s.team, {1, 2, 3, A}, d);
            if (s.team > 1) s.pinkSlip = 0;
            return true;
        case CareerField::Upper:
            return stepClass(s.lower, s.upper, true, d);
        case CareerField::Lower:
            return stepClass(s.lower, s.upper, false, d);
        case CareerField::CriteriaType:
            // (The original's LEFT stayed on Model, and every press set a
            // hidden CRITERIA that still filtered under "Any" / "None": not
            // ported. A type of its own starts at its first value.)
            cycle(s.criteriaType, {0, 1, 2, 3, A}, d);
            s.criteria = criteriaCount(s.criteriaType) > 0 ? 1 : A;
            return true;
        case CareerField::Criteria: {
            const int n = criteriaCount(s.criteriaType);
            if (n == 0) return false;
            if (s.criteria == A) {
                s.criteria = d > 0 ? 1 : n;
            } else {
                const int next = s.criteria + d;
                s.criteria = next < 1 || next > n ? A : next;
            }
            return true;
        }
        case CareerField::PinkSlip:
            s.pinkSlip = s.pinkSlip ? 0 : 1;
            if (s.pinkSlip) s.team = s.minPlayers = 1;
            return true;
        case CareerField::Collision:
            return cycle(s.collision, {0, 1, A}, d);
        default:
            return false;
    }
}

} // namespace game::career
