#include "game/career/career_hosting.h"

#include "game/career/career_race.h"

#include <algorithm>

namespace game::career {

namespace {

constexpr int kHostFee = 5000;  // the hosted event's entry fee
constexpr int kCharger = 40;    // the car table's 1969 CHARGER R/T: never counted for a sprint

bool classFits(int carClass, int eventClass) {
    return eventClass == 8 || carClass == eventClass;
}

} // namespace

Hosting::Hosting(Career& career, Date date) : career_(career), date_(date) {}

void Hosting::startRace() {
    raceType = meetType;
    rule = Rule::Standard;
    route = 0;
    lapsIndex = 0;
    drivers = 1;
    prizeTier = location;
    stops.clear();
    chosenStops = 0;
}

int Hosting::trackCost() const {
    const auto& costs = career_.data().hostTrackCosts;
    const auto cost = [&](int at) { return at >= 0 && at < int(costs.size()) ? career_.price(costs[size_t(at)]) : 0; };
    int total = cost(location);
    for (int i = 0; championship() && i < races - 1; ++i)
        total += cost(size_t(i) < stops.size() ? stops[size_t(i)].location : location);
    return total;
}

const RouteRef* Hosting::stopRoute(size_t stop) const {
    if (stop >= stops.size()) return nullptr;
    const CrewData& l = career_.data().crews[size_t(stops[stop].location)];
    const size_t route = size_t(stops[stop].route);
    if (route < l.circuits.size()) return &l.circuits[route];
    return route - l.circuits.size() < l.p2p.size() ? &l.p2p[route - l.circuits.size()] : nullptr;
}

void Hosting::proposeStops(const std::vector<std::string>& routes) {
    stops.resize(size_t(std::max(races - 1, 0)));
    chosenStops = std::min(chosenStops, stops.size());
    Event e = meetRecord();
    const CrewData& l = career_.data().crews[size_t(location)];
    const auto& own = raceType == 4 ? l.circuits : l.p2p;
    e.race.driversPerCrew = 1;
    e.race.routeId = route < int(own.size()) ? own[size_t(route)].id : 0;
    const std::vector<int> ids = championshipRouteIds(career_, e, routes);
    for (size_t i = chosenStops; i < stops.size(); ++i) {
        stops[i] = {location, 0, -1};
        const int count = int(l.circuits.size() + l.p2p.size());
        for (int r = 0; r < count && i + 1 < ids.size(); ++r) {
            stops[i].route = r;
            if (stopRoute(i)->id == ids[i + 1]) break;
        }
    }
}

bool Hosting::stopCircuit(size_t stop) const {
    return stop < stops.size() &&
           stops[stop].route < int(career_.data().crews[size_t(stops[stop].location)].circuits.size());
}

int Hosting::stopLapsIndex(size_t stop) const {
    for (size_t i = std::min(stop + 1, stops.size()); i-- > 0;) {
        if (stops[i].lapsIndex >= 0) return stops[i].lapsIndex;
    }
    return raceType == 4 ? lapsIndex : 0;
}

int Hosting::stopLaps(size_t stop) const {
    const auto& laps = career_.data().hostLaps;
    const int at = stopLapsIndex(stop);
    return stopCircuit(stop) && at < int(laps.size()) ? laps[size_t(at)] : 1;
}

void Hosting::changeStop(size_t stop, StopSetting setting, int delta) {
    if (stop >= stops.size()) return;
    Stop& s = stops[stop];
    const auto count = [&](int at) {
        const CrewData& l = career_.data().crews[size_t(at)];
        return int(l.circuits.size() + l.p2p.size());
    };
    if (setting == StopSetting::Location) {
        int to = s.location + delta;
        while (to >= 0 && to < kCrews && count(to) == 0) to += delta;
        if (to < 0 || to >= kCrews) return;
        s.location = to;
        s.route = 0;
    } else if (setting == StopSetting::Route) {
        s.route = std::clamp(s.route + delta, 0, std::max(count(s.location) - 1, 0));
    } else {
        if (!stopCircuit(stop)) return;
        const int last = std::clamp(int(career_.data().hostLaps.size()) - 1, 0, 10);
        s.lapsIndex = std::clamp(stopLapsIndex(stop) + delta, 0, last);
    }
    chosenStops = std::max(chosenStops, stop + 1);
}

std::array<int, 3> Hosting::prizes() const {
    // Past the table's 9 tiers the game reads on into the laps table (tiers
    // 9..11). Open: further tiers read other data (0 here).
    const CareerData& d = career_.data();
    const auto& tiers = d.hostPrizeTiers;
    if (prizeTier >= 0 && prizeTier < int(tiers.size())) return tiers[size_t(prizeTier)];
    const int at = 3 * (prizeTier - int(tiers.size()));
    if (prizeTier >= int(tiers.size()) && at + 2 < int(d.hostLaps.size()))
        return {d.hostLaps[size_t(at)], d.hostLaps[size_t(at + 1)], d.hostLaps[size_t(at + 2)]};
    return {};
}

std::array<int, 3> Hosting::shownPrizes() const {
    Event e = meetRecord();
    e.race.driversPerCrew = uint8_t(drivers);
    const std::array<int, 3> p = prizes();
    e.race.prizes = {p[0], p[1], p[2]};
    return {prizeOf(career_, e, 0), prizeOf(career_, e, 1), prizeOf(career_, e, 2)};
}

int Hosting::routeCount() const {
    const CrewData& l = career_.data().crews[size_t(location)];
    return int(raceType == 4 ? l.circuits.size() : raceType == 5 ? l.sprints.size() : l.p2p.size());
}

float Hosting::routeKm() const {
    const CrewData& l = career_.data().crews[size_t(location)];
    const auto& routes = raceType == 4 ? l.circuits : raceType == 5 ? l.sprints : l.p2p;
    return route >= 0 && route < int(routes.size()) ? routes[size_t(route)].km : 0.0f;
}

int Hosting::laps() const {
    if (elimination()) return raceType == 4 ? std::clamp(attendance(), 1, 5) : 1;
    const auto& laps = career_.data().hostLaps;
    return raceType == 4 && lapsIndex >= 0 && lapsIndex < int(laps.size()) ? laps[size_t(lapsIndex)] : 1;
}

std::vector<Hosting::Rule> Hosting::rules() const {
    std::vector<Rule> out{Rule::Standard};
    if (career_.data().hostEliminations && raceType != 5) out.push_back(Rule::Elimination);
    if (career_.data().championships.hosting && raceType != 5) out.push_back(Rule::Championship);
    if (career_.data().options.hostPinkSlips) out.push_back(Rule::PinkSlip);
    return out;
}

void Hosting::change(Setting setting, int delta) {
    // Each its own bounds; RIGHT on CAR CLASS lowers the number (more power).
    // The prize tier stops only at 6 from below: from a location's tier of 7
    // or 8 it rises without end (the game then reads past its table).
    switch (setting) {
        case Setting::MeetType:
            meetType = std::clamp(meetType + delta, 3, 5);
            break;
        case Setting::Location:
            location = std::clamp(location + delta, 0, kCrews - 1);
            break;
        case Setting::CriteriaType:
            criteriaType = std::clamp(criteriaType + delta, 0, 2);
            break;
        case Setting::Criteria:
            if (criteriaType == 1) country = std::clamp(country + delta, 1, 4);
            // (J1CustomCars offers its makes after the game's.)
            if (criteriaType == 2) make = std::clamp(make + delta, 1, int(career_.data().makes.size()) - 1);
            break;
        case Setting::CarClass:
            carClass = std::clamp(carClass - delta, 0, 7);
            break;
        case Setting::RaceType:
            if (meetType != 5) break;  // only a sprint meet's race changes type
            raceType = std::clamp(raceType + delta, 3, 5);
            route = 0;
            break;
        case Setting::Rule: {
            const std::vector<Rule> offered = rules();
            const int at = int(std::find(offered.begin(), offered.end(), rule) - offered.begin());
            const Rule was = rule;
            rule = offered[size_t(std::clamp(at + delta, 0, int(offered.size()) - 1))];
            if (rule == was) break;
            drivers = 1;
            if (championship()) {
                const std::vector<int>& lengths = career_.data().championships.races;
                if (std::find(lengths.begin(), lengths.end(), races) == lengths.end()) races = lengths.front();
            }
            if (pinkSlip()) {
                // At first against a crew that would race.
                rival = 1;
                for (int c = kCrews - 1; c > 0; --c) {
                    if (rivalWould(c) == 0) rival = c;
                }
            }
            break;
        }
        case Setting::Route:
            route = std::max(std::min(route + delta, routeCount() - 1), 0);
            break;
        case Setting::Laps:
            if (!elimination()) lapsIndex = std::clamp(lapsIndex + delta, 0, 10);
            break;
        case Setting::Drivers:
            if (pinkSlip())
                rival = std::clamp(rival + delta, 1, kCrews - 1);
            else if (championship()) {
                const std::vector<int>& lengths = career_.data().championships.races;
                const int at = int(std::find(lengths.begin(), lengths.end(), races) - lengths.begin());
                races = lengths[size_t(std::clamp(at + delta, 0, int(lengths.size()) - 1))];
            } else
                drivers = oneDriver() ? 1 : std::clamp(drivers + delta, 1, 3);
            break;
        case Setting::Prize:
            prizeTier = std::max(prizeTier + delta, 0);
            if (prizeTier == 7) prizeTier = 6;
            break;
    }
}

bool Hosting::mayHost(int crew) const {
    const CrewState& l = career_.state().crews[size_t(crew)];
    return l.rights[3] && l.respect >= 1000;
}

int Hosting::stopError(size_t stop) const {
    if (career_.state().player.money < trackCost()) return 2;
    return stop < stops.size() && !mayHost(stops[stop].location) ? 1 : 0;
}

int Hosting::meetError() const {
    // docs/formats/career.md, "Hosting": the location crew's HOST right and
    // 1000 respect; a rival car meeting the criterion; the money.
    const CareerState& s = career_.state();
    int error = 0;
    if (!mayHost(location)) error = 1;
    if (criteriaType != 0 && !rivalCarFits()) error = 5;
    if (s.player.money < trackCost()) error = 2;
    return error;
}

bool Hosting::rivalCarFits() const {
    for (const CrewCar& c : career_.crewCars(1)) {
        const CareerCar& info = career_.data().cars[size_t(c.car)];
        if (criteriaType == 1 && info.country != country) continue;
        if (criteriaType == 2 && info.make != make) continue;
        if (!classFits(c.carClass, carClass)) continue;
        if (meetType == 5 && c.car == kCharger) continue;
        return true;
    }
    return false;
}

int Hosting::rivalWould(int crew) const {
    // As RACE FOR PINKS on the phone.
    const CrewState& c = career_.state().crews[size_t(crew)];
    if (!c.rights[2] && !career_.data().options.pinkSlipsAnyCrew) return 9;
    return c.pinkSlips >= 3 ? 6 : 0;
}

int Hosting::raceError() const {
    if (career_.state().player.money < trackCost()) return 2;
    if (!pinkSlip()) return 0;
    if (const int error = rivalWould(rival)) return error;
    if (career_.state().garage.size() >= size_t(kGarageSize)) return 7;
    bool car = false;
    for (const CrewCar& c : career_.crewCars(0)) car |= classFits(c.carClass, carClass);
    if (!car) return 8;
    return rivalCarFits() ? 0 : 5;
}

int Hosting::finalError() const {
    int error = raceError();
    for (size_t i = 0; championship() && error == 0 && i < stops.size(); ++i) error = stopError(i);
    if (attendance() < crewsNeeded()) error = 4;
    return error;
}

Event Hosting::meetRecord() const {
    Event e;
    e.date = date_;
    // A pink slip is the crew's, as one booked on the phone: no fee.
    e.host = uint8_t(pinkSlip() ? rival : 0);
    e.pinkSlip = pinkSlip() ? 1 : 0;
    e.location = uint8_t(location);
    e.type = meetType;
    e.fee = pinkSlip() ? 0 : kHostFee;
    e.carClass = carClass;
    if (elimination()) e.prizePart = kHostedElimination;
    if (championship()) e.prizePart = kHostedChampionship + races;
    if (criteriaType == 1) e.country = country;
    if (criteriaType == 2) e.make = make;
    return e;
}

bool Hosting::comes(int crew, const Event& e) const {
    // Crews 1 and 2 always come; the others need their RACE right, to go to
    // the location's events, a car that fits, and (crews 5..8) a different
    // meet type from the player's last. Open: the game's last test is in
    // hidden code.
    if (crew <= 0) return false;
    if (crew <= 2) return true;
    const CareerState& s = career_.state();
    const CrewState& c = s.crews[size_t(crew)];
    if (!c.rights[1] || !career_.data().crews[size_t(crew)].file.attends[e.location]) return false;
    if (crew > 4 && s.player.lastHostedMeet == e.type) return false;
    const CareerData& d = career_.data();
    bool car = false;
    for (const CrewCar& cc : career_.crewCars(crew)) {
        const CareerCar& info = d.cars[size_t(cc.car)];
        if (e.country && info.country != e.country) continue;
        if (e.make && info.make != e.make) continue;
        if (!classFits(cc.carClass, e.carClass)) continue;
        car = true;
        break;
    }
    return car;
}

int Hosting::attendance(std::array<bool, kCrews>* coming) const {
    if (pinkSlip()) {
        if (coming) {
            coming->fill(false);
            (*coming)[size_t(rival)] = true;
        }
        return 1;
    }
    const Event e = meetRecord();
    int n = 0;
    for (int c = 0; c < kCrews; ++c) {
        const bool yes = comes(c, e);
        if (coming) (*coming)[size_t(c)] = yes;
        n += yes ? 1 : 0;
    }
    return n;
}

int Hosting::create() {
    // docs/formats/career.md, "Hosting": the event on the chosen day.
    CareerState& s = career_.state();
    const CareerData& d = career_.data();
    core::CrtRandom& random = career_.random();
    Event e = meetRecord();
    career_.addMoney(-trackCost());
    EventRace& q = e.race;
    q.used = 1;
    q.type = raceType;
    const std::array<int, 3> p = prizes();
    if (!pinkSlip()) {
        q.prizes = {p[0], p[1], p[2]};
        e.purse = p[0] + p[1] + p[2];
    }
    const CrewData& l = d.crews[size_t(location)];
    q.routeIndex = route;
    if (raceType == 4) {
        q.driversPerCrew = uint8_t(drivers);
        q.routeId = route < int(l.circuits.size()) ? l.circuits[size_t(route)].id : 0;
        q.laps = uint8_t(laps());
        q.km = float(q.laps) * routeKm();
        q.maxCrews = 6;
    } else if (raceType == 5) {
        q.routeId = route < int(l.sprints.size()) ? l.sprints[size_t(route)].id : 0;
        q.km = routeKm();
        q.maxCrews = 3;
        q.driversPerCrew = 1;
        q.laps = 1;
    } else {
        q.driversPerCrew = uint8_t(drivers);
        q.routeId = route < int(l.p2p.size()) ? l.p2p[size_t(route)].id : 0;
        q.km = routeKm();
        q.maxCrews = 6;
        q.laps = 1;
    }
    q.teamRace = q.driversPerCrew > 1 ? 1 : 0;
    if (championship()) {
        std::vector<int> ids, lapsKept;
        for (size_t i = 0; i < stops.size(); ++i) {
            ids.push_back(stopRoute(i) ? stopRoute(i)->id : 0);
            lapsKept.push_back(stopLapsIndex(i));
        }
        setHostedRoutes(e, ids);
        setHostedLaps(e, lapsKept);
    }
    if (pinkSlip()) {
        q.driversPerCrew = 1;
        q.crews[0] = q.crews[size_t(rival)] = 1;
        q.crewCount = q.cars = 2;
        e.attending[0] = e.attending[size_t(rival)] = 1;
        e.racesMade = 1;
        // Dark, now and then wet, as the game's.
        e.timeOfDay = 3 + (random.next() & 1);
        e.weather = random.below(5) == 2 ? 2 : 1;
        return place(e);
    }
    // The crews racing: the coming crews in a shuffled order until full.
    std::array<bool, kCrews> coming{};
    attendance(&coming);
    std::array<int, kCrews> order{};
    for (int i = 0; i < kCrews; ++i) order[size_t(i)] = i;
    for (int i = 0; i < 50; ++i) {
        const int a = random.below(kCrews), b = random.below(kCrews);
        std::swap(order[size_t(a)], order[size_t(b)]);
    }
    for (int c : order) {
        e.attending[size_t(c)] = coming[size_t(c)] ? 1 : 0;
        if (q.cars >= 6 || q.crewCount >= q.maxCrews) break;
        if (!coming[size_t(c)]) continue;
        q.cars = uint8_t(q.cars + q.driversPerCrew);
        ++q.crewCount;
        q.crews[size_t(c)] = 1;
    }
    e.racesMade = 1;
    e.currentRace = 0;
    e.weather = (random.next() & 1) ? 1 : 2;
    e.timeOfDay = (random.next() & 3) + 1;
    s.player.lastHostedMeet = e.type;
    return place(e);
}

int Hosting::place(const Event& made) {
    CareerState& s = career_.state();
    Event e = made;
    int slot = -1;
    for (int k = 0; k < kEvents; ++k) {
        if (s.events[size_t(k)].used) continue;
        e.used = 1;
        s.events[size_t(k)] = e;
        slot = k;
        break;
    }
    if (slot < 0) return -1;
    career_.awards().clear();
    career_.respectNotes().clear();
    for (CrewState& c : s.crews) c.contactDamage = 0;
    career_.travelTo(slot);
    return slot;
}

} // namespace game::career
