// careercheck: careers without graphics (docs/formats/career.md).
//
//   careercheck <juiced-folder> <juicey.dat> [--events]
//       reads a profile's CMSGlobal.sav (game::career::readCareerSave),
//       writes it back and checks the bytes are the same, prints a summary
//       and checks every event against the rules ("Events").
//   careercheck <juiced-folder> --new [seed] [days] [--after-intro] [--events]
//       starts a new career with rand() seeded `seed` (default 1), checks
//       its events, passes `days` days (default 365) opening the calendar
//       each day, and checks the events and the clock after each. With
//       --after-intro the intro ends at once and progress is made up (races
//       judged, respect, bought cars), to reach the rules of a later career.
//
//   careercheck <juiced-folder> --new [seed] [days] --soak N [--race]
//       plays N of a new career's events after its intro, as the front end
//       does: travels to the next one, enters it (or watches), races it
//       (made up; with --race driven by the AI), its results and respect,
//       repairs, tuning packs, styling, the dealer; checks every car, the
//       events and a save that reads back the same after each.
//   ... --options <file>: with a mod's config/career-options.toml
//       (docs/port/career-options.md).
//
// Reads only; never writes a profile.

#include "assets/frontend/high_scores.h"
#include "assets/frontend/profile_save.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/career/career.h"
#include "game/career/career_cars.h"
#include "game/career/career_hosting.h"
#include "game/career/career_meeting.h"
#include "game/career/career_race.h"
#include "game/career/career_race_respect.h"
#include "game/career/career_results.h"
#include "game/career/career_save.h"
#include "game/career/career_styling.h"
#include "game/career/career_tuning.h"
#include "game/race/race_session.h"
#include "game/race/race_track.h"
#include "game/race/replay_file.h"
#include "physics/collision_mesh.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace {

using namespace game::career;

const char* typeName(int t) {
    switch (t) {
        case 0:
            return "challenge";
        case 2:
            return "show off";
        case 3:
            return "p2p";
        case 4:
            return "circuit";
        case 5:
            return "sprint";
        default:
            return "?";
    }
}

void printEvents(const CareerState& s) {
    for (size_t i = 0; i < s.events.size(); ++i) {
        const Event& e = s.events[i];
        if (!e.used) continue;
        std::printf(
            "  %2zu  day %2d month %d  host %d  %-9s class %d  fee %6d  purse %6d  route %3d  laps %3d  "
            "crews %d x %d  prizes %d/%d/%d  time %d weather %d%s%s\n",
            i, e.date.day, e.date.month, e.host, typeName(e.type), e.carClass, e.fee, e.purse, e.race.routeId,
            e.race.laps, e.race.crewCount, e.race.driversPerCrew, e.race.prizes[0], e.race.prizes[1], e.race.prizes[2],
            e.timeOfDay, e.weather, e.closed ? "  closed" : "", e.prototype ? "  prototype" : "");
    }
}

// The rules an event must hold (docs/formats/career.md, "Making an event",
// "The race of an event"). Prints each problem; returns their count.
int checkEvent(const Event& e, size_t slot, const CareerData& d, bool intro) {
    int problems = 0;
    const auto bad = [&](const char* what) {
        std::printf("  event %zu (day %d month %d): %s\n", slot, e.date.day, e.date.month, what);
        ++problems;
    };
    if (e.host < 1 || e.host > 8) {
        if (e.host != 0) bad("host out of range");
        return problems;
    }
    const CrewData& host = d.crews[e.host];
    const EventRace& q = e.race;
    const bool showOff = e.type == int(EventType::ShowOff);
    if (showOff != (e.carClass == 8)) bad("class 8 is not a Show Off's alone");
    if (e.location != e.host) bad("location is not the host");
    int fee = showOff ? 0 : host.file.entranceFee * (e.partsPrizeOn ? 2 : 1) * (e.prototype ? 3 : 1);
    if (!intro && e.fee != fee) bad("fee");
    int attending = 0;
    for (uint8_t a : e.attending) attending += a;
    if (!e.attending[e.host]) bad("host not attending");
    // (the phone's events, a pink slip or a challenge: the player and the host)
    const bool special = e.pinkSlip || e.hostChallenge || e.crewChallenge;
    if (!intro && !special && attending < 3) bad("fewer than 3 crews attending");
    int crews = 0;
    for (int c = 0; c < kCrews; ++c) {
        if (q.crews[c] && !e.attending[c]) bad("a racing crew does not attend");
        crews += q.crews[c];
    }
    if (crews != q.crewCount) bad("crew count");
    if (q.cars != q.crewCount * q.driversPerCrew) bad("cars");
    if (q.driversPerCrew < 1 || q.driversPerCrew > 3) bad("drivers per crew");
    if ((q.driversPerCrew > 1) != (q.teamRace != 0)) bad("team race flag");
    const std::vector<RouteRef>* routes = nullptr;
    int maxCrews = 0;
    switch (EventType(e.type)) {
        case EventType::ShowOff:
            routes = &host.cruises;
            maxCrews = 1;
            break;
        case EventType::PointToPoint:
            routes = &host.p2p;
            maxCrews = 6;
            break;
        case EventType::Circuit:
            routes = &host.circuits;
            maxCrews = 6;
            break;
        case EventType::Sprint:
            routes = &host.sprints;
            maxCrews = 4;
            break;
        default:
            break;
    }
    if (q.maxCrews != maxCrews) bad("most crews");
    if (q.crewCount > maxCrews || q.cars > 6 + 2) bad("too many crews or cars");
    if (routes) {
        if (q.routeIndex < 0 || q.routeIndex >= int(routes->size())) {
            bad("route index");
        } else {
            const RouteRef& r = (*routes)[size_t(q.routeIndex)];
            if (r.id != q.routeId) bad("route id is not the host's route");
            if (e.type == int(EventType::Circuit)) {
                if (!intro && !e.prototype) {
                    const int laps = std::max(2, int(std::nearbyint(float(16 - e.carClass) / r.km)));
                    if (q.laps != laps) bad("laps");
                }
                if (!intro && std::fabs(q.km - float(q.laps) * r.km) > 0.01f) bad("length");
            } else if (showOff) {
                if (q.laps != 127 || q.km != 1.0f) bad("Show Off laps or length");
            } else if (q.laps != 1 || std::fabs(q.km - r.km) > 0.01f) {
                bad("laps or length");
            }
        }
    }
    if (!intro) {
        // The prizes are worked out for the crews racing when the event is
        // made; the player's crew, joining, either took a rival's place or
        // was added (one crew more), and the prizes stay.
        const auto prizesFor = [&](int crews) {
            std::array<int, 3> prizes{};
            const auto& m = host.file.prizes;
            if (crews == 2 || crews == 3) prizes = {m[0], 0, 0};
            if (crews == 4) prizes = {m[0], m[2], 0};
            if (crews == 5 || crews == 6) prizes = {m[0], m[1], m[2]};
            if (e.pinkSlip || e.crewChallenge) prizes = {0, 0, 0};
            for (int& p : prizes) {
                p = int(float(p) * d.classPrizeFactors[size_t(e.carClass)]);
                p *= (e.partsPrizeOn ? 2 : 1) * (e.prototype ? 3 : 1);
            }
            return prizes;
        };
        const std::array<int, 3> made = prizesFor(q.crewCount);
        const bool joined = q.crews[0] && q.prizes != made && q.prizes == prizesFor(q.crewCount - 1);
        const std::array<int, 3> prizes = joined ? prizesFor(q.crewCount - 1) : made;
        for (int k = 0; k < 3; ++k) {
            if (q.prizes[size_t(k)] != prizes[size_t(k)]) bad("prize");
        }
        if (e.purse != prizes[0] + prizes[1] + prizes[2]) bad("purse");
    }
    if (e.timeOfDay < 1 || e.timeOfDay > 4 || e.weather < 1 || e.weather > 2) bad("time of day or weather");
    return problems;
}

int checkEvents(const CareerState& s, const CareerData& d) {
    int problems = 0;
    for (size_t i = 0; i < s.events.size(); ++i) {
        const Event& a = s.events[i];
        if (!a.used) continue;
        for (size_t j = i + 1; j < s.events.size(); ++j) {
            if (s.events[j].used && s.events[j].date == a.date) {
                std::printf("  events %zu and %zu share a date\n", i, j);
                ++problems;
            }
        }
        if (a.open() && a.date.before(s.clock.today)) {
            std::printf("  event %zu open but past\n", i);
            ++problems;
        }
        const bool intro = a.date == Date{0, 0} && a.host == 1 && a.attending[0];
        problems += checkEvent(a, i, d, intro);
    }
    return problems;
}

void summary(const CareerState& s, const CareerData& data) {
    int open = 0;
    for (const Event& e : s.events) open += e.open() ? 1 : 0;
    std::printf("today day %d month %d (day %d), %d events open; money %d; %zu cars; races judged %d; intro %s\n",
                s.clock.today.day, s.clock.today.month, s.clock.dayCount, open, s.player.money, s.garage.size(),
                s.player.racesJudged, s.player.introPending ? "on" : "off");
    for (const CarRecord& c : s.garage) {
        std::printf("  car %s  %.1f bhp  tint %d  wear tyres %.4f brakes %.4f  nitro %.2f\n", c.id().c_str(),
                    double(c.bhp), c.tintPercent, double(c.tyreWear), double(c.brakeWear), double(c.nitroTank));
        // Its car table entry's unlocks ("Unlocks"): parts by category, looks
        // by slot, paint, the place in the unlock table.
        const size_t t = size_t(recordCar(c, data));
        std::printf("    unlocks: parts");
        for (const int8_t u : s.player.partUnlocks[t]) std::printf(" %d", u);
        std::printf("  visual");
        for (const int8_t u : s.player.visualUnlocks[t]) std::printf(" %d", u);
        std::printf("  paint %d  place %d\n", s.player.paintUnlock[t], s.player.unlockPlace[t]);
    }
    std::printf("respect:");
    for (int i = 1; i < kCrews; ++i) std::printf(" %d", s.crews[size_t(i)].respect);
    std::printf("\ndealer: %zu cars, top tier %d:", s.dealer.stock.size(), s.dealer.topTier);
    for (const StockCar& c : s.dealer.stock) std::printf(" %d/%d/%dbhp/%d", c.car, c.price, c.bhp, c.condition);
    std::printf("\n");
}

// The saved cars against the port's rules: each garage car's power from its
// parts, its capped value against the player's references, and each stock
// car's price from its car, mileage and condition (one of the five price
// draws must give it).
int checkCars(const CareerState& s, const CareerData& d) {
    int problems = 0;
    for (const CarRecord& c : s.garage) {
        const int car = recordCar(c, d);
        const float power = d.power(car, c.parts, c.chip);
        const bool ok = std::fabs(power - c.bhp) < 0.05f;
        std::printf("  %s: saved %.2f bhp, from its parts %.2f%s; value %d, capped %d\n", c.id().c_str(), double(c.bhp),
                    double(power), ok ? "" : "  DIFFERENT", carValue(c, d), cappedCarValue(c, d));
        problems += ok ? 0 : 1;
    }
    std::printf("  references: collection %d, best car %d\n", s.player.collectionCheck, s.player.bestCarCheck);
    std::printf("  crew references: Public Chaos collection %.1f, Omega Tau best car %.1f\n",
                s.crews[6].collectionReference, s.crews[5].bestCarReference);
    for (const StockCar& st : s.dealer.stock) {
        const CareerCar& info = d.cars[size_t(st.car)];
        bool found = false;
        for (int r = 0; r < 5 && !found; ++r) {
            int price = info.value + 100 * r;
            if (st.used && !info.soldUsed) price = int(float(int(float(price) * 0.8f)) - float(st.mileage) * 0.1f);
            if (st.condition == 2) price = int(float(price) * 0.9f);
            found = price == st.price;
        }
        const int bhp = int(d.power(st.car, {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1}, 1.0f));
        if (!found || bhp != st.bhp || st.drive != info.drive) {
            std::printf("  stock car %d (%s): price %d, mileage %d, condition %d, %d bhp, drive %d: %s%s%s\n", st.car,
                        info.id.c_str(), st.price, st.mileage, st.condition, st.bhp, st.drive,
                        found ? "" : "no price draw gives it ", bhp != st.bhp ? "power differs " : "",
                        st.drive != info.drive ? "drive differs" : "");
            ++problems;
        }
    }
    return problems;
}

// The dealer's most powerful car into the garage, as bought.
void buyBest(Career& career) {
    CareerState& s = career.state();
    const StockCar* best = nullptr;
    for (const StockCar& c : s.dealer.stock) {
        if (!best || c.bhp > best->bhp) best = &c;
    }
    if (!best || s.garage.size() >= size_t(kGarageSize)) return;
    CarRecord r = newCarRecord(career.data(), best->car);
    computePower(r, career.data());
    s.garage.push_back(r);
    career.garageChanged();
}

// Runs a career race without graphics, every car (the player's too)
// driven by the AI, as racecheck does; its finishes as a RaceOutcome.
RaceOutcome runRace(const std::string& installDir, const CareerRace& race, const Career& career,
                    const Meeting& meeting) {
    const game::RaceTrack track = game::loadRaceTrack(installDir, race.spec.location);
    const physics::CollisionMesh ground(track.collision);
    game::RaceSession session(track.route, &ground, race.spec.laps);
    session.setSprint(race.spec.type == "Sprint");
    session.setWet(core::toLower(race.spec.weather) == "wet");
    session.setChallenge(game::RaceSession::challengeOf(race.spec.type), race.spec.challenge);
    session.setAiLevel(race.spec.aiLevel, race.spec.aiLevelThrottle);
    session.setCareerGrid(true);
    session.setElimination(race.spec.elimination, race.spec.eliminationSeconds);
    const game::PartsData parts = game::loadPartsData(installDir);
    for (const game::RaceEntry& e : race.entries) {
        game::addRaceEntry(session, e, game::loadRaceCar(installDir, e.car, e.parts, &parts), false,
                           e.car + (e.player ? "*" : ""));
    }
    session.placeOnGrid();
    const float limit = session.raceDistance() / 100.0f / 8.0f + 60.0f;
    // The respect the HUD would show, followed as the race goes.
    RaceRespect respect(career, meeting, {}, "");
    respect.start();
    const bool counting = RaceRespect::runs(meeting);
    int lastEstimate = 0;
    while (session.raceTime() < limit) {
        session.update(0.25f, {});
        if (counting && session.finishers() == 0) {
            respect.update(session, nullptr, 0.25f);
            lastEstimate = respect.estimate();
        }
        int finished = 0;
        for (int i = 0; i < session.carCount(); ++i) finished += session.car(i).finished;
        if (finished == session.carCount()) break;
    }
    RaceOutcome outcome;
    for (int i = 0; i < session.carCount(); ++i) {
        const auto& c = session.car(i);
        const game::CarDamage& d = c.damage;
        outcome.drivers.push_back(
            {c.finished,
             c.finishTime,
             -1,
             {d.cellDents(), d.steeringDamaged(), d.turboBlown(), d.nitroLeaking(), d.neonDamaged(), d.neonGone()},
             c.wear.tyres(),
             c.wear.brakes(),
             c.vehicle->nitroLeft(),
             c.out});
    }
    for (size_t k = 0; k < outcome.contactDamage.size(); ++k)
        outcome.contactDamage[k] = float(session.crewContacts()[k]);
    outcome.gap = RaceRespect::gapBeforeFinish(career, meeting, session.standingsBeforeFinish(),
                                               session.standingsBeforeFinishTime());
    if (counting)
        std::printf("  respect estimate %d before the first finish (gap %d m), best car %d, collection %d\n",
                    lastEstimate, outcome.gap, respect.bestCar(), respect.collection());
    return outcome;
}

// Going to events: the first the player can enter (entered, the cars
// chosen, the grid built) and the first they can only watch (the grid and
// the odds). Prints them; returns the problems found.
int meetings(Career& career, const std::string& installDir, bool raceIt) {
    int problems = 0;
    CareerState& s = career.state();
    bool entered = false, watched = false;
    for (int slot = 0; slot < kEvents && !(entered && watched); ++slot) {
        if (!s.events[size_t(slot)].open()) continue;
        Meeting m(career, slot);
        const bool enter = !entered && m.canEnter();
        const bool watch = !watched && !enter && m.canWatch();
        if (!enter && !watch) continue;
        const Event& e = m.event();
        std::printf("meeting at slot %d: %s, host %d, class %d, %d x %d, %zu cars may race\n", slot, typeName(e.type),
                    e.host, e.carClass, e.race.crewCount, e.race.driversPerCrew, m.eligibleCars().size());
        if (enter) {
            entered = true;
            if (m.enter()) {
                std::vector<int> drivers;
                for (int k = 0; k < m.driversPerCrew(); ++k) drivers.push_back(k);
                m.setDrivers(drivers);
            }
            std::vector<int> cars(m.eligibleCars().begin(), m.eligibleCars().begin() + m.driversPerCrew());
            if (!m.chooseCars(cars)) {
                std::printf("  the cars were refused\n");
                ++problems;
            }
        } else {
            watched = true;
            m.watch();
        }
        m.buildGrid();
        int fromPlayer = 0;
        for (size_t i = 0; i < m.grid().size(); ++i) {
            const Meeting::GridEntry& g = m.grid()[i];
            fromPlayer += g.crew == 0 ? 1 : 0;
            const auto& odds = m.odds()[size_t(g.crew)];
            std::printf("  %zu: crew %d member %d (%s) in %s, %.0f bhp, class %d%s", i, g.crew, g.member,
                        g.name.c_str(), career.data().cars[size_t(g.carTable)].id.c_str(),
                        double(career.crewCars(g.crew)[size_t(g.car)].bhp),
                        career.crewCars(g.crew)[size_t(g.car)].carClass, g.crew == 0 ? "  (player)" : "");
            if (m.watching() && g.member == 0) std::printf("  odds %d:%d", odds.num, odds.den);
            std::printf("\n");
            if (e.carClass != 8 && career.crewCars(g.crew)[size_t(g.car)].carClass != e.carClass && g.crew != 0 &&
                !s.player.introPending)
                std::printf("    (a rival car not of the event's class)\n");
        }
        if (m.grid().size() != size_t(std::min(e.race.crewCount * e.race.driversPerCrew, 6))) {
            std::printf("  the grid has %zu places\n", m.grid().size());
            ++problems;
        }
        if (enter && fromPlayer != m.driversPerCrew()) {
            std::printf("  the player's crew has %d places\n", fromPlayer);
            ++problems;
        }
        if (m.watching() && !m.grid().empty()) m.stakes()[size_t(m.grid().back().crew)] = 1000;
        const Meeting::RaceSettings r = m.startRace();
        std::printf("  race: route %d, %d laps, time %d, weather %d\n", r.routeId, r.laps, r.timeOfDay, r.weather);
        // A made-up race: the grid finishes in reverse order, the last
        // driver does not finish; the player's crew knocks crew 1 once.
        RaceOutcome outcome;
        outcome.recordTime = 60.0f;
        if (raceIt && enter) {
            const CareerRace cr = careerRace(career, m, r, assets::readNumberedList("record-routes.toml"));
            std::printf("  racing%s %s %s, %d laps, %s %s, AI level %.0f:",
                        cr.spec.elimination ? " an elimination," : "", cr.spec.type.c_str(), cr.spec.location.c_str(),
                        cr.spec.laps, cr.spec.time.c_str(), cr.spec.weather.c_str(), double(cr.spec.aiLevel));
            for (const auto& e : cr.entries)
                std::printf(" %s%s (%.2f)", e.car.c_str(), e.player ? "*" : "", double(e.skill));
            std::printf("\n");
            outcome = runRace(installDir, cr, career, m);
            outcome.recordTime = 60.0f;
            for (size_t i = 0; i < outcome.drivers.size(); ++i)
                std::printf("  driver %zu: %s %.1f s\n", i,
                            outcome.drivers[i].out        ? "out"
                            : outcome.drivers[i].finished ? "finished"
                                                          : "dnf",
                            double(outcome.drivers[i].time));
        } else {
            for (size_t i = 0; i < m.grid().size(); ++i)
                outcome.drivers.push_back({i + 1 < m.grid().size(), 100.0f - float(i), -1, {}});
            outcome.contactDamage[1] = 10;
        }
        const int moneyBefore = s.player.money;
        RaceResult result(career, m, outcome);
        std::printf("  places:");
        for (const auto& place : result.places()) std::printf(" crew %d (%.1f s)", place.crew, double(place.time));
        const int won = result.payOut();
        std::printf("\n  winnings %d (money %d -> %d)\n", won, moneyBefore, s.player.money);
        for (size_t g = 0; g < s.garage.size(); ++g)
            std::printf("  garage car %zu: body damage %.3f, repair %.0f\n", g, double(bodyDamage(s.garage[g])),
                        double(repairCost(s.garage[g], career.data(), bodyDamage(s.garage[g]))));
        result.close();
        for (const RespectNote& n : career.respectNotes())
            std::printf("  respect: crew %d %s %d by %.1f\n", n.crew,
                        n.kind == RespectNote::Kind::Up        ? "up"
                        : n.kind == RespectNote::Kind::Down    ? "down"
                        : n.kind == RespectNote::Kind::Granted ? "grants"
                                                               : "revokes",
                        n.category, double(n.change));
        for (const Award& a : career.awards()) std::printf("  award %d (%d, %d)\n", int(a.kind), a.value, a.detail);
        for (const Meeting::GridEntry& g : m.grid()) {
            if (g.crew != 0) continue;
            const size_t t = size_t(g.carTable);
            std::printf("  raced car %zu unlocks: parts", t);
            for (const int8_t u : s.player.partUnlocks[t]) std::printf(" %d", u);
            std::printf("  visual");
            for (const int8_t u : s.player.visualUnlocks[t]) std::printf(" %d", u);
            std::printf("  place %d\n", s.player.unlockPlace[t]);
        }
        career.commitRespect();
        if (!m.event().closed) {
            std::printf("  the event is not closed\n");
            ++problems;
        }
    }
    return problems;
}

// What must hold of a career at any time: the money, the garage, every
// car's parts and power, the events, a save that reads back the same.
int checkCareer(Career& career, const std::string& when) {
    const CareerData& d = career.data();
    CareerState& s = career.state();
    int problems = 0;
    const auto fail = [&](const std::string& what) {
        std::printf("  %s: %s\n", when.c_str(), what.c_str());
        ++problems;
    };
    if (s.player.money < 0) fail("money below 0");
    if (s.garage.size() > size_t(kGarageSize)) fail("more than " + std::to_string(kGarageSize) + " cars");
    for (size_t g = 0; g < s.garage.size(); ++g) {
        const CarRecord& r = s.garage[g];
        const std::string car = "car " + std::to_string(g) + " (" + r.id() + ")";
        const int index = recordCar(r, d);
        if (index <= 0) {
            fail(car + ": not in the car table");
            continue;
        }
        for (int k = 0; k < kSlots; ++k) {
            const int part = r.parts[size_t(k)];
            const size_t n = d.parts->catalogue.of(assets::PartCategory(k)).size();
            if (part < -1 || (part >= 0 && size_t(part) >= n))
                fail(car + ": part " + std::to_string(k) + " out of range");
        }
        const assets::CarDef* def = d.cars[size_t(index)].def;
        for (int v = 0; def && v < assets::kVisualSlots; ++v) {
            const int value = r.visual[size_t(v)];
            const size_t n = assets::partList(*def, v).meshes.size();
            if (value != -1 && value != 127 && (value < 0 || size_t(value) >= std::max<size_t>(n, 1)))
                fail(car + ": visual slot " + std::to_string(v) + " = " + std::to_string(value));
        }
        CarRecord again = r;
        computePower(again, d);
        if (again.bhp != r.bhp)
            fail(car + ": power " + std::to_string(r.bhp) + ", " + std::to_string(again.bhp) + " again");
        if (r.nitroTank < 0.0f || r.nitroTank > 15.0f) fail(car + ": nitro tank " + std::to_string(r.nitroTank));
        if (r.tyreWear < 0.0f || r.tyreWear > 1.0f || r.brakeWear < 0.0f || r.brakeWear > 1.0f) fail(car + ": wear");
        if (r.chip < 0.95f - 1e-4f || r.chip > 1.05f + 1e-4f || r.gearSlider < 0.0f || r.gearSlider > 1.0f)
            fail(car + ": chip or gears");
    }
    problems += checkEvents(s, d);
    const std::vector<uint8_t> saved = writeCareerSave(s);
    if (writeCareerSave(readCareerSave(saved)) != saved || saved.size() != kCareerSaveSize)
        fail("the save does not read back the same");
    return problems;
}

// The next open event from today on, -1 none.
int nextEvent(const CareerState& s) {
    int best = -1;
    for (int slot = 0; slot < kEvents; ++slot) {
        const Event& e = s.events[size_t(slot)];
        if (!e.open() || e.date.before(s.clock.today)) continue;
        if (best < 0 || e.date.before(s.events[size_t(best)].date)) best = slot;
    }
    return best;
}

int soak(Career& career, const std::string& installDir, int count, bool raceIt) {
    CareerState& s = career.state();
    const CareerData& d = career.data();
    int problems = checkCareer(career, "start");
    int entered = 0, watched = 0, skipped = 0, packs = 0, styled = 0, bought = 0, sold = 0, repaired = 0;
    // The made-up races' own draws (the career's rand() keeps its sequence).
    core::CrtRandom outcomes(12345);
    for (int n = 0; n < count; ++n) {
        career.openCalendar();
        const int slot = nextEvent(s);
        if (slot < 0) {
            career.advanceDay();
            continue;
        }
        career.travelTo(slot);
        // The garage looked after first: what needs repair, repaired.
        for (size_t g = 0; g < s.garage.size(); ++g) {
            if (needsRepair(s.garage[g]) && career.repairCar(int(g)) == Career::Deal::Done) ++repaired;
        }
        Meeting m(career, slot);
        const bool enter = m.canEnter() && int(m.eligibleCars().size()) >= m.driversPerCrew();
        const bool watch = !enter && m.canWatch();
        if (!enter && !watch) {
            ++skipped;
            career.advanceDay();
            problems += checkCareer(career, "event " + std::to_string(n) + " (skipped)");
            continue;
        }
        if (enter) {
            if (m.enter()) {
                std::vector<int> drivers;
                for (int k = 0; k < m.driversPerCrew(); ++k) drivers.push_back(k);
                m.setDrivers(drivers);
            }
            const std::vector<int> cars(m.eligibleCars().begin(), m.eligibleCars().begin() + m.driversPerCrew());
            if (!m.chooseCars(cars)) {
                std::printf("  event %d: the cars were refused\n", n);
                ++problems;
            }
            ++entered;
        } else {
            m.watch();
            ++watched;
        }
        m.buildGrid();
        if (m.watching() && !m.grid().empty()) m.stakes()[size_t(m.grid().back().crew)] = 100;
        const Meeting::RaceSettings settings = m.startRace();
        RaceOutcome outcome;
        outcome.recordTime = 60.0f;
        if (raceIt && enter) {
            const CareerRace cr = careerRace(career, m, settings, assets::readNumberedList("record-routes.toml"));
            outcome = runRace(installDir, cr, career, m);
            outcome.recordTime = 60.0f;
        } else {
            // A made-up finish: times drawn, now and then one not finishing;
            // a little damage on each car, a knock on a crew.
            for (size_t i = 0; i < m.grid().size(); ++i) {
                DriverFinish f;
                f.finished = outcomes.below(10) != 0;
                f.time = 90.0f + float(outcomes.below(3000)) * 0.01f;
                for (int k = outcomes.below(4); k > 0; --k) f.damage.cells[size_t(outcomes.below(256))] = 2.0f;
                outcome.drivers.push_back(f);
            }
            outcome.contactDamage[size_t(1 + outcomes.below(kCrews - 1))] = float(outcomes.below(20));
            outcome.challengePassed = outcomes.below(2) != 0;
            outcome.showOffScore = float(outcomes.below(50000));
        }
        {
            RaceResult result(career, m, outcome);
            if (m.event().crewChallenge)
                result.payChallenge();
            else
                result.payOut();
            result.close();
        }
        // A real race: the crew's cars keep its wear.
        if (raceIt && enter) {
            for (const Meeting::GridEntry& g : m.grid()) {
                if (g.crew != 0 || g.car < 0 || size_t(g.car) >= career.state().garage.size()) continue;
                const CarRecord& c = career.state().garage[size_t(g.car)];
                std::printf("  raced %s: wear tyres %.4f brakes %.4f, nitro %.2f\n", c.id().c_str(), double(c.tyreWear),
                            double(c.brakeWear), double(c.nitroTank));
            }
        }
        career.commitRespect();
        career.awards().clear();
        career.respectNotes().clear();
        if (!m.event().closed) {
            std::printf("  event %d: not closed\n", n);
            ++problems;
        }
        // The workshop and the dealer now and then.
        if (n % 3 == 2 && !s.garage.empty()) {
            const std::vector<TuningPack> offer = tuningPacks(s.garage[0], d, s.player, career.random());
            for (const TuningPack& p : offer) {
                if (float(s.player.money) <= p.price) continue;
                career.addMoney(-int(p.price));
                fitPack(s.garage[0], s.player, p, d);
                career.garageChanged();
                ++packs;
                break;
            }
        }
        if (n % 5 == 4 && !s.garage.empty()) {
            CarRecord& r = s.garage[0];
            const int price = bodyKitPrice(1, fittedEntry(r.visual[3]));
            if (s.player.money >= price) {
                payStyling(career, r, price);
                ++styled;
            }
        }
        if (n % 10 == 9 && !s.dealer.stock.empty() && s.garage.size() < 6) {
            career.viewStock(0);
            if (career.buyCar(0) == Career::Deal::Done) ++bought;
        }
        if (n % 7 == 6 && s.garage.size() > 4) {
            career.sellCar(int(s.garage.size()) - 1);
            ++sold;
        }
        career.advanceDay();
        problems += checkCareer(career, "event " + std::to_string(n));
    }
    int respect = 0;
    for (int c = 1; c < kCrews; ++c) respect += s.crews[size_t(c)].respect;
    std::printf(
        "soak: %d events (%d entered, %d watched, %d skipped); day %d month %d; money %d; %zu cars; "
        "respect %d; %d repairs, %d packs, %d styling, %d bought, %d sold; %d problems\n",
        count, entered, watched, skipped, s.clock.today.day, s.clock.today.month, s.player.money, s.garage.size(),
        respect, repaired, packs, styled, bought, sold, problems);
    return problems;
}

// The advice on a saved career: ten choices in a row (each 1300 draws) and
// whether one opens by itself (docs/formats/career.md, "Advice").
int adviceCheck(std::shared_ptr<const CareerData> data, const CareerState& state) {
    namespace advice = game::career::advice;
    core::CrtRandom random(1);
    Career career(std::move(data), random);
    career.load(state);
    int problems = 0;
    std::printf("advice priorities:");
    for (int k = 0; k < 13; ++k) {
        int event = -1;
        std::printf(" %d:%d", k, advice::priority(career, game::career::AdviceKind(k), event));
    }
    std::printf("\n");
    for (int i = 0; i < 10; ++i) {
        const game::career::AdviceKind k = advice::choose(career);
        const int slot = career.advice.event;
        std::printf("advice %d: %d (title line %d), event %d", i, int(k), advice::titleLine(k), slot);
        if (slot >= 0) {
            const Event& e = career.state().events[size_t(slot)];
            std::printf(" (host %d, race type %d, %d/%d)", e.host, e.race.type, e.date.day, e.date.month + 1);
            if (!e.open()) {
                std::printf(" NOT OPEN");
                ++problems;
            }
        }
        std::printf("\n");
    }
    const bool opens = advice::opensByItself(career);
    std::printf("opens by itself: %s (challenge crew %d #%d, %d bhp)\n", opens ? "yes" : "no",
                career.advice.challengeCrew, career.advice.challengeIndex, career.advice.challengeBhp);
    return problems;
}

} // namespace

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: careercheck <juiced-folder> <juicey.dat> [--events]\n"
                     "       careercheck <juiced-folder> --new [seed] [days] [--events]\n");
        return 2;
    }
    bool events = false, afterIntro = false, meet = false, raceIt = false, hostIt = false, adviceIt = false;
    int soakCount = 0;
    for (int i = 3; i < argc; ++i) {
        if (std::string(argv[i]) == "--soak" && i + 1 < argc) soakCount = std::atoi(argv[i + 1]);
        events |= std::string(argv[i]) == "--events";
        adviceIt |= std::string(argv[i]) == "--advice";
        meet |= std::string(argv[i]) == "--meet";
        raceIt |= std::string(argv[i]) == "--race";
        hostIt |= std::string(argv[i]) == "--host";
        afterIntro |= std::string(argv[i]) == "--after-intro";
    }
    try {
        // A replay file pair (docs/formats/replays.md): its race, cars and
        // keys, and car 0 sampled through the recording.
        if (std::string(argv[2]) == "--replay" && argc > 3) {
            const std::string base = std::string(argv[1]) + "/" + argv[3];
            const auto hdr = core::GameFiles::readFile(base + ".hdr"), dat = core::GameFiles::readFile(base + ".dat");
            if (!hdr || !dat) throw std::runtime_error("no " + base + ".hdr/.dat");
            const game::ReplayFile f = game::readReplayFile(*hdr, *dat);
            std::printf("%s (%s): type %d, %d laps, time %d, weather %d, %.3f s, %zu cars\n", f.route.c_str(),
                        f.routeName.c_str(), f.raceType, f.laps, f.timeOfDay, f.weather, double(f.length),
                        f.cars.size());
            for (size_t c = 0; c < f.cars.size(); ++c) {
                const std::vector<game::ReplayKey>& k = f.keys[c];
                std::printf("  car %zu %s: %zu keys, %.2f..%.2f s\n", c, f.cars[c].name.data(), k.size(),
                            k.empty() ? 0.0 : double(k.front().time), k.empty() ? 0.0 : double(k.back().time));
            }
            for (float t : {0.0f, 4.0f, 10.0f, 10.1f, 30.0f, f.length}) {
                game::ReplayKey k;
                if (!game::sampleReplay(f, 0, t, k)) continue;
                std::printf(
                    "  car 0 at %6.2f s: (%.2f %.2f %.2f) q (%.3f %.3f %.3f %.3f) gear %d rpm %.0f thr %.2f "
                    "steer %.2f wheel %.1f\n",
                    double(t), double(k.position.x), double(k.position.y), double(k.position.z), double(k.qx),
                    double(k.qy), double(k.qz), double(k.qw), k.gear, double(k.rpm), double(k.throttle),
                    double(k.steering), double(k.wheelSpin[0]));
            }
            return 0;
        }
        auto loaded = std::make_shared<CareerData>(*loadCareerData(argv[1]));
        for (int i = 3; i + 1 < argc; ++i) {
            if (std::string(argv[i]) != "--options") continue;
            const auto text = core::GameFiles::readFile(argv[i + 1]);
            if (!text) throw std::runtime_error(std::string("no ") + argv[i + 1]);
            game::career::addCareerOptions(loaded->options, {text->begin(), text->end()}, argv[i + 1]);
        }
        const std::shared_ptr<const CareerData> data = loaded;
        if (std::string(argv[2]) == "--new") {
            const uint32_t seed = argc > 3 && argv[3][0] != '-' ? uint32_t(std::strtoul(argv[3], nullptr, 10)) : 1;
            const int days = argc > 4 && argv[4][0] != '-' ? std::atoi(argv[4]) : 365;
            core::CrtRandom random(seed);
            Career career(data, random);
            career.startNew("Player");
            summary(career.state(), *data);
            if (events) printEvents(career.state());
            int problems = checkEvents(career.state(), *data);
            CareerState& st = career.state();
            if (afterIntro) {
                // As if the intro ended at the dealer and the player bought its
                // dearest car; then progress is made up: a race judged and
                // respect from every rival every week, the dealer's most
                // powerful car bought every two months.
                st.player.introPending = 0;
                st.introDone = 1;
                st.garage.clear();
                buyBest(career);
            }
            int messages = 0;
            std::map<std::string, int> tally;
            std::set<std::pair<int, int>> seen;
            for (int day = 0; day < days; ++day) {
                career.advanceDay();
                if (afterIntro && day % 7 == 6) {
                    ++st.player.racesJudged;
                    for (int c = 1; c < kCrews; ++c) {
                        CrewState& crew = st.crews[size_t(c)];
                        crew.respect += 40 - 4 * c;
                        for (int k = 0; k < 3; ++k)
                            crew.rights[size_t(k)] = crew.respect >= data->rightsRespect[size_t(k)];
                    }
                }
                if (afterIntro && day % 60 == 59) buyBest(career);
                career.openCalendar();
                problems += checkEvents(st, *data);
                if (career.openEventCount() < 20) {
                    std::printf("  day %d: %d events open\n", day + 1, career.openEventCount());
                    ++problems;
                }
                for (const Event& e : st.events) {
                    if (!e.used || !seen.insert({e.date.month, e.date.day}).second) continue;
                    ++tally["host " + std::to_string(e.host)];
                    ++tally[std::string("type ") + typeName(e.type)];
                    ++tally["class " + std::to_string(e.carClass)];
                    if (e.prototype) ++tally["prototype"];
                    if (e.partsPrizeOn) ++tally["parts prize"];
                    if (e.country || e.make) ++tally["criterion"];
                    if (e.race.driversPerCrew > 1) ++tally["team race"];
                }
                messages += int(career.messages().size());
                career.messages().clear();
            }
            std::printf("after %d days: day %d month %d, %d open, %d messages; %zu cars, races judged %d\n", days,
                        st.clock.today.day, st.clock.today.month, career.openEventCount(), messages, st.garage.size(),
                        st.player.racesJudged);
            std::printf("events made:");
            for (const auto& [what, n] : tally) std::printf(" %s %d,", what.c_str(), n);
            std::printf("\n");
            if (events) printEvents(career.state());
            if (meet) problems += meetings(career, argv[1], raceIt);
            if (soakCount > 0) problems += soak(career, argv[1], soakCount, raceIt);
            if (hostIt) {
                // The player's crew hosts a circuit in its own district.
                Hosting h(career, career.nextFreeDay());
                h.meetType = 4;
                h.location = 0;
                h.carClass = 8;
                h.startRace();
                h.lapsIndex = 2;
                std::array<bool, kCrews> coming{};
                const int n = h.attendance(&coming);
                std::printf("hosting: errors %d/%d/%d, %d crews coming, cost %d, prizes %d/%d/%d\n", h.meetError(),
                            h.raceError(), h.finalError(), n, h.trackCost(), h.prizes()[0], h.prizes()[1],
                            h.prizes()[2]);
                const int money = st.player.money;
                const int slot = h.finalError() == 0 ? h.create() : -1;
                if (slot >= 0) {
                    const Event& e = st.events[size_t(slot)];
                    std::printf(
                        "  hosted at slot %d: day %d month %d (today day %d month %d), %d laps, %d crews, fee %d, "
                        "money %d -> %d\n",
                        slot, e.date.day, e.date.month, st.clock.today.day, st.clock.today.month, e.race.laps,
                        e.race.crewCount, e.fee, money, st.player.money);
                    if (!(e.date == st.clock.today)) {
                        std::printf("  the clock did not reach the hosted day\n");
                        ++problems;
                    }
                }
            }
            // The state survives a save and a read.
            const std::vector<uint8_t> saved = writeCareerSave(career.state());
            const bool same = writeCareerSave(readCareerSave(saved)) == saved && saved.size() == kCareerSaveSize;
            std::printf("save: %zu bytes, %s\n", saved.size(), same ? "reads back the same" : "DIFFERENT");
            std::printf("%d problems\n", problems);
            return problems == 0 && same ? 0 : 1;
        }

        auto file = core::GameFiles::readFile(argv[2]);
        if (!file) throw std::runtime_error(std::string("cannot read ") + argv[2]);
        const auto sections = assets::parseSaveSet(*file);
        const auto it = sections.find("CMSGlobal.sav");
        if (it == sections.end()) throw std::runtime_error("no CMSGlobal.sav section");
        const CareerState s = readCareerSave(it->second);
        const std::vector<uint8_t> again = writeCareerSave(s);
        const bool same = again == it->second;
        std::printf("CMSGlobal.sav: %zu bytes, written back %zu bytes: %s\n", it->second.size(), again.size(),
                    same ? "same" : "DIFFERENT");
        summary(s, *data);
        if (events) printEvents(s);
        const int problems = checkEvents(s, *data) + checkCars(s, *data) + (adviceIt ? adviceCheck(data, s) : 0);
        std::printf("%d problems\n", problems);
        return same && problems == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "careercheck: %s\n", e.what());
        return 1;
    }
}
