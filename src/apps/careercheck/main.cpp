// careercheck: careers without graphics (docs/formats/career.md).
//
//   careercheck <juiced-folder> <juicey.dat> [--events]
//       reads a profile's CMSGlobal.sav (game::career::readCareerSave),
//       writes it back and checks the bytes are the same, prints a summary
//       and checks every event against the rules ("Events").
//   careercheck <juiced-folder> --new [seed] [days] [--events]
//       starts a new career with rand() seeded `seed` (default 1), checks
//       its events, passes `days` days (default 365) opening the calendar
//       each day, and checks the events and the clock after each.
//
// Reads only; never writes a profile.

#include "assets/frontend/profile_save.h"
#include "core/game_files.h"
#include "game/career/career.h"
#include "game/career/career_save.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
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
    if (!intro && attending < 3) bad("fewer than 3 crews attending");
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
        std::array<int, 3> prizes{};
        const auto& m = host.file.prizes;
        if (q.crewCount == 2 || q.crewCount == 3) prizes = {m[0], 0, 0};
        if (q.crewCount == 4) prizes = {m[0], m[2], 0};
        if (q.crewCount == 5 || q.crewCount == 6) prizes = {m[0], m[1], m[2]};
        if (e.pinkSlip || e.crewChallenge) prizes = {0, 0, 0};
        int sum = 0;
        for (int k = 0; k < 3; ++k) {
            int p = int(float(prizes[size_t(k)]) * d.classPrizeFactors[size_t(e.carClass)]);
            p *= (e.partsPrizeOn ? 2 : 1) * (e.prototype ? 3 : 1);
            if (q.prizes[size_t(k)] != p) bad("prize");
            sum += p;
        }
        if (e.purse != sum) bad("purse");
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

void summary(const CareerState& s) {
    int open = 0;
    for (const Event& e : s.events) open += e.open() ? 1 : 0;
    std::printf("today day %d month %d (day %d), %d events open; money %d; %zu cars; races judged %d; intro %s\n",
                s.clock.today.day, s.clock.today.month, s.clock.dayCount, open, s.player.money, s.garage.size(),
                s.player.racesJudged, s.player.introPending ? "on" : "off");
    for (const CarRecord& c : s.garage)
        std::printf("  car %s  %.1f bhp  tint %d\n", c.id().c_str(), double(c.bhp), c.tintPercent);
    std::printf("respect:");
    for (int i = 1; i < kCrews; ++i) std::printf(" %d", s.crews[size_t(i)].respect);
    std::printf("\ndealer: %zu cars, top tier %d:", s.dealer.stock.size(), s.dealer.topTier);
    for (const StockCar& c : s.dealer.stock) std::printf(" %d/%d/%dbhp/%d", c.car, c.price, c.bhp, c.condition);
    std::printf("\n");
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: careercheck <juiced-folder> <juicey.dat> [--events]\n"
                     "       careercheck <juiced-folder> --new [seed] [days] [--events]\n");
        return 2;
    }
    bool events = false;
    for (int i = 3; i < argc; ++i) events |= std::string(argv[i]) == "--events";
    try {
        const auto data = loadCareerData(argv[1]);
        if (std::string(argv[2]) == "--new") {
            const uint32_t seed = argc > 3 && argv[3][0] != '-' ? uint32_t(std::strtoul(argv[3], nullptr, 10)) : 1;
            const int days = argc > 4 && argv[4][0] != '-' ? std::atoi(argv[4]) : 365;
            core::CrtRandom random(seed);
            Career career(data, random);
            career.startNew("Player");
            summary(career.state());
            if (events) printEvents(career.state());
            int problems = checkEvents(career.state(), *data);
            int messages = 0;
            for (int day = 0; day < days; ++day) {
                career.advanceDay();
                career.openCalendar();
                problems += checkEvents(career.state(), *data);
                if (career.openEventCount() < 20) {
                    std::printf("  day %d: %d events open\n", day + 1, career.openEventCount());
                    ++problems;
                }
                messages += int(career.messages().size());
                career.messages().clear();
            }
            std::printf("after %d days: day %d month %d, %d open, %d messages\n", days, career.state().clock.today.day,
                        career.state().clock.today.month, career.openEventCount(), messages);
            if (events) printEvents(career.state());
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
        summary(s);
        if (events) printEvents(s);
        const int problems = checkEvents(s, *data);
        std::printf("%d problems\n", problems);
        return same && problems == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "careercheck: %s\n", e.what());
        return 1;
    }
}
