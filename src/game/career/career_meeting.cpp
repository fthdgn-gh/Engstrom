#include "game/career/career_meeting.h"

#include "core/byte_reader.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <numeric>

namespace game::career {

namespace {

bool classFits(int carClass, int eventClass) {
    return eventClass == 8 || eventClass == -1 || carClass == eventClass;
}

// The lowest power of a class, as the rivals' car choice starts from it
// (class 8: any, 0..1000; class 0: 800..1200).
float classLowBhp(int c) {
    if (c >= 1 && c <= 7) return float(800 - 100 * c) - (c == 7 ? 100.0f : 0.0f);
    return c == 8 ? 0.0f : 800.0f;
}

constexpr int kCharger = 40;  // the car table's 1969 CHARGER R/T: never a rival's car in a sprint

} // namespace

Meeting::Meeting(Career& career, int event) : career_(career), event_(event) {
    for (auto& picks : rivalPicks_) picks.fill(-1);
    career_.stats() = {};  // the money and race counters are the meeting's
    findEligible();
}

void Meeting::findEligible() {
    // docs/formats/career.md, "At the event": the garage's cars that may
    // race here (every car when the player can only watch), most powerful
    // first.
    const Event& e = event();
    const Entry x = career_.entry(e);
    const bool all = x.reason == 0 || x.reason == 1 || x.reason == 7;
    const CareerState& s = career_.state();
    const CareerData& d = career_.data();
    eligible_.clear();
    for (size_t i = 0; i < s.garage.size(); ++i) {
        const CrewCar& c = career_.crewCars(0)[i];
        const CareerCar& info = d.cars[size_t(c.car)];
        const bool fits = (!e.country || e.pinkSlip || info.country == e.country) &&
                          (!e.make || e.pinkSlip || info.make == e.make) && (!e.model || c.car == e.model) &&
                          (!e.prototype || c.prototypeParts > 3) && classFits(c.carClass, e.carClass);
        if (all || fits) eligible_.push_back(int(i));
    }
    std::stable_sort(eligible_.begin(), eligible_.end(),
                     [&](int a, int b) { return s.garage[size_t(a)].bhp > s.garage[size_t(b)].bhp; });
    career_.lastEligible = eligible_;
}

bool Meeting::canEnter() const {
    const Event& e = event();
    const CareerState& s = career_.state();
    const int drivers = e.race.driversPerCrew;
    if (int(eligible_.size()) < drivers || s.player.mateCount < drivers) return false;
    const CrewState& host = s.crews[e.host];
    const bool anyCrew = e.pinkSlip && career_.data().options.pinkSlipsAnyCrew;
    if (!host.rights[1] && !anyCrew && e.type != int(EventType::ShowOff) && !e.crewChallenge) return false;
    const Entry x = career_.entry(e);
    if (!x.allowed || x.reason == 0 || x.reason == 1 || x.reason == 7) return false;
    return s.player.money >= career_.feeOf(e) || e.host == 0;
}

bool Meeting::canWatch() const {
    const Event& e = event();
    return !e.hostChallenge && !e.pinkSlip && e.type != int(EventType::CrewChallenge) &&
           e.type != int(EventType::ShowOff);
}

bool Meeting::enter() {
    Event& e = event();
    CareerState& s = career_.state();
    drives_ = false;
    entered_ = true;
    watching_ = false;
    e.attending[0] = 1;
    // The fee (not for the player's own event).
    if (e.host != 0) {
        const Entry x = career_.entry(e);
        if (x.allowed && x.reason != 0 && x.reason != 1 && x.reason != 7)
            s.player.money = std::max(0, s.player.money - career_.feeOf(e));
    }
    // The host's pink slips: one fewer in a quarter of entries.
    CrewState& host = s.crews[e.host];
    if (host.pinkSlips != 0 && career_.random().unit() > 0.75f) host.pinkSlips = std::max(0, host.pinkSlips - 1);
    // Alone (no crew mates, a challenge, a Show Off, a pink slip): the player
    // drives; otherwise the drivers are chosen first.
    const int type = e.race.type;
    if (s.player.mateCount == 1 || type == int(EventType::CrewChallenge) || type == int(EventType::ShowOff) ||
        e.pinkSlip) {
        setDrivers({0});
        return false;
    }
    return true;
}

void Meeting::watch() {
    drives_ = entered_ = false;
    watching_ = true;
}

void Meeting::setDrivers(const std::vector<int>& slots) {
    drivers_ = slots;
    drives_ = std::find(slots.begin(), slots.end(), 0) != slots.end();
}

bool Meeting::needsRepair(int garageIndex) const {
    return game::career::needsRepair(career_.state().garage[size_t(garageIndex)]);
}

float Meeting::repairCostOf(int garageIndex) const {
    const CarRecord& car = career_.state().garage[size_t(garageIndex)];
    return repairCost(car, career_.data(), bodyDamage(car));
}

bool Meeting::repair(int garageIndex) {
    return career_.repairCar(garageIndex) == Career::Deal::Done;
}

bool Meeting::chooseCars(const std::vector<int>& garageIndices) {
    // docs/formats/career.md, "At the event": OK on the cars.
    Event& e = event();
    EventRace& q = e.race;
    if (int(garageIndices.size()) != q.driversPerCrew) return false;
    cars_ = garageIndices;
    if (!q.crews[0]) {
        // The player's crew takes a place: in a challenge or a Show Off (and
        // when the race is full) the first rival crew's.
        const auto replace = [&] {
            for (int c = 1; c < kCrews; ++c) {
                if (q.crews[size_t(c)]) {
                    q.crews[size_t(c)] = 0;
                    return;
                }
            }
        };
        const int most = q.type == int(EventType::Sprint) ? 4 : 6;
        if (q.type == int(EventType::CrewChallenge) || q.type == int(EventType::ShowOff)) {
            replace();
        } else if (q.crewCount * q.driversPerCrew < most) {
            ++q.crewCount;
            q.cars = uint8_t(q.cars + cars_.size());
        } else {
            replace();
        }
        q.crews[0] = 1;
    }
    return true;
}

int Meeting::pickRivalCar(int crew) {
    // docs/formats/career.md, "The grid": three passes, each relaxing a rule,
    // up to 1000 tries.
    const Event& e = event();
    const CareerData& d = career_.data();
    const std::vector<CrewCar>& pool = career_.crewCars(crew);
    const int n = int(pool.size());
    if (n == 0) return 0;
    float target = 0;
    int drive = 3;  // any
    if (drives_) {
        for (int g : cars_) {
            const CrewCar& own = career_.crewCars(0)[size_t(g)];
            if (own.bhp > target) {
                target = own.bhp - 50.0f;
                drive = d.cars[size_t(own.car)].drive;
            }
        }
    } else {
        target = classLowBhp(e.carClass) + 50.0f;
    }
    const CrewData& cd = d.crews[size_t(crew)];
    for (int pass = 2; pass >= 0; --pass) {
        for (int t = 1; t <= 1000; ++t) {
            if (pass == 0 && t > 200) target -= 0.1f;
            const int index = t <= 700 ? career_.random().below(n) : t % n;
            const CrewCar& c = pool[size_t(index)];
            const CareerCar& info = d.cars[size_t(c.car)];
            if (pass == 2 &&
                ((cd.prefCountry && cd.prefCountry != info.country) || (cd.prefMake && cd.prefMake != info.make)))
                continue;
            if ((e.country && e.country != info.country) || (e.make && e.make != info.make) ||
                (e.model && e.model != c.car))
                continue;
            const bool prototype = c.prototypeParts > 3;
            if (e.prototype && !prototype) continue;
            if (pass != 0 && !e.prototype && prototype) continue;
            if (!classFits(c.carClass, e.carClass)) continue;
            if (c.bhp < target) continue;
            if (e.type == int(EventType::Sprint) && (c.car == kCharger || (drive != 3 && info.drive != drive)))
                continue;
            for (int& slot : rivalPicks_[size_t(crew)]) {
                if (slot == -1) {
                    slot = index;
                    break;
                }
            }
            return index;
        }
    }
    // A hosted pink slip is for the car asked for, whatever its power and
    // drive (docs/port/career-options.md).
    if (e.pinkSlip && (e.country || e.make)) {
        std::vector<int> fits;
        for (int i = 0; i < n; ++i) {
            const CrewCar& c = pool[size_t(i)];
            const CareerCar& info = d.cars[size_t(c.car)];
            if ((!e.country || e.country == info.country) && (!e.make || e.make == info.make) &&
                classFits(c.carClass, e.carClass) && !(e.type == int(EventType::Sprint) && c.car == kCharger))
                fits.push_back(i);
        }
        if (!fits.empty()) return fits[size_t(career_.random().below(int(fits.size())))];
    }
    return 0;
}

int Meeting::pickMember(int crew, size_t built) const {
    // A member not on the grid yet (the game draws until one is free).
    for (;;) {
        const int m = career_.random().next() & 3;
        bool taken = false;
        for (size_t i = 0; i < built; ++i) taken |= grid_[i].crew == crew && grid_[i].member == m;
        if (!taken) return m;
    }
}

void Meeting::buildGrid() {
    // docs/formats/career.md, "The grid".
    const Event& e = event();
    const EventRace& q = e.race;
    const CareerState& s = career_.state();
    const CareerData& d = career_.data();
    grid_.clear();
    const size_t slots = size_t(std::min(q.crewCount * q.driversPerCrew, 6));
    for (auto& picks : rivalPicks_) picks.fill(-1);
    for (int crew = 0; crew < kCrews && grid_.size() < slots; ++crew) {
        if (!q.crews[size_t(crew)]) continue;
        for (int m = 0; m < q.driversPerCrew && grid_.size() < slots; ++m) {
            GridEntry g;
            g.crew = crew;
            if (crew == 0) {
                g.member = m < int(drivers_.size()) ? drivers_[size_t(m)] : 0;
                g.car = m < int(cars_.size()) ? cars_[size_t(m)] : 0;
                g.carTable = g.car < int(career_.crewCars(0).size()) ? career_.crewCars(0)[size_t(g.car)].car : 0;
                const auto& name = s.crews[0].shortNames[size_t(std::clamp(g.member, 0, 3))];
                g.name = core::fixedText(name.data(), name.size());
            } else {
                if (s.player.introPending) {
                    // The intro: every rival in the pool's first RX-8.
                    g.car = 0;
                    for (size_t i = 0; i < career_.crewCars(crew).size(); ++i) {
                        if (career_.crewCars(crew)[i].car == 50) {
                            g.car = int(i);
                            break;
                        }
                    }
                } else {
                    g.car = pickRivalCar(crew);
                }
                g.carTable = career_.crewCars(crew)[size_t(g.car)].car;
                g.member = m == 0 ? 0 : pickMember(crew, grid_.size());
                const auto& members = d.crews[size_t(crew)].file.members;
                if (g.member < int(members.size())) g.name = members[size_t(g.member)].shortName;
            }
            grid_.push_back(g);
        }
    }
    // By the car's value plus 1000 per crew number, highest first.
    const auto key = [&](const GridEntry& g) { return career_.crewCars(g.crew)[size_t(g.car)].value + 1000 * g.crew; };
    std::stable_sort(grid_.begin(), grid_.end(),
                     [&](const GridEntry& a, const GridEntry& b) { return key(a) > key(b); });
    stakes_.fill(0);
    computeOdds();
}

void Meeting::computeOdds() {
    // docs/formats/career.md, "Odds": for a spectator only, on each crew's
    // leader.
    static constexpr int kTable[33][2] = {
        {8, 13}, {8, 11}, {4, 5}, {1, 1},  {6, 5},  {13, 10}, {6, 4},  {8, 5},  {13, 8}, {7, 4},  {15, 8},
        {2, 1},  {9, 4},  {5, 2}, {11, 4}, {3, 1},  {7, 2},   {4, 1},  {9, 2},  {5, 1},  {11, 2}, {6, 1},
        {13, 2}, {7, 1},  {8, 1}, {9, 1},  {10, 1}, {12, 1},  {14, 1}, {15, 1}, {25, 1}, {33, 1}, {100, 1}};
    static constexpr float kSlotHandicap[6] = {10.0f, 9.0f, 4.0f, 3.0f, 0.1f, 0.05f};
    odds_.fill({});
    if (grid_.size() < 2 || drives_ || entered_) return;
    const int laps = event().race.laps;
    const int base = laps <= 1    ? 6
                     : laps <= 3  ? 10
                     : laps <= 5  ? 12
                     : laps <= 7  ? 15
                     : laps <= 10 ? 20
                     : laps <= 25 ? 30
                                  : -1;
    const auto entryAtLeast = [&](float q) {
        for (int k = 0; k < 33; ++k) {
            if (float(kTable[k][0]) / float(kTable[k][1]) >= q) return k;
        }
        return 32;
    };
    std::vector<size_t> leaders;
    for (size_t s = 0; s < grid_.size(); ++s) {
        if (grid_[s].member != 0) continue;  // leaders only
        leaders.push_back(s);
        // More than 25 laps: no base, the shortest odds.
        const float num = base < 0 ? 0.0f : float(base) - kSlotHandicap[std::min<size_t>(s, 5)];
        const int k = entryAtLeast(num);
        odds_[size_t(grid_[s].crew)] = {kTable[k][0], kTable[k][1]};
    }
    // Shortened round the leaders until the book reaches 1.05.
    const auto book = [&] {
        float sum = 0;
        for (size_t s : leaders) {
            const Odds& o = odds_[size_t(grid_[s].crew)];
            sum += float(o.den) / float(o.num + o.den);
        }
        return sum;
    };
    size_t next = leaders.size() > 1 ? 1 : 0;
    for (int round = 0; round < 1000 && !leaders.empty() && book() < 1.05f; ++round) {
        Odds& o = odds_[size_t(grid_[leaders[next % leaders.size()]].crew)];
        const int k = std::max(1, entryAtLeast(float(o.num) / float(o.den)));
        o = {kTable[k - 1][0], kTable[k - 1][1]};
        ++next;
    }
}

Meeting::RaceSettings Meeting::startRace() {
    // docs/formats/career.md, "The race's settings".
    Event& e = event();
    const EventRace& q = e.race;
    RaceSettings r;
    r.routeId = q.routeId;
    r.laps = q.laps;
    r.type = q.type;
    if (e.challenge != 0xff && e.host > 0) {
        const auto& ch = career_.data().crews[e.host].challenges[std::min<size_t>(e.challenge, 2)];
        r.challenge = int(ch.type);
        r.challengeTarget = ch.target;
    }
    while (q.cars > 4 && (e.timeOfDay == 0 || e.timeOfDay == 4)) e.timeOfDay = career_.random().below(5);
    if (q.cars > 2 && e.timeOfDay == 4 && e.weather == 2) e.weather = 1;
    if (q.cars > 4 && e.weather == 2) e.weather = 1;
    r.timeOfDay = e.timeOfDay;
    r.weather = e.weather;
    for (CrewState& c : career_.state().crews) c.contactDamage = 0;
    const int staked = std::accumulate(stakes_.begin(), stakes_.end(), 0) + (sideBet_.agreed ? int(sideBet_.stake) : 0);
    const int money = career_.state().player.money;
    stakePercent_ = staked > 0 && money > 0 ? float(staked) / float(money) * 100.0f : 0.0f;
    return r;
}

void Meeting::playerCarMoved(int garageIndex) {
    if (!cars_.empty()) cars_[0] = garageIndex;
    for (GridEntry& g : grid_) {
        if (g.crew == 0 && g.member == 0) g.car = garageIndex;
    }
}

void Meeting::leave() {
    // docs/formats/career.md, "At the event": leaving a host challenge, pink
    // slip or crew challenge costs respect with the host at once (35; a host
    // challenge: down to 980).
    Event& e = event();
    if ((e.hostChallenge || e.pinkSlip || e.crewChallenge) && e.host != 0) {
        const int respect = career_.state().crews[e.host].respect;
        career_.changeRespect(e.host, e.hostChallenge ? 980 - respect : career_.data().options.respect(-35));
    }
    e.closed = 1;
    career_.sampleHistory();
}

} // namespace game::career
