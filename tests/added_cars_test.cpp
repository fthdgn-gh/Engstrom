// Tests for the career's added cars (docs/formats/saves.md, "Added cars"):
// J1CustomCars.sav as the plugin's documentation lays it out, Engstrom's
// AddedCars section, and a save's car numbers when the cars change. The
// career data is made here (no install needed).

#include "game/career/career_added_cars.h"
#include "game/career/career_cars.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace game::career;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

// The game's 53 places, then `added` (the first `tool` of them
// custom_cars.ini's).
CareerData makeData(const std::vector<std::string>& added, int tool) {
    CareerData d;
    d.cars.assign(size_t(kCarTable), CareerCar{});
    for (int i = 1; i < kCarTable; ++i) d.cars[size_t(i)].id = "car" + std::to_string(i);
    for (const std::string& id : added) {
        CareerCar c;
        c.id = id;
        d.cars.push_back(c);
    }
    for (size_t i = 1; i < d.cars.size(); ++i) d.carByName[d.cars[i].id] = int(i);
    d.toolCars = tool;
    d.unlocks = {{UnlockEntry::Kind::Part, 0, 1}, {UnlockEntry::Kind::Paint, 0, 2}};
    return d;
}

CareerState fitted(const CareerData& d) {
    CareerState s;
    fitCarTables(s.player, d);
    return s;
}

uint32_t u32At(const std::vector<uint8_t>& b, size_t at) {
    return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24;
}

} // namespace

int main() {
    {
        const CareerData d = makeData({"arrow", "comet"}, 2);
        CareerState s = fitted(d);
        check(s.player.unlockPlace.size() == 55 && s.player.paintUnlock[54] == 2 && s.player.partUnlocks[53][0] == 1,
              "fit: added cars start as in a new career");
        s.player.partUnlocks[54][3] = 2;
        s.player.unlockPlace[54] = 7;
        const auto entry = writeToolCarsEntry(s.player, d);
        check(entry && entry->size() == 20 + 74 * 22, "J1CustomCars.sav: 74 places of 22 bytes after a 20-byte header");
        check(entry && u32At(*entry, 0) == 0x4343314A && u32At(*entry, 4) == 1 && u32At(*entry, 8) == 74 &&
                  u32At(*entry, 12) == 74 * 22,
              "J1CustomCars.sav: magic J1CC, version 1, count, size");
        // Parts of every car, then visuals, paints, places.
        check(entry && (*entry)[20 + 1 * 10 + 3] == 2 && (*entry)[20 + 2 * 74 * 10 + 74 + 1] == 7,
              "J1CustomCars.sav: tables in the plugin's order");

        CareerState back = fitted(d);
        check(readToolCarsEntry(back.player, d, *entry) && back.player.partUnlocks[54][3] == 2 &&
                  back.player.unlockPlace[54] == 7,
              "J1CustomCars.sav read back");
        auto broken = *entry;
        broken[30] ^= 1;
        CareerState bad = fitted(d);
        check(!readToolCarsEntry(bad.player, d, broken) && bad.player.unlockPlace[54] != 7,
              "J1CustomCars.sav: a wrong CRC is refused, the cars keep a new career's values");
        broken = *entry;
        broken.resize(100);
        check(!readToolCarsEntry(bad.player, d, broken), "J1CustomCars.sav: a short entry is refused");

        const CareerData none = makeData({"modcar"}, 0);
        check(!writeToolCarsEntry(fitted(none).player, none), "J1CustomCars.sav: none without custom_cars.ini cars");
    }
    {
        // Saved with arrow 53, comet 54, modcar 55; the dealer and an event
        // name comet and modcar.
        const CareerData before = makeData({"arrow", "comet", "modcar"}, 2);
        CareerState s = fitted(before);
        s.player.unlockPlace[54] = 9;
        s.player.unlockPlace[55] = 5;
        s.dealer.stock = {StockCar{}, StockCar{}, StockCar{}};
        s.dealer.stock[0].car = 4;
        s.dealer.stock[1].car = 54;
        s.dealer.stock[2].car = 55;
        s.events[0].model = 55;
        const std::vector<uint8_t> section = writeAddedCars(s, before);

        // Now arrow is gone and a new car came in: comet 53, newcar 54, modcar 55.
        const CareerData after = makeData({"comet", "newcar", "modcar"}, 2);
        CareerState loaded = s;
        loaded.player = PlayerState{};
        fitCarTables(loaded.player, after);
        check(readAddedCars(loaded, after, section), "AddedCars read");
        check(loaded.player.unlockPlace[53] == 9 && loaded.player.unlockPlace[55] == 5,
              "AddedCars: unlocks follow the car's id");
        check(loaded.player.unlockPlace[54] == 2, "AddedCars: a car new to the save starts as in a new career");
        check(loaded.dealer.stock[0].car == 4 && loaded.dealer.stock[1].car == 53 && loaded.dealer.stock[2].car == 55 &&
                  loaded.events[0].model == 55,
              "AddedCars: the dealer's and events' numbers renumbered");

        const CareerData gone = makeData({"arrow"}, 1);
        CareerState lost = s;
        lost.player = PlayerState{};
        fitCarTables(lost.player, gone);
        readAddedCars(lost, gone, section);
        check(lost.dealer.stock[1].car == 0 && lost.events[0].model == 0, "AddedCars: a car no longer there is 0");

        AddedCarsSave both;
        both.own = section;
        both.toolEntry = std::vector<uint8_t>(5, 0);
        CareerState viaApply = s;
        viaApply.player = PlayerState{};
        fitCarTables(viaApply.player, after);
        applyAddedCars(viaApply, after, both);
        check(viaApply.player.unlockPlace[53] == 9, "apply: AddedCars before the plugin's entry");

        std::vector<uint8_t> later = section;
        later[0] = 2;
        CareerState newer = fitted(after);
        check(!readAddedCars(newer, after, later), "AddedCars: a later version is not read");
    }
    {
        // J1CustomCarsGearbox.sav: garage places with their record names.
        CareerState s;
        s.garage.resize(3);
        const auto name = [](CarRecord& r, const char* n) { std::snprintf(r.name.data(), r.name.size(), "%s", n); };
        name(s.garage[0], "VIPER_STOCK");
        name(s.garage[1], "ARROW_STOCK");
        name(s.garage[2], "PUNTO_STOCK");
        s.garage[1].gearboxFitted = 2;
        s.garage[1].gearboxOwned = 3;
        const std::vector<uint8_t> entry = writeGearboxEntry(s);
        check(entry.size() == 16 + 36 && u32At(entry, 0) == 0x4247314A && u32At(entry, 8) == 1 && entry[16] == 1 &&
                  entry[18] == 2 && entry[19] == 3 &&
                  std::string(reinterpret_cast<const char*>(&entry[20])) == "ARROW_STOCK",
              "gearboxes: one record (place, fitted, bought, the record's name)");
        CareerState back;
        back.garage = s.garage;
        back.garage[1].gearboxFitted = back.garage[1].gearboxOwned = 0;
        check(readGearboxEntry(back, entry) && back.garage[1].gearboxFitted == 2 && back.garage[1].gearboxOwned == 3,
              "gearboxes: read back onto the garage");
        CareerState moved;
        moved.garage = {back.garage[0], back.garage[2]};
        moved.garage[1].gearboxFitted = 0;
        readGearboxEntry(moved, entry);
        check(moved.garage[1].gearboxFitted == 0, "gearboxes: a place holding another car is dropped");
        auto bad = entry;
        bad.back() ^= 1;
        check(!readGearboxEntry(moved, bad), "gearboxes: a wrong CRC is refused");

        PlayerState p;
        for (auto& car : p.partUnlocks) car.fill(-1);
        p.partUnlocks[5][7] = 3;  // ICE: not counted
        check(!gearboxUnlocked(p, 5, 1), "gearbox unlock: nothing open, ICE not counted");
        p.partUnlocks[5][2] = 1;
        check(gearboxUnlocked(p, 5, 1) && gearboxUnlocked(p, 5, 2) && !gearboxUnlocked(p, 5, 3),
              "gearbox unlock: Sports opens the first two");
    }
    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
