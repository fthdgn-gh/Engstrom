#include "game/career/career_respect.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace game::career::respect {

float placeValue(int table, int crews, int place) {
    static const std::array<std::array<float, 6>, 5> kCrew = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -10, -20}, {80, 50, 0, -8, -12, -20}}};
    static const std::array<std::array<float, 6>, 5> kCircuit = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -8, -20}, {80, 60, 0, -8, -15, -20}}};
    static const std::array<std::array<float, 6>, 5> kSprint = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -10, -20}, {80, 50, 0, -5, -10, -20}}};
    if (crews < 2 || crews > 6 || place < 0 || place >= crews) return 0;
    const auto& t = table == 0 ? kCrew : table == 1 ? kCircuit : kSprint;
    return t[size_t(crews - 2)][size_t(place)];
}

float level(const CrewState& crew) {
    return crew.respect > 700 ? 0.6f : crew.respect > 400 ? 0.8f : 1.0f;
}

float factor(const CareerData& data, int crew, Cat category) {
    return data.crews[size_t(crew)].file.respectFactor[size_t(category)];
}

namespace {

const CrewState& crewOf(const Career& career, int crew) {
    return career.state().crews[size_t(crew)];
}

} // namespace

float circuit(const Career& career, int crew, int place, int crews, bool pointToPoint, int gapBonus) {
    const CrewState& c = crewOf(career, crew);
    float v = placeValue(1, crews, place) + float(gapBonus);
    if (pointToPoint && v > 0) v *= 0.5f;
    v *= level(c);
    // Crews other than the first stop caring once they respect the player.
    if (crew != 1) {
        if (c.respect >= 350)
            v = 0;
        else if (v < 0)
            v *= 0.8f;
    }
    return v * factor(career.data(), crew, Cat::Circuit);
}

float sprint(const Career& career, int crew, int place, int crews, int gapBonus) {
    const float v = (placeValue(2, crews, place) + float(gapBonus)) * level(crewOf(career, crew));
    return v * factor(career.data(), crew, Cat::Sprint);
}

float crewRace(const Career& career, int crew, int place, int crews) {
    return placeValue(0, crews, place) * level(crewOf(career, crew)) * factor(career.data(), crew, Cat::Crew);
}

float illegal(const Career& career, int crew, int place, int host) {
    const float f = factor(career.data(), crew, Cat::Illegal);
    if (place == 0) return 20.0f * float(host + 1) * f;
    if (place == 1) return -30.0f * f;
    return 0;
}

float showOff(const Career& career, int crew, float score, int host) {
    const CrewState& c = crewOf(career, crew);
    const float f = factor(career.data(), crew, Cat::Cruise);
    const float target = c.showOffTarget;
    if (score >= target) return 2.0f * std::min((score - target) * f * 0.001f, 30.0f * float(host) + 20.0f) * level(c);
    return (target - score) * f * -0.001f;
}

float damage(const Career& career, int crew, float contacts) {
    return contacts * factor(career.data(), crew, Cat::Damage) * -0.3f;
}

float sideBet(const Career& career, int crew, bool winning, float percent) {
    const float b = percent;
    const float v = winning ? (b > 7.5f   ? 50.0f
                               : b > 3.0f ? 25.0f
                                          : 10.0f)
                            : (b > 7.5f   ? 10.0f
                               : b > 3.0f ? 5.0f
                                          : -20.0f);
    return v * level(crewOf(career, crew)) * factor(career.data(), crew, Cat::Bets);
}

BestCar bestCar(const Career& career) {
    const CareerData& d = career.data();
    BestCar out;
    for (const CarRecord& car : career.state().garage) {
        const float score = float(8 - d.classOf(car.bhp)) * float(cappedCarValue(car, d));
        if (score > out.score) {
            out.score = score;
            out.carValue = cappedCarValue(car, d);
        }
    }
    float v = (out.score - crewOf(career, 5).bestCarReference) * factor(d, 5, Cat::BestCar);
    v *= v > 0 ? 0.002222f : 0.000444f;
    out.value = v;
    return out;
}

Collection collection(const Career& career) {
    const CareerData& d = career.data();
    Collection out;
    for (const CarRecord& car : career.state().garage) out.total += cappedCarValue(car, d);
    out.value = (float(out.total) - crewOf(career, 6).collectionReference) * factor(d, 6, Cat::CarCollection) * 0.001f;
    return out;
}

int crewPlace(const std::vector<RaceSession::Standing>& cars, int crew, int perCrew) {
    // Cars by place; a crew is placed when its last car is counted.
    std::vector<int> byPlace(cars.size(), -1);
    for (const RaceSession::Standing& c : cars) {
        if (!c.started) return -1;
        if (c.place >= 1 && size_t(c.place) <= cars.size()) byPlace[size_t(c.place - 1)] = c.crew;
    }
    if (std::find(byPlace.begin(), byPlace.end(), -1) != byPlace.end()) return -1;
    std::array<int, kCrews> counted{};
    int placed = 0;
    for (int c : byPlace) {
        if (c < 0 || c >= kCrews) continue;
        if (++counted[size_t(c)] != std::max(perCrew, 1)) continue;
        if (c == crew) return placed;
        ++placed;
    }
    return 0;
}

int gap(const std::vector<RaceSession::Standing>& cars, int place, int last) {
    if (place != 0 && place != last) return 0;
    float slowest = 1e7f;  // the player's crew's car furthest back
    float best = 0, worst = 1e7f;
    for (const RaceSession::Standing& c : cars) {
        if (c.crew == 0) {
            slowest = std::min(slowest, c.distance);
        } else {
            best = std::max(best, c.distance);
            worst = std::min(worst, c.distance);
        }
    }
    if (place == 0) return int((best - slowest) * 0.01f);
    return int(std::min((worst - slowest) * 0.01f, 1000.0f));
}

int circuitGapBonus(int gap) {
    return 20 * (-gap / 100);
}

int sprintGapBonus(int gap) {
    return 20 * (-gap / 20);
}

} // namespace game::career::respect
