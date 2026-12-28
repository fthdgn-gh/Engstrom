// Tests for the career (docs/formats/career.md) that need no game files:
// the game's rand(), the calendar's dates, the unlock table on a new career
// and after a race (against the bytes of the game's own saves), a save
// written and read back, and the rules (a new career, its days, events,
// dealer, crew mates, car values) on made-up data.

#include "game/career/career.h"
#include "core/crt_random.h"
#include "game/career/career_bets.h"
#include "game/career/career_cars.h"
#include "game/career/career_cheats.h"
#include "game/career/career_data.h"
#include "game/career/career_hosting.h"
#include "game/career/career_race.h"
#include "game/career/career_respect.h"
#include "game/career/career_results.h"
#include "game/career/career_save.h"
#include "game/career/career_styling.h"
#include "game/career/online_career.h"
#include "game/career/online_pink_slip.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace game::career;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::string readConfig(const std::string& name) {
    std::ifstream in(std::string(ENGSTROM_CONFIG_DIR) + "/" + name);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

template <size_t N>
bool bytesAre(const std::array<int8_t, N>& a, const std::array<int, N>& want) {
    for (size_t i = 0; i < N; ++i) {
        if (a[i] != int8_t(want[i])) return false;
    }
    return true;
}

// A career made here: 52 cars "car1".."car52" whose power grows with their
// number, eight rival crews with two circuits, a point-to-point, a Show Off
// and a sprint each, everyone attending everyone, the shipped config tables.
std::shared_ptr<CareerData> madeUpData() {
    auto data = std::make_shared<CareerData>();
    readCareerConfig(*data, readConfig("career.toml"), "career.toml");
    data->parts = std::make_shared<game::PartsData>();
    for (int i = 1; i < kCarTable; ++i) {
        CareerCar& c = data->cars[size_t(i)];
        c.id = "car" + std::to_string(i);
        c.value = 5000 + 500 * i;
        c.soldUsed = i % 2 == 0;
        c.country = i % 5;
        c.make = i % 18;
        c.tier = i % 13;
        data->carByName[c.id] = i;
    }
    data->power = [](int car, const std::array<int8_t, kSlots>&, float) { return 100.0f + 15.0f * float(car); };
    data->palette = {0xff102030, 0xff405060};
    for (int crew = 1; crew < kCrews; ++crew) {
        CrewData& c = data->crews[size_t(crew)];
        c.file.entranceFee = 1000 * crew;
        c.file.prizes = {5000 * crew, 2000 * crew, 1000 * crew};
        c.file.attends.fill(true);
        c.file.probP2P = 0.2f;
        c.file.probCruising = 0.1f;
        c.file.probSprint = 0.2f;
        c.file.probTerritory = 0.2f;
        c.circuits = {{crew * 10 + 1, 2.5f}, {crew * 10 + 2, 1.8f}};
        c.p2p = {{crew * 10 + 3, 2.9f}};
        c.cruises = {{crew * 10 + 4, 0.0f}};
        c.sprints = {{crew * 10 + 5, 1.3f}};
    }
    data->mates[1].shortName = "Vito";
    data->mates[1].joinThreshold = 650;
    data->mates[1].joinCrew = 1;
    data->mates[2].joinThreshold = 350;
    data->mates[2].joinCrew = 2;
    data->mates[3].joinThreshold = 400;
    data->mates[3].joinCrew = 3;
    assets::Paint paint;
    data->startingGarage = {{"car19", paint}, {"car7", paint}};
    return data;
}

bool eventsHold(const Career& career) {
    const CareerState& s = career.state();
    for (size_t i = 0; i < s.events.size(); ++i) {
        const Event& e = s.events[i];
        if (!e.used) continue;
        for (size_t j = i + 1; j < s.events.size(); ++j) {
            if (s.events[j].used && s.events[j].date == e.date) return false;
        }
        if (e.open() && e.date.before(s.clock.today)) return false;
        if ((e.type == int(EventType::ShowOff)) != (e.carClass == 8)) return false;
        if (e.race.cars != e.race.crewCount * e.race.driversPerCrew) return false;
    }
    return career.openEventCount() >= 20;
}

} // namespace

int main() {
    {
        // The online career's entry checks, in the original's order.
        OnlineGarage g;
        check(entryProblem(g, OnlineCareerGame{}) == 665, "online career: no cars");
        g.cars = {{3, 1, 1, 2}, {5, 1, 2, 20}, {7, 2, 7, 13}};  // class, territory, make, model
        g.crew = 2;
        OnlineCareerGame c;
        check(entryProblem(g, c) == 0, "online career: SOLO, any class, no criterion");
        c.team = 3;
        check(entryProblem(g, c) == 661, "online career: three drivers need three in the crew");
        c.team = 2;
        c.lower = 4;  // classes 0..4: one car
        check(entryProblem(g, c) == 662, "online career: too few cars in the power range");
        c.lower = 7;
        c.criteriaType = 1;
        c.criteria = 2;  // USA: one car
        check(entryProblem(g, c) == 662 && !hasCriterionCars(g, 2, 1, 2),
              "online career: the range test counts the criterion");
        c.criteria = 1;
        check(entryProblem(g, c) == 0, "online career: two Japanese cars");
        c.lower = 4;
        c.team = 1;
        c.criteriaType = 3;
        c.criteria = 13;  // the class-7 car's model, out of the range
        check(entryProblem(g, c) == 662, "online career: the model out of the range");
        c.lower = 7;
        c.criteria = 14;
        check(entryProblem(g, c) == 662 && !hasCriterionCars(g, 1, 3, 14), "online career: no such model");
        g.full = true;
        c.criteriaType = 0;
        c.pinkSlip = 1;
        check(entryProblem(g, c) == 1614, "online career: a pink slip with a full garage");

        // CREATE's steps.
        OnlineCareerGame k;
        check(!stepField(k, CareerField::Upper, 1) && k.upper == 0,
              "online career: UPPER at the strongest class stays (no click)");
        stepField(k, CareerField::Lower, 1);
        stepField(k, CareerField::Lower, 1);
        check(k.lower == 5, "online career: LOWER RIGHT is a stronger class");
        k.upper = 5;
        stepField(k, CareerField::Lower, 1);
        check(k.lower == 4 && k.upper == 4, "online career: UPPER follows LOWER down");
        stepField(k, CareerField::Team, -1);
        check(k.team == 3, "online career: TEAM RACE wraps 1 -> 3");
        stepField(k, CareerField::PinkSlip, 1);
        check(k.pinkSlip == 1 && k.team == 1, "online career: a pink slip is SOLO");
        stepField(k, CareerField::CriteriaType, -1);
        check(k.criteriaType == 3 && k.criteria == 1, "online career: TYPE wraps, CRITERIA back to 1");
        stepField(k, CareerField::Criteria, -1);
        check(k.criteria == 52, "online career: models wrap 1 -> 52");

        // SEARCH's.
        OnlineCareerSearch s;
        stepField(s, CareerField::Status, -1);
        check(s.status == 1, "online career: STATUS LEFT from Any is Racing");
        stepField(s, CareerField::CriteriaType, -1);
        check(s.criteriaType == 3 && s.criteria == 1, "online career: TYPE LEFT from Any is Model");
        stepField(s, CareerField::CriteriaType, -1);
        check(s.criteriaType == 2, "online career: TYPE LEFT leaves Model");
        stepField(s, CareerField::Criteria, -1);
        check(s.criteria == kOnlineAny, "online career: CRITERIA below 1 is Any");
        stepField(s, CareerField::CriteriaType, 1);
        stepField(s, CareerField::CriteriaType, 1);
        check(s.criteriaType == kOnlineAny && s.criteria == kOnlineAny, "online career: TYPE Any, no hidden CRITERIA");
        s.criteriaType = 2;
        s.criteria = kOnlineAny;
        g.full = false;
        check(entryProblem(g, s) == 0, "online career: a type with CRITERIA Any is no criterion");
        stepField(s, CareerField::MinPlayers, 1);
        stepField(s, CareerField::PinkSlip, 1);
        check(s.pinkSlip == 1 && s.minPlayers == 1 && s.team == 1, "online career: a pink-slip search is one on one");
        int lower = 7, upper = 0;
        fitClasses(lower, upper, 3, 5);
        check(lower == 7 && upper == 0, "online career: classes kept within the garage's");
    }
    {
        // A neon destroyed in a race: its slot empty until a full repair puts
        // it back; another race first clears the damage flag, so it stays lost.
        game::career::CarRecord car;
        car.visual[9] = 0;
        game::career::RaceDamage hit;
        hit.neonDamaged = hit.neonGone = true;
        game::career::addRaceDamage(car, hit);
        check(car.visual[9] == -1 && car.neonDamaged == 1, "a destroyed neon leaves its slot empty");
        game::career::CarRecord repaired = car;
        game::career::repairCar(repaired);
        check(repaired.visual[9] == 0 && repaired.neonDamaged == 0, "a full repair puts the neon back");
        game::career::addRaceDamage(car, game::career::RaceDamage{});
        game::career::repairCar(car);
        check(car.visual[9] == -1, "raced again first: the neon is lost");
    }
    {
        // The race-respect gap and its bonuses (docs/formats/career.md,
        // "Respect in the race"): the player's crew (0) with two cars.
        namespace rs = game::career::respect;
        using Standing = game::RaceSession::Standing;
        const std::vector<Standing> leading = {
            {0, 1, true, 90000}, {0, 3, true, 60000}, {1, 2, true, 70000}, {1, 4, true, 20000}};
        check(rs::crewPlace(leading, 0, 2) == 0 && rs::crewPlace(leading, 1, 2) == 1,
              "a crew's place is its last car's");
        std::vector<Standing> notStarted = leading;
        notStarted[3].started = false;
        check(rs::crewPlace(notStarted, 0, 2) == -1, "no place before every car crossed the start");
        const std::vector<Standing> ahead = {{0, 1, true, 95000}, {1, 2, true, 70000}, {2, 3, true, 20000}};
        check(rs::gap(ahead, 0, 2) == -250 && rs::circuitGapBonus(-250) == 40 && rs::sprintGapBonus(-250) == 240,
              "a 250 m lead: +40 in a circuit, +240 in a sprint");
        const std::vector<Standing> behind = {{0, 3, true, 10000}, {1, 1, true, 400000}, {2, 2, true, 50000}};
        check(rs::gap(behind, 2, 2) == 400 && rs::circuitGapBonus(400) == -80, "400 m behind the last rival: -80");
        const std::vector<Standing> far = {{0, 2, true, 0}, {1, 1, true, 500000}};
        check(rs::gap(far, 1, 1) == 1000 && rs::gap(ahead, 1, 2) == 0, "the gap: at most 1000, 0 in the middle");
    }
    {
        // A Poor car's damage: patterns 1 and 3 hit 8 a time (capped at
        // 20), pattern 2 24 (so every cell it touches is full).
        core::CrtRandom r1(7), r2(7), r3(7);
        const auto damaged = [](const game::career::RaceDamage& d, float& top) {
            int n = 0;
            top = 0;
            for (float v : d.cells) {
                n += v > 0.0f;
                top = std::max(top, v);
            }
            return n;
        };
        float top1 = 0, top2 = 0, top3 = 0;
        const int n1 = damaged(game::career::poorCarDamage(1, r1), top1);
        const int n2 = damaged(game::career::poorCarDamage(2, r2), top2);
        const int n3 = damaged(game::career::poorCarDamage(3, r3), top3);
        bool side = true;
        for (float v : game::career::poorCarDamage(2, r2).cells) side = side && (v == 0.0f || v == 20.0f);
        check(n1 > 0 && n2 > 0 && n3 > 0 && top1 <= 20.0f && top3 <= 20.0f && top2 == 20.0f && side,
              "a Poor car's damage: 25 hits into cells, capped at 20; one side's cells full");
        check(game::career::poorCarDamage(0, r1).cells == game::career::RaceDamage{}.cells,
              "a car that is not Poor arrives clean");
    }
    {
        // A rival crew's look on its car (docs/formats/career.md, "A rival
        // crew's look"): crew 1's values from the game's files.
        auto data = madeUpData();
        check(data->crewVinyls == std::array<int, kCrews>{2, 2, 8, 7, 1, 4, 3, 5, 6}, "the crews' vinyls");
        data->neonColours = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffff00ff, 0xffffff00, 0xffff8000};
        data->wheelColours.assign(22, 0xff000000);
        data->wheelColours[18] = 0xffffc000;
        assets::CrewFile& f = data->crews[1].file;
        f.base = {191, 150, 13};
        f.metallicShine = 0.5f;
        f.neon = 4;
        f.wheels = 43;
        f.wheelColour = 18;
        CarRecord car;
        game::career::applyCrewLook(car, 1, *data);
        check(car.base == 0x80bf960d && car.metallicShine == 0.5f && car.parts[4] == 43 && car.visual[9] == 1 &&
                  car.neonColour == 0xffffff00 && car.rimColoured == 1 && car.rimColour == 0xffffc000 &&
                  car.decalColour == 0,
              "crew 1's look: paint, rim, neon, rim colour, no decal colour");
        f.neon = 9;
        CarRecord other;
        game::career::applyCrewLook(other, 1, *data);
        check(other.neonColour == 0xffff0000, "a neon past the list: the first");
        CarRecord own;
        game::career::applyCrewLook(own, 0, *data);
        check(own.base == CarRecord{}.base && own.visual[9] == -1, "the player's crew: its cars as they are");
    }
    {
        // Styling's prices and the body kits' unlock.
        using namespace game::career;
        check(bodyKitPrice(kNoPart, 0) == 500 && bodyKitPrice(0, 2) == 500 && bodyKitPrice(2, 2) == 0 &&
                  bodyKitPrice(1, 0) == 2500 && bodyKitPrice(5, 0) == 4500,
              "styling: body kit prices");
        check(bodyKitUnlocked(0, -1) && !bodyKitUnlocked(1, -1) && bodyKitUnlocked(5, 4) && !bodyKitUnlocked(6, 4),
              "styling: entry j unlocked iff j <= unlock + 1");
        check(decalPrice(kNoPart) == 0 && decalPrice(0) == 12000 && decalPrice(14) == 1000 && decalPrice(15) == 5000 &&
                  decalPrice(22) == 5000 && decalPrice(23) == 9000 && decalPrice(30) == 9000,
              "styling: vinyl prices");
    }
    {
        // The C runtime's rand() from its default seed.
        core::CrtRandom r;
        const int a = r.next(), b = r.next(), c = r.next();
        check(a == 41 && b == 18467 && c == 6334, "rand() from seed 1 gives 41, 18467, 6334");
        core::CrtRandom u(0x12345);
        bool inRange = true;
        for (int i = 0; i < 10000; ++i) {
            const float f = u.unit();
            inRange &= f >= 0.0f && f <= 1.0f;
        }
        check(inRange, "rand()/32767 stays in [0, 1]");
    }
    {
        check(daysInMonth(0) == 31 && daysInMonth(1) == 28 && daysInMonth(13) == 28 && daysInMonth(11) == 31,
              "month lengths, no leap years, month counter mod 12");
        const Date d = addDays({30, 0}, 1);
        check(d.day == 0 && d.month == 1, "31 January + 1 = 1 February");
        const Date y = addDays({0, 0}, 365);
        check(y.day == 0 && y.month == 12, "a year later: day 0 of month counter 12");
        check(Date{5, 1}.before(Date{0, 2}) && !Date{0, 2}.before(Date{5, 1}), "date order by month, then day");
    }
    {
        CareerData data;
        readCareerConfig(data, readConfig("career.toml"), "career.toml");
        check(data.unlocks.size() == 38, "38 unlock table entries");
        check(data.dealerTiers.size() == 52 && data.dealerTiers["crx"] == 0 && data.dealerTiers["trans"] == 12,
              "52 dealer tiers");
        check(data.classOf(800.0f) == 0 && data.classOf(799.9f) == 1 && data.classOf(363.1f) == 5 &&
                  data.classOf(199.0f) == 7,
              "power classes truncate the power");
        check(data.makes.size() == 18 && data.countries.size() == 5, "makes and countries");

        // A new career gives each car nine unlocks: the game's bytes in a new
        // profile (every car alike).
        PlayerState p;
        for (auto& car : p.partUnlocks) car.fill(-1);
        for (auto& car : p.visualUnlocks) car.fill(-1);
        std::fill(p.paintUnlock.begin(), p.paintUnlock.end(), int8_t(-1));
        giveUnlocks(p, 4, 9, data);
        check(bytesAre(p.partUnlocks[4], {0, 0, -1, -1, 0, 0, 0, -1, 0, -1}), "new career: part unlocks");
        check(bytesAre(p.visualUnlocks[4], {-1, -1, -1, 4, -1, -1, -1, -1, -1, 0}), "new career: visual unlocks");
        check(p.paintUnlock[4] == 1 && p.unlockPlace[4] == 10, "new career: paint 1, place 10");
        // Four more after a race: the bytes of a played profile's car.
        giveUnlocks(p, 4, 4, data);
        check(bytesAre(p.partUnlocks[4], {0, 0, 0, 0, 0, 0, 0, -1, 0, -1}), "after a race: part unlocks");
        check(bytesAre(p.visualUnlocks[4], {0, 0, 0, 4, 0, -1, -1, -1, -1, 0}), "after a race: visual unlocks");
        check(p.unlockPlace[4] == 14, "after a race: place 14");
        check(!giveUnlocks(p, 4, 100, data) && p.unlockPlace[4] == 38, "the table runs out");
    }
    {
        // A car won on a pink slip: its fitted parts and looks unlocked.
        CareerData data;
        auto parts = std::make_shared<game::PartsData>();
        using PC = assets::PartCategory;
        const auto atLevel = [](int level) {
            assets::PerformancePart p;
            p.level = level;
            return p;
        };
        for (int level : {0, 1, 2}) parts->catalogue.parts[size_t(PC::Exhaust)].push_back(atLevel(level));
        parts->catalogue.parts[size_t(PC::Brake)].push_back(atLevel(1));
        data.parts = parts;
        PlayerState p;
        for (auto& car : p.partUnlocks) car.fill(-1);
        for (auto& car : p.visualUnlocks) car.fill(-1);
        p.partUnlocks[0][size_t(PC::Turbo)] = 2;
        CarRecord won;  // (an unknown car: the table's first)
        won.parts[size_t(PC::Exhaust)] = 2;
        won.parts[size_t(PC::Brake)] = 7;  // past the list: its first part
        won.visual[0] = 1;
        won.visual[3] = 2;
        unlockFitted(p, won, data);
        check(p.partUnlocks[0][size_t(PC::Exhaust)] == 2 && p.partUnlocks[0][size_t(PC::Brake)] == 1 &&
                  p.partUnlocks[0][size_t(PC::Turbo)] == 2 && p.partUnlocks[0][size_t(PC::Nitro)] == -1,
              "pink slip: each fitted part's level unlocked, others kept");
        check(p.visualUnlocks[0][0] == 1 && p.visualUnlocks[0][3] == 100 && p.visualUnlocks[0][1] == -1,
              "pink slip: fitted looks unlocked (slot 3: all)");
    }
    {
        // A save written and read back.
        CareerState s;
        s.clock.today = {12, 3};
        s.player.money = 123456;
        CarRecord car;
        car.hasDamageGrid = true;
        car.damage[7] = 200;
        car.bhp = 363.1f;
        s.garage.push_back(car);
        car.hasDamageGrid = false;
        s.garage.push_back(car);
        s.events[3].used = 1;
        s.events[3].date = {4, 5};
        s.events[3].race.prizes = {1, 2, 3};
        StockCar stock;
        stock.car = 4;
        stock.price = 2535;
        s.dealer.stock.push_back(stock);
        const std::vector<uint8_t> bytes = writeCareerSave(s);
        check(bytes.size() == kCareerSaveSize - 256, "one car without its damage grid is 256 bytes shorter");
        const CareerState back = readCareerSave(bytes);
        check(back.player.money == 123456 && back.clock.today == (Date{12, 3}), "money and date read back");
        check(back.garage.size() == 2 && back.garage[0].damage[7] == 200 && !back.garage[1].hasDamageGrid,
              "garage read back");
        check(back.events[3].used && back.events[3].date == (Date{4, 5}) && back.events[3].race.prizes[2] == 3,
              "event read back");
        check(back.dealer.stock.size() == 1 && back.dealer.stock[0].price == 2535, "dealer read back");
        check(writeCareerSave(back) == bytes, "written again, the same bytes");
        bool short_ = false;
        try {
            readCareerSave(std::vector<uint8_t>(bytes.begin(), bytes.begin() + 1000));
        } catch (const std::exception&) {
            short_ = true;
        }
        check(short_, "a short section is refused");
    }
    {
        // The rules on made-up data.
        const auto data = madeUpData();
        core::CrtRandom random(7);
        Career career(data, random);
        career.startNew("Tester");
        const CareerState& s = career.state();
        check(s.player.money == 40000 && s.player.mateCount == 1 && s.player.introPending == 1, "a new career");
        check(s.garage.size() == 2 && std::string(s.crews[0].names[0].data()) == "Tester",
              "the starting garage and the player in their crew");
        check(s.crews[1].respect == 400 && s.crews[1].rights[0] && s.crews[1].rights[1] && !s.crews[1].rights[2],
              "Urban Maulerz at 400 with ATTEND and RACE");
        const Event* intro = career.eventOn({0, 0});
        check(intro && intro->host == 1 && intro->race.routeId == 11 && intro->race.laps == 2 &&
                  intro->race.prizes[0] == 5000,
              "the intro event");
        check(eventsHold(career), "a new career's events hold");
        {
            // Side bets: the intro's base is 2000; a crew's offers are
            // (0.4 + 0.2 j) x its stake, down to 100.
            SideBet bet;
            bet.buildOffers(career, 1);
            check(bet.base == 2000.0f && bet.offers.size() == 7 && bet.offers[0].amount == 800 &&
                      bet.offers[3].amount == 2000 && bet.offers[6].amount == 3200 && bet.offers[3].chance == 1.0f,
                  "the intro's side-bet offers");
        }
        check(!s.dealer.stock.empty() && s.dealer.stock.front().bhp >= s.dealer.stock.back().bhp,
              "the dealer's stock, by power");
        bool stockTier0 = true;
        for (const StockCar& c : s.dealer.stock) stockTier0 &= data->cars[size_t(c.car)].tier == 0;
        check(stockTier0, "a new career's dealer offers tier 0 only");
        bool hold = true;
        for (int day = 0; day < 120; ++day) {
            career.advanceDay();
            career.openCalendar();
            hold &= eventsHold(career);
        }
        check(hold, "120 days on, the events hold every day");
        check(s.clock.dayCount == 120 && s.clock.today == addDays({0, 0}, 120), "the clock");

        // A mate's offer: Vito once Urban Maulerz' respect passes 650.
        career.messages().clear();
        career.state().crews[1].respect = 651;
        career.advanceDay();
        bool offer = false;
        for (const CareerMessage& m : career.messages())
            offer |= m.kind == CareerMessage::Kind::JoinOffer && m.mate == 1;
        check(offer, "a crew mate offers to join");
        check(career.addMate(1) && s.player.mateCount == 2 && std::string(s.crews[0].names[1].data()) == "Vito",
              "the mate joins");

        CarRecord car = newCarRecord(*data, 4);
        const int stock = carValue(car, *data);
        car.visual[3] = 2;  // a custom spoiler: + 500 x 5
        check(stock == 7000 && carValue(car, *data) == 9500, "car value with a visual part");
        check(sellValue(car, *data, 1000.0f) == int(9500 * 0.7f - 3000.0f) && sellValue(car, *data, 5000.0f) == 1900,
              "sell value, at least a fifth of the value");

        // The workshop's list: by power, then the damaged first.
        std::vector<CarRecord> garage(3, newCarRecord(*data, 4));
        garage[0].bhp = 150.4f;
        garage[1].bhp = 300.0f;
        garage[2].bhp = 120.0f;
        garage[2].damage[7] = 40;
        const std::vector<GarageRow> rows = garageRows(garage, *data);
        check(rows.size() == 3 && rows[0].index == 2 && rows[0].damaged && rows[1].index == 1 && rows[2].index == 0 &&
                  rows[2].bhp == 150 && !rows[1].damaged,
              "the workshop's list: damaged first, then by power");
        check(rows[0].sellValue < rows[2].sellValue, "a damaged car sells for less");

        // A race's damage kept: x 12.75 truncated, capped at 20 a cell; the
        // repair clears all but a blown turbo.
        CarRecord raced = newCarRecord(*data, 4);
        RaceDamage hits;
        hits.cells[3] = 4.0f;
        hits.cells[9] = 30.0f;
        hits.steering = hits.turbo = true;
        addRaceDamage(raced, hits);
        check(raced.damage[3] == 51 && raced.damage[9] == 255 && raced.damage[0] == 0 && raced.steeringDamaged == 1 &&
                  raced.turboBlown == 1 && bodyDamage(raced) > 0.0f,
              "a race's damage kept with the car");
        hits = {};
        hits.cells[3] = 18.0f;
        addRaceDamage(raced, hits);
        check(raced.damage[3] == 255, "the next race's added, up to the cap");
        repairCar(raced);
        check(bodyDamage(raced) == 0.0f && raced.steeringDamaged == 0 && raced.turboBlown == 1,
              "the repair leaves a blown turbo");

        // Hosting's settings: their bounds; the prize tier's quirk.
        {
            Hosting h(career, s.clock.today);
            using HS = Hosting::Setting;
            h.change(HS::MeetType, -1);
            h.change(HS::CarClass, 1);
            h.change(HS::CarClass, -5);
            h.change(HS::Location, 9);
            h.change(HS::Criteria, 1);  // no criterion: nothing
            check(h.meetType == 3 && h.carClass == 7 && h.location == 8 && h.country == 1,
                  "hosting: the meet settings' bounds");
            h.startRace();
            h.change(HS::RaceType, 1);  // not a sprint meet: fixed
            h.change(HS::Route, 1);     // one point-to-point route
            check(h.raceType == 3 && h.route == 0 && h.prizeTier == 8, "hosting: the race settings' bounds");
            h.change(HS::Prize, 1);
            check(h.prizeTier == 9 && h.prizes()[0] == data->hostLaps[0], "hosting: the prize tier past the table");
            h.prizeTier = 5;
            h.change(HS::Prize, 1);
            h.change(HS::Prize, 1);
            check(h.prizeTier == 6, "hosting: the prize tier stops at 6 from below");
            Hosting plain(career, s.clock.today);
            plain.change(HS::MeetType, 1), plain.change(HS::MeetType, 1), plain.change(HS::MeetType, 1);
            plain.startRace();
            plain.change(HS::Rule, 1);
            check(plain.meetType == 5 && plain.rules().size() == 1 && plain.rule == Hosting::Rule::Standard,
                  "hosting: no pink slips without a mod");
        }

        const std::vector<uint8_t> bytes = writeCareerSave(s);
        check(bytes.size() == kCareerSaveSize && writeCareerSave(readCareerSave(bytes)) == bytes,
              "the career saved and read back");
    }
    {
        // The cheats (docs/formats/front-end.md, "Extras"): ALL. on a new career.
        const auto data = madeUpData();
        core::CrtRandom random(7);
        Career career(data, random);
        career.startNew("Tester");
        const int judged = career.state().player.racesJudged;
        game::career::cheatAll(career, "Tester");
        const CareerState& s = career.state();
        check(s.player.money == 10000000, "DOSH: 10,000,000");
        bool respected = true;
        for (int c = 1; c < kCrews; ++c) {
            const CrewState& crew = s.crews[size_t(c)];
            respected = respected && crew.respect == 2000 && crew.rights[0] && crew.rights[1] && crew.rights[2] &&
                        crew.rights[3];
        }
        check(respected, "RESP: every rival at 2000 with every right");
        check(s.player.racesJudged == judged + 16 + kCarTable, "RESP and CARS count races placed (16 + 53)");
        check(s.garage.size() == 2 + 52, "CARS: a car of each model 1..52 added");
        check(s.player.partUnlocks[5][3] == 3 && s.player.visualUnlocks[5][3] == 10 && s.player.paintUnlock[5] == 10,
              "CARS: parts at Prototype, styling and paint at 10");
        check(s.player.mateCount == kMates, "CREW: every mate joined");
        check(s.player.rivalSkill == 0.0f, "ALL.: the rivals' skill offset at 0");
    }
    {
        // Engstrom's SHOP: the money and every car's unlocks, every model in
        // the showroom; no cars given, no pink-slip counters touched.
        const auto data = madeUpData();
        core::CrtRandom random(7);
        Career career(data, random);
        career.startNew("Tester");
        const size_t garage = career.state().garage.size();
        const int counter = career.state().crews[3].pinkSlipCounter;
        game::career::cheatShowroom(career);
        const CareerState& s = career.state();
        check(s.player.money == 10000000, "SHOP: 10,000,000");
        check(s.garage.size() == garage, "SHOP: no cars given");
        check(s.player.partUnlocks[40][2] == 3 && s.player.visualUnlocks[40][6] == 10 && s.player.paintUnlock[40] == 10,
              "SHOP: every car's upgrades unlocked");
        check(s.crews[3].pinkSlipCounter == counter, "SHOP: no pink-slip counters raised");
        bool topTier = false;
        for (const auto& stock : s.dealer.stock) topTier = topTier || data->cars[size_t(stock.car)].tier == 12;
        check(topTier, "SHOP: the top tier's models in the showroom");
    }
    {
        // An online pink slip: the staked car saved away, back last; a
        // win, a loss, a draw.
        const auto data = madeUpData();
        core::CrtRandom random(7);
        Career career(data, random);
        career.startNew("Tester");
        CareerState& s = career.state();
        const int raced = recordCar(s.garage[0], *data);
        CarRecord opponent = newCarRecord(*data, 30);
        opponent.damage.fill(9);
        size_t savedCars = 99;
        OnlineStake stake = stakeOnlineCar(career, 0, opponent, [&] { savedCars = s.garage.size(); });
        check(stake.on && savedCars == 1 && s.garage.size() == 2 && recordCar(s.garage.back(), *data) == raced,
              "online pink slip: saved without the raced car, which comes back last");
        OnlineStake won = stake;
        settleOnlineStake(career, won, StakeResult::Won);
        check(
            !won.on && s.garage.size() == 3 && recordCar(s.garage.back(), *data) == 30 && !needsRepair(s.garage.back()),
            "online pink slip: a win adds the opponent's car, fit to race");
        s.garage.pop_back();
        OnlineStake lost = stake;
        settleOnlineStake(career, lost, StakeResult::Lost);
        check(s.garage.size() == 1 && recordCar(s.garage.back(), *data) != raced,
              "online pink slip: a loss takes the raced car");
        OnlineStake draw = stake;
        settleOnlineStake(career, draw, StakeResult::Draw);
        check(!draw.on && s.garage.size() == 1, "online pink slip: a draw changes nothing");
    }
    {
        // Who wins a pink slip.
        using R = StakeResult;
        const auto lobby = [](int own, int other, bool hosting) {
            StakeFacts f;
            f.inLobby = true;
            f.players = 2;
            f.ownPoints = own;
            f.otherPoints = other;
            f.hosting = hosting;
            return stakeResult(f);
        };
        check(lobby(10, 6, false) == R::Won && lobby(6, 10, true) == R::Lost && lobby(0, 0, true) == R::Draw,
              "online pink slip: the lobby points decide, equal ones draw");
        StakeFacts alone;
        alone.inLobby = true;
        alone.players = 1;
        alone.opponentLeftUnfinished = true;
        StakeFacts aloneHost = alone;
        aloneHost.hosting = true;
        StakeFacts aloneBeaten = aloneHost;
        aloneBeaten.opponentLeftUnfinished = false;
        check(stakeResult(aloneHost) == R::Won && stakeResult(alone) == R::Lost && stakeResult(aloneBeaten) == R::Lost,
              "online pink slip: the opponent gone, the host wins unless beaten, a client loses");
        StakeFacts left;
        StakeFacts first = left;
        first.finishedFirst = true;
        StakeFacts hostGone = left;
        hostGone.hostLeft = true;
        StakeFacts quitOnHost = left;
        quitOnHost.hosting = true;
        quitOnHost.opponentQuit = true;
        StakeFacts quitOnClient = left;
        quitOnClient.opponentQuit = true;
        check(stakeResult(left) == R::Lost && stakeResult(first) == R::Won && stakeResult(hostGone) == R::Won &&
                  stakeResult(quitOnHost) == R::Won && stakeResult(quitOnClient) == R::Lost,
              "online pink slip: the race left: first home, the host gone or quit on, else lost");
    }
    {
        // Eliminations (docs/port/elimination.md): none without a mod; with
        // one, some of the rival crews' races of one driver a crew.
        auto data = madeUpData();
        core::CrtRandom random(11);
        Career career(data, random);
        career.startNew("Player");
        int events = 0, none = 0, some = 0, every = 0, wrong = 0;
        for (int day = 0; day < 200; ++day) {
            career.advanceDay();
            career.openCalendar();
            career.state().player.introPending = 0;
            const Event* e = career.eventOn(career.state().clock.today);
            if (!e) continue;
            ++events;
            data->eliminations = 0;
            none += isElimination(career, *e);
            data->eliminations = 3;
            some += isElimination(career, *e);
            data->eliminations = 1;
            if (!isElimination(career, *e)) continue;
            ++every;
            const bool raced = e->type == int(EventType::Circuit) || e->type == int(EventType::PointToPoint);
            wrong += !raced || e->host == 0 || e->pinkSlip || e->hostChallenge || e->race.driversPerCrew > 1;
        }
        std::printf("  %d events: %d can be eliminations, %d at one in three\n", events, every, some);
        check(none == 0 && some > 0 && some < every && every < events && wrong == 0,
              "eliminations: some of the career's races, by the mod's share");

        // The places: the winner, then the cars that went out, last first.
        for (int day = 0; day < 200; ++day) {
            const Event* e = career.eventOn(career.state().clock.today);
            if (e && isElimination(career, *e)) break;
            career.advanceDay();
            career.openCalendar();
        }
        int slot = -1;
        for (size_t i = 0; i < career.state().events.size(); ++i) {
            const Event& e = career.state().events[i];
            if (e.open() && e.date == career.state().clock.today && isElimination(career, e)) slot = int(i);
        }
        check(slot >= 0, "eliminations: one on the calendar");
        if (slot >= 0) {
            Meeting meeting(career, slot);
            meeting.watch();
            meeting.buildGrid();
            const size_t cars = meeting.grid().size();
            RaceOutcome outcome;
            for (size_t i = 0; i < cars; ++i) {
                DriverFinish f;
                f.finished = true;
                f.time = i == 0 ? 100.0f : 100.0f - 15.0f * float(i - 1);
                f.out = i > 0;
                outcome.drivers.push_back(f);
            }
            const RaceResult result(career, meeting, outcome);
            bool inOrder = cars > 1 && result.places().size() == cars;
            for (size_t i = 0; inOrder && i < cars; ++i)
                inOrder = result.places()[i].crew == meeting.grid()[i].crew && result.places()[i].out == (i > 0);
            check(inOrder, "eliminations: the first car out comes last");
        }
    }
    {
        // Eliminations hosted, where a mod offers them.
        auto data = madeUpData();
        data->hostEliminations = true;
        core::CrtRandom random(5);
        Career career(data, random);
        career.startNew("Player");
        CareerState& s = career.state();
        s.player.introPending = 0;
        for (Event& e : s.events) e = Event{};
        s.player.money = 100000;
        for (int c = 1; c < kCrews; ++c) s.crews[size_t(c)].rights.fill(1);
        using HS = Hosting::Setting;
        Hosting h(career, career.nextFreeDay());
        h.meetType = 5;
        h.startRace();
        h.change(HS::Rule, 1);
        check(h.rule == Hosting::Rule::Standard, "hosted elimination: not for a sprint");
        h.meetType = 4;
        h.startRace();
        data->options.hostPinkSlips = true;
        h.change(HS::Rule, 5);
        const bool pink = h.pinkSlip();
        h.change(HS::Rule, -1);
        check(pink && h.elimination(), "hosted elimination: between standard and a pink slip");
        h.change(HS::Drivers, 1);
        h.change(HS::Laps, 1);
        const int coming = h.attendance();
        check(h.drivers == 1 && h.laps() == std::clamp(coming, 1, 5), "hosted elimination: the laps by the cars");
        const int slot = h.meetError() == 0 && h.finalError() == 0 ? h.create() : -1;
        check(slot >= 0 && isElimination(career, s.events[size_t(slot)]), "hosted elimination: made");
        const CareerState back = readCareerSave(writeCareerSave(s));
        if (slot >= 0) {
            Event e = back.events[size_t(slot)];
            check(isElimination(career, e), "hosted elimination: still one from the save");
            e.prizePart = 0;
            const bool plain = !isElimination(career, e);
            data->hostEliminations = false;
            check(plain && !isElimination(career, s.events[size_t(slot)]),
                  "hosted elimination: only so marked, with the mod");
        }
    }
    {
        // Championships (docs/port/championship.md): none without a mod; with
        // one, some of the crews' races, never also an elimination.
        auto data = madeUpData();
        core::CrtRandom random(11);
        Career career(data, random);
        career.startNew("Player");
        int none = 0, some = 0, every = 0, both = 0;
        for (int day = 0; day < 200; ++day) {
            career.advanceDay();
            career.openCalendar();
            career.state().player.introPending = 0;
            const Event* e = career.eventOn(career.state().clock.today);
            if (!e) continue;
            data->eliminations = data->championships.career = 0;
            none += isChampionship(career, *e);
            data->championships.career = 1;
            every += isChampionship(career, *e);
            data->championships.career = 3;
            some += isChampionship(career, *e);
            data->eliminations = data->championships.career = 2;
            both += isChampionship(career, *e) && isElimination(career, *e);
        }
        std::printf("  %d can be championships, %d at one in three\n", every, some);
        check(none == 0 && some > 0 && some < every && both == 0, "championships: some of the career's races");

        // Hosted, where a mod offers them.
        CareerState& s = career.state();
        for (Event& e : s.events) e = Event{};
        s.player.money = 100000;
        for (int c = 1; c < kCrews; ++c) s.crews[size_t(c)].rights.fill(1);
        data->championships.hosting = true;
        data->crews[0].circuits = {{1, 2.5f}, {2, 1.8f}};  // the player's own turf
        data->crews[0].p2p = {{3, 2.9f}};
        using HS = Hosting::Setting;
        Hosting h(career, career.nextFreeDay());
        h.meetType = 5;
        h.startRace();
        h.change(HS::Rule, 1);
        const bool sprint = h.championship();
        h.meetType = 4;
        h.startRace();
        h.change(HS::Rule, 1);
        h.change(HS::Laps, 1);
        const int cost = h.trackCost(), first = h.shownPrizes()[0];
        h.change(HS::Drivers, 1);
        const int laps = h.laps();
        check(h.races == 4 && h.trackCost() * 3 == cost * 4 && h.shownPrizes()[0] * 3 == first * 4 &&
                  h.shownPrizes()[0] == 6 * h.prizes()[0],
              "hosted championship: its races set the track's cost and the prizes");
        check(!sprint && h.championship() && h.drivers == 1, "hosted championship: a circuit, one driver a crew");
        // Its later races: drawn in the meet's district until changed, then anywhere.
        std::vector<std::string> names;
        for (int i = 0; i < 100; ++i) names.push_back("made_up_R" + std::to_string(i));
        h.proposeStops(names);
        check(h.stops.size() == 3 && h.stops[2].location == h.location && h.trackCost() * 3 == cost * 4,
              "hosted championship: its later routes drawn");
        using SS = Hosting::StopSetting;
        for (size_t i = 0; i < 2; ++i) h.changeStop(i, SS::Route, -9);  // (a drawn one may be a point-to-point)
        check(h.stopLaps(0) == h.laps() && h.stopLaps(0) == laps, "hosted championship: laps as the race before");
        h.changeStop(1, SS::Laps, 1);
        h.changeStop(2, SS::Location, 1);
        h.changeStop(2, SS::Route, 1);
        const Hosting::Stop third = h.stops[2];
        h.change(HS::Route, 1);
        h.proposeStops(names);
        check(third.location != h.location && h.stops[2].location == third.location && h.stops[2].route == third.route,
              "hosted championship: a route of the player's choice, in another district");
        CrewState& turf = s.crews[size_t(third.location)];
        turf.respect = 1000;
        turf.rights[3] = 0;
        const bool noRight = h.stopError(2) == 1 && h.finalError() != 0 && h.meetError() == 0 && h.stopError(0) == 0;
        turf.rights[3] = 1;
        turf.respect = 999;
        const bool noRespect = h.stopError(2) == 1;
        turf.respect = 1000;
        check(noRight && noRespect && h.stopError(2) == 0, "hosted championship: the HOST right for each race's turf");
        std::vector<int> chosen;
        for (size_t i = 0; i < h.stops.size(); ++i) chosen.push_back(h.stopRoute(i) ? h.stopRoute(i)->id : 0);
        const int slot = h.meetError() == 0 && h.finalError() == 0 ? h.create() : -1;
        check(slot >= 0 && isChampionship(career, s.events[size_t(slot)]) &&
                  !isElimination(career, s.events[size_t(slot)]) && s.events[size_t(slot)].race.laps == laps,
              "hosted championship: made");
        if (slot >= 0) {
            const CareerState back = readCareerSave(writeCareerSave(s));
            check(championshipRaces(career, back.events[size_t(slot)]) == 4,
                  "hosted championship: still one from the save");
            const std::vector<int> ids = championshipRouteIds(career, back.events[size_t(slot)], names);
            check(ids.size() == 4 && std::vector<int>(ids.begin() + 1, ids.end()) == chosen,
                  "hosted championship: its routes from the save");
            // Its laps: the first race's, then as changed from the third on.
            game::Championship cup = careerChampionship(career, back.events[size_t(slot)], names);
            std::vector<int> run, wanted = {laps};
            for (size_t i = 0; i < h.stops.size(); ++i) wanted.push_back(h.stopLaps(i));
            for (; !cup.over(); cup.add({0})) {
                game::RaceSpec spec;
                cup.set(spec);
                run.push_back(spec.laps);
            }
            check(run == wanted && wanted[2] == data->hostLaps[size_t(h.lapsIndex + 1)] && wanted[2] != laps,
                  "hosted championship: each race's laps from the save");
            // Its bets: each race its own, whatever the places at the end.
            Meeting meeting(career, slot);
            meeting.enter();
            meeting.chooseCars({0});
            meeting.buildGrid();
            meeting.sideBet().begin(career, 1, SideBet::By::Player);
            meeting.sideBet().agreed = true;
            meeting.sideBet().stake = 1000;
            const int money = s.player.money;
            settleRaceBets(career, meeting, {0, 1});
            const bool won = meeting.sideBet().won;
            meeting.clearBets();
            const bool kept = meeting.sideBet().agreed;
            BetAftermath(career, meeting).close();
            check(won && kept && s.player.money == money + 2000 && !meeting.sideBet().agreed,
                  "championship: a side bet decided and paid after its race");
            meeting.sideBet().begin(career, 1, SideBet::By::Player);
            meeting.sideBet().agreed = true;
            RaceOutcome outcome;
            for (size_t i = 0; i < meeting.grid().size(); ++i) {
                DriverFinish f;
                f.finished = true;
                f.time = meeting.grid()[i].crew == 0 ? 1.0f : 2.0f + float(i);
                outcome.drivers.push_back(f);
            }
            outcome.raceOrder = {1, 0};
            const RaceResult result(career, meeting, outcome);
            check(result.playerPlace() == 0 && !result.sideBetWon(),
                  "championship: the last race decides its bet, the points the places");
            data->championships.hosting = false;
            check(!isChampionship(career, s.events[size_t(slot)]), "hosted championship: only with the mod");
        }
    }
    {
        // A hosted championship's routes in an event's unused bits.
        Event e;
        e.prizePart = kHostedChampionship + 6;
        const bool none = hostedLaps(e, 1) == -1 && hostedLaps(e, 4) == -1;
        setHostedRoutes(e, {1, 108, 0, 127, 64});
        setHostedLaps(e, {0, 10, -1, 9});
        check(
            none && hostedLaps(e, 1) == 0 && hostedLaps(e, 2) == 10 && hostedLaps(e, 3) == -1 && hostedLaps(e, 4) == 9,
            "hosted championship: four races' laps kept beside the routes");
        check(hostedRoute(e, 1) == 1 && hostedRoute(e, 2) == 108 && hostedRoute(e, 3) == 0 &&
                  hostedRoute(e, 4) == 127 && hostedRoute(e, 5) == 64 &&
                  (e.prizePart & 0xff) == kHostedChampionship + 6,
              "hosted championship: five routes kept beside its number of races");
    }
    {
        // Pink slips hosted, where a mod offers them.
        auto data = madeUpData();
        addCareerOptions(data->options, "host-pink-slips = true", "a");
        core::CrtRandom random(5);
        Career career(data, random);
        career.startNew("Player");
        CareerState& s = career.state();
        s.player.introPending = 0;
        for (Event& e : s.events) e = Event{};
        s.player.money = 100000;
        using HS = Hosting::Setting;
        Hosting h(career, career.nextFreeDay());
        const int best = career.crewCars(0)[0].carClass;
        h.carClass = best;
        h.change(HS::MeetType, 1);
        h.startRace();
        h.change(HS::Rule, 1);
        check(h.pinkSlip() && h.raceType == 4 && h.location == 0 && h.attendance() == 1,
              "hosted pink slip: a circuit on the player's own turf");
        for (int c = 1; c < kCrews; ++c) s.crews[size_t(c)].rights = {1, 1, 0, 0};
        h.rival = 1;
        h.change(HS::Drivers, 1);
        check(h.rival == 2 && h.drivers == 1 && h.meetError() == 0 && h.raceError() == 9,
              "hosted pink slip: the crew chosen, by its right");
        s.crews[2].rights.fill(0);
        data->options.pinkSlipsAnyCrew = true;
        Event pink;
        pink.pinkSlip = 1;
        pink.host = 2;
        pink.type = int(EventType::Circuit);
        pink.carClass = best;
        pink.race.driversPerCrew = 1;
        const bool any = h.raceError() == 0 && career.entry(pink).reason == 6;
        data->options.pinkSlipsAnyCrew = false;
        check(any && h.raceError() == 9 && !career.entry(pink).allowed,
              "hosted pink slip: any crew, only by the option");
        s.crews[2].rights = {1, 1, 1, 0};
        s.crews[2].pinkSlips = 3;
        const bool raced = h.raceError() == 6;
        s.crews[2].pinkSlips = 0;
        h.location = 2;
        const bool noHost = h.meetError() == 1;
        h.location = 0;
        h.carClass = 0;
        const bool noCar = h.raceError() == 8;
        h.carClass = best;
        check(raced && noHost && noCar && h.meetError() == 0 && h.raceError() == 0, "hosted pink slip: what stops it");
        // For a make the player's own car is not of.
        h.criteriaType = 2;
        int wanted = 0;
        for (const CrewCar& c : career.crewCars(1)) {
            const int make = data->cars[size_t(c.car)].make;
            bool mine = false;
            for (const CrewCar& g : career.crewCars(0)) mine |= data->cars[size_t(g.car)].make == make;
            if (c.carClass == best && make > 0 && !mine) wanted = make;
        }
        check(wanted > 0, "hosted pink slip: a make to race for");
        h.make = wanted;
        h.lapsIndex = 1;
        const int laps = h.laps();
        const int cost = h.trackCost(), money = s.player.money;
        const int slot = h.meetError() == 0 && h.finalError() == 0 ? h.create() : -1;
        check(slot >= 0, "hosted pink slip: made");
        if (slot >= 0) {
            const Event& e = s.events[size_t(slot)];
            check(e.pinkSlip && e.host == 2 && e.location == 0 && e.fee == 0 && e.race.cars == 2 && e.race.crews[0] &&
                      e.race.crews[2] && e.race.prizes[0] == 0 && e.race.laps == laps && e.date == s.clock.today &&
                      s.player.money == money - cost,
                  "hosted pink slip: the crew's event, today, for the track's cost");
            Meeting meeting(career, slot);
            const bool enters = meeting.canEnter() && !meeting.enter() && !meeting.eligibleCars().empty();
            check(enters, "hosted pink slip: entered in a car of another make");
            if (enters) {
                meeting.chooseCars({meeting.eligibleCars().front()});
                meeting.buildGrid();
                bool right = meeting.grid().size() == 2;
                for (const auto& g : meeting.grid())
                    right = right && (g.crew == 0 || (g.crew == 2 && data->cars[size_t(g.carTable)].make == wanted));
                check(right, "hosted pink slip: the leader brings the make asked for");
            }
        }
    }
    {
        // A mod's career options: the game's amounts without one, the
        // factors where money and respect are quoted.
        const CareerOptions own;
        check(own.price(12345) == 12345 && own.prize(7001) == 7001 && own.respect(-35) == -35,
              "career options: none changes nothing");
        CareerOptions o;
        addCareerOptions(o, "prizes = 1.5\nprices = 0.75", "a");
        addCareerOptions(o, "respect-gain = 1.5\nrespect-loss = 0.5", "b");
        check(o.prize(3000) == 4500 && o.price(500) == 375, "career options: money");
        using Cat = game::career::respect::Cat;
        check(o.respect(20) == 30 && o.respect(Cat::Circuit, -20.0f) == -10.0f &&
                  o.respect(Cat::CarCollection, -20.0f) == -30.0f,
              "career options: respect, the car collection's alike both ways");
        int refused = 0;
        for (const char* wrong :
             {"prices = 0", "prizes = \"high\"", "respect-loss = -1", "money = 2", "starting-money = 100"}) {
            try {
                addCareerOptions(o, wrong, "wrong");
            } catch (const std::exception&) {
                ++refused;
            }
        }
        check(refused == 5, "career options: wrong keys and values refused");

        // The starting money, and the bail-out no higher than it.
        const auto starts = [&](int money) {
            auto d = madeUpData();
            d->options.startingMoney = money;
            d->options.prices = 1.5f;
            core::CrtRandom draws(1);
            Career c(d, draws);
            c.startNew("Player");
            const int first = c.state().player.money;
            c.openGarage();
            c.state().player.money = 100;
            c.hubOpened();
            return std::pair<int, int>(first, c.state().player.money);
        };
        check(own.startingMoney == 40000 && starts(40000) == std::pair(40000, 30000) &&
                  starts(75000) == std::pair(75000, 30000) && starts(15000) == std::pair(15000, 15000),
              "career options: the starting money and the bail-out");

        // A car bought, repaired and sold in a career of dearer prices.
        auto data = madeUpData();
        core::CrtRandom random(3);
        const auto plain = std::make_shared<CareerData>(*data);
        data->options.prices = 1.5f;
        Career career(data, random);
        career.startNew("Player");
        CareerState& s = career.state();
        s.player.money = 10000000;
        StockCar stock;
        stock.car = 5, stock.price = 20000;
        s.dealer.stock.assign(1, stock);
        check(career.buyCar(0) == Career::Deal::Done && s.player.money == 10000000 - 30000,
              "career options: a car costs the price quoted");
        CarRecord worn = s.garage.back();
        worn.tyreWear = 1.0f;
        const float repair = repairCost(worn, *data, 0), plainRepair = repairCost(worn, *plain, 0);
        check(repair == plainRepair * 1.5f && repair > 0, "career options: repairs");
        check(std::abs(sellValue(worn, *data, repair) - int(1.5f * float(sellValue(worn, *plain, plainRepair)))) <= 1,
              "career options: a car sells by the same prices");

        // Respect given as the results give it.
        data->options.respectGain = 1.5f, data->options.respectLoss = 0.5f;
        s.crews[2].respect = s.crews[3].respect = 500;
        s.crews[2].pending[size_t(Cat::Circuit)] = 20;
        s.crews[3].pending[size_t(Cat::Circuit)] = -20;
        career.applyRespect(2);
        career.applyRespect(3);
        career.commitRespect();
        check(s.crews[2].respect == 530 && s.crews[3].respect == 490, "career options: a race's respect");
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
