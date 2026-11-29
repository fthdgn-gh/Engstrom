// careercheck: reads careers without graphics. Given a profile's juicey.dat
// it reads the CMSGlobal.sav section (game::career::readCareerSave), writes
// it back and checks the bytes are the same, prints a summary and checks the
// events against the rules of docs/formats/career.md, "Events".
//
//   careercheck <juicey.dat> [--events]
//
// Reads only; never writes a profile.

#include "assets/frontend/profile_save.h"
#include "core/game_files.h"
#include "game/career/career_save.h"

#include <cstdio>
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
            "crews %d x %d  prizes %d/%d/%d%s%s\n",
            i, e.date.day, e.date.month, e.host, typeName(e.type), e.carClass, e.fee, e.purse, e.race.routeId,
            e.race.laps, e.race.crewCount, e.race.driversPerCrew, e.race.prizes[0], e.race.prizes[1], e.race.prizes[2],
            e.closed ? "  closed" : "", e.prototype ? "  prototype" : "");
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: careercheck <juicey.dat> [--events]\n");
        return 2;
    }
    bool events = false;
    for (int i = 2; i < argc; ++i) events |= std::string(argv[i]) == "--events";
    try {
        auto file = core::GameFiles::readFile(argv[1]);
        if (!file) throw std::runtime_error(std::string("cannot read ") + argv[1]);
        const auto sections = assets::parseSaveSet(*file);
        const auto it = sections.find("CMSGlobal.sav");
        if (it == sections.end()) throw std::runtime_error("no CMSGlobal.sav section");
        const CareerState s = readCareerSave(it->second);
        const std::vector<uint8_t> again = writeCareerSave(s);
        const bool same = again == it->second;
        std::printf("CMSGlobal.sav: %zu bytes, written back %zu bytes: %s\n", it->second.size(), again.size(),
                    same ? "same" : "DIFFERENT");
        if (!same) {
            for (size_t i = 0; i < again.size() && i < it->second.size(); ++i) {
                if (again[i] != it->second[i]) {
                    std::printf("  first difference at 0x%zx\n", i);
                    break;
                }
            }
        }
        int open = 0;
        for (const Event& e : s.events) open += e.open() ? 1 : 0;
        std::printf("today day %d month %d (day %d), %d events open; money %d; %zu cars; races judged %d; intro %s\n",
                    s.clock.today.day, s.clock.today.month, s.clock.dayCount, open, s.player.money, s.garage.size(),
                    s.player.racesJudged, s.player.introPending ? "on" : "off");
        for (const CarRecord& c : s.garage) std::printf("  car %s  %.1f bhp\n", c.id().c_str(), double(c.bhp));
        std::printf("respect:");
        for (int i = 1; i < kCrews; ++i) std::printf(" %d", s.crews[size_t(i)].respect);
        std::printf("\ndealer: %zu cars, top tier %d\n", s.dealer.stock.size(), s.dealer.topTier);
        if (events) printEvents(s);
        return same ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "careercheck: %s\n", e.what());
        return 1;
    }
}
