// Tests for the career (docs/formats/career.md) that need no game files:
// the game's rand(), the calendar's dates, the unlock table on a new career
// and after a race (against the bytes of the game's own saves), and a save
// written and read back.

#include "core/crt_random.h"
#include "game/career/career_cars.h"
#include "game/career/career_data.h"
#include "game/career/career_save.h"

#include <cstdio>
#include <fstream>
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

} // namespace

int main() {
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
        p.paintUnlock.fill(-1);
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
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
