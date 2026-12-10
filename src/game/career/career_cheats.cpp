#include "game/career/career_cheats.h"

#include "game/career/career.h"
#include "game/career/career_cars.h"
#include "game/career/career_phone.h"

#include <algorithm>

namespace game::career {

namespace {

// The game's "race placed" step: the player's judged races and every
// crew's pink-slip counter, one each.
void racePlaced(CareerState& s) {
    ++s.player.racesJudged;
    for (CrewState& crew : s.crews) ++crew.pinkSlipCounter;
}

// CARS's unlocks: every car's unlock steps (100), its performance,
// styling and paint levels at 10, then a block write puts every car's
// performance parts at 3 (Prototype) over the 10s.
void unlockEveryCar(PlayerState& p, const CareerData& d) {
    for (int c = 0; c < int(p.unlockPlace.size()); ++c) {
        giveUnlocks(p, c, 100, d);
        p.partUnlocks[size_t(c)].fill(10);
        p.visualUnlocks[size_t(c)].fill(10);
        p.paintUnlock[size_t(c)] = 10;
    }
    for (auto& parts : p.partUnlocks) parts.fill(3);
}

} // namespace

void cheatMoney(Career& career) {
    career.state().player.money = 10000000;
}

void cheatRespect(Career& career) {
    CareerState& s = career.state();
    const CareerData& d = career.data();
    for (int k = 1; k < kCrews; ++k) {
        racePlaced(s);
        racePlaced(s);
        CrewState& c = s.crews[size_t(k)];
        c.respect = 2000;
        c.unknown2d4 = c.unknown2d8 = 0;
        c.rights[3] = 1;  // HOST
        // Its leader joins the phone's contacts, "<short name> (<crew>)".
        const auto& members = d.crews[size_t(k)].file.members;
        const std::string name =
            (members.empty() ? std::string() : members[0].shortName) + " (" + d.crewNames[size_t(k)] + ")";
        addPhoneContact(s, 0, name, k);
    }
    // Every rival's respect applied (2000 passes every right), then the
    // award and respect queues emptied.
    for (int k = 1; k < kCrews; ++k) career.applyRespect(k);
    for (int k = 1; k < kCrews; ++k) s.crews[size_t(k)].respect = career.respectAfter(k);
    career.awards().clear();
    career.respectNotes().clear();
}

void cheatAllCars(Career& career) {
    CareerState& s = career.state();
    const CareerData& d = career.data();
    for (int c = 0; c < kCarTable; ++c) racePlaced(s);
    unlockEveryCar(s.player, d);
    career.awards().clear();
    career.respectNotes().clear();
    // One new car of each model (1..52), owned or not, until the garage is
    // full; a palette colour each (as the dealer's).
    for (int car = 1; car < kCarTable && s.garage.size() < size_t(kGarageSize); ++car) {
        CarRecord r = newCarRecord(d, car);
        if (!d.palette.empty())
            r.base = r.metallic = r.pearl = d.palette[size_t(career.random().below(int(d.palette.size())))];
        computePower(r, d);
        s.garage.push_back(r);
    }
    career.garageChanged();
}

void cheatFullCrew(Career& career, const std::string& playerName) {
    for (int mate = 0; mate < kMates; ++mate) {
        if (!career.state().mates[size_t(mate)].joined) career.addMate(mate, playerName);
    }
}

void cheatShowroom(Career& career) {
    cheatMoney(career);
    CareerState& s = career.state();
    const CareerData& d = career.data();
    unlockEveryCar(s.player, d);
    // The dealer stocks a model once the judged races reach 3 x its tier.
    int top = 0;
    for (size_t car = 1; car < d.cars.size(); ++car) {
        if (d.cars[car].dealer) top = std::max(top, d.cars[car].tier);
    }
    s.player.racesJudged = int16_t(std::max(int(s.player.racesJudged), 3 * top));
    career.restockNow();
}

void cheatAll(Career& career, const std::string& playerName) {
    cheatMoney(career);
    cheatRespect(career);
    cheatAllCars(career);
    cheatFullCrew(career, playerName);
    career.state().player.rivalSkill = 0.0f;
}

} // namespace game::career
