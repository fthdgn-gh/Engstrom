#include "game/career/career_cars.h"

#include "game/race/car_damage.h"
#include "game/race/fitted_parts.h"

#include "assets/car/car_defs.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace game::career {

namespace {

// docs/formats/career.md, "Car values": a visual slot's part adds
// 500 x (index + 3) unless it is the stock one (-1), the first (0) or "none".
float visualTerm(int8_t s) {
    return s == -1 || s == 0 || s > 126 ? 0.0f : 500.0f * float(s + 3);
}

float partCost(const CareerData& data, int category, int8_t slot) {
    if (slot == -1) return 0.0f;
    const assets::PerformancePart* p = data.parts->catalogue.find(
        assets::PartCategory(category), int(uint8_t(slot)));  // index past the list: its first
    return p ? float(p->cost) : 0.0f;
}

int valueSum(const CarRecord& car, const CareerData& data, float cap) {
    const int index = recordCar(car, data);
    float v = float(data.cars[size_t(index)].value);
    for (int8_t s : car.visual) v += std::min(visualTerm(s), cap);
    for (int c = 0; c < kSlots; ++c) v += std::min(partCost(data, c, car.parts[size_t(c)]), cap);
    return int(std::max(v, 199.0f));  // truncated
}

uint32_t pick(const std::vector<uint32_t>& list, core::CrtRandom& random, uint32_t keep) {
    return list.empty() ? keep : list[size_t(random.below(int(list.size())))];
}

} // namespace

int carValue(const CarRecord& car, const CareerData& data) {
    return valueSum(car, data, 1e30f);
}

int cappedCarValue(const CarRecord& car, const CareerData& data) {
    return valueSum(car, data, 15000.0f);
}

int sellValue(const CarRecord& car, const CareerData& data, float repair) {
    const float value = float(carValue(car, data)) * data.options.prices;
    const float a = value * 0.7f - repair * 3.0f;
    return int(std::max(a, value * 0.2f));
}

float repairCost(const CarRecord& car, const CareerData& data, float bodyDamage) {
    using C = assets::PartCategory;
    float c = car.hasDamageGrid ? float(cappedCarValue(car, data)) * bodyDamage * 0.1f : 0.0f;
    const auto wear = [&](float worn, C category, float floor) {
        if (!(worn > 0.1f)) return 0;
        const float cost = std::min(partCost(data, int(category), car.parts[size_t(category)]), 5000.0f) * 0.3f;
        return int(cost == 0.0f ? floor : cost);
    };
    c += float(wear(car.brakeWear, C::Brake, 100.0f));
    c += float(wear(car.tyreWear, C::Tyre, 200.0f));
    if (car.nitroTank != 15.0f && car.parts[size_t(C::Nitro)] != -1)
        c += float(int(std::min(partCost(data, int(C::Nitro), car.parts[size_t(C::Nitro)]), 15000.0f) * 0.1f));
    if (c > 0.0f) c = std::clamp(c, 500.0f, 25000.0f);
    return c * data.options.prices;
}

float bodyDamage(const CarRecord& car) {
    if (!car.hasDamageGrid) return 0.0f;
    // A cell keeps its damage as trunc(damage x 12.75) in the save.
    float sum = 0;
    int cells = 0;
    for (uint8_t b : car.damage) {
        if (b == 0) continue;
        sum += float(b) / 12.75f;
        ++cells;
    }
    return cells == 0 ? 0.0f : std::clamp(sum / float(cells) * 0.05f, 0.0f, 1.0f);
}

void repairCar(CarRecord& car) {
    // A damaged neon is put back (destroyed or not).
    if (car.neonDamaged) car.visual[9] = 0;
    car.damage.fill(0);
    car.brakeWear = car.tyreWear = 0;
    car.nitroTank = 15.0f;
    car.steeringDamaged = car.neonDamaged = car.nitroLeak = 0;
}

bool needsRepair(const CarRecord& car) {
    return bodyDamage(car) > 0.0f || car.tyreWear > 0.1f || car.brakeWear > 0.1f ||
           (car.parts[size_t(assets::PartCategory::Nitro)] != -1 && car.nitroTank != 15.0f);
}

void keepRaceWear(CarRecord& car, float tyreWear, float brakeWear, float nitroTank) {
    if (nitroTank < 0.0f) return;
    car.tyreWear = std::clamp(tyreWear, 0.0f, 1.0f);
    car.brakeWear = std::clamp(brakeWear, 0.0f, 1.0f);
    if (car.parts[size_t(assets::PartCategory::Nitro)] != -1) car.nitroTank = std::clamp(nitroTank, 0.0f, 15.0f);
}

void addRaceDamage(CarRecord& car, const RaceDamage& damage) {
    car.hasDamageGrid = true;
    for (size_t c = 0; c < car.damage.size(); ++c) {
        const float old = float(car.damage[c]) / 255.0f * 20.0f;
        const float total = std::min(old + std::max(damage.cells[c], 0.0f), 20.0f);
        car.damage[c] = uint8_t(std::min(int(total * 12.75f), 255));
    }
    if (damage.steering) car.steeringDamaged = 1;
    if (damage.turbo) car.turboBlown = 1;
    if (damage.leak) car.nitroLeak = 1;
    // The neon: the flag is the race's own (each race starts it clear); a
    // destroyed one leaves its slot empty until a full repair.
    const bool neon = car.visual[9] >= 0;
    car.neonDamaged = neon && damage.neonDamaged ? 1 : 0;
    if (neon && damage.neonGone) car.visual[9] = -1;
}

RaceDamage poorCarDamage(int pattern, core::CrtRandom& random) {
    RaceDamage out;
    if (pattern < 1 || pattern > 3) return out;
    // The game's float constants: 1/65534 and 1/32767 (as stored).
    float k1 = 0, k2 = 0;
    const uint32_t b1 = 0x37800100u, b2 = 0x38000100u;
    std::memcpy(&k1, &b1, sizeof k1);
    std::memcpy(&k2, &b2, sizeof k2);
    constexpr int kHits = 25;
    constexpr float kMinX = 70.0f, kAmount = 8.0f, kReach = 400.0f;
    std::array<float, 256> old{};
    const auto hit = [&](core::Vec3 q, float amount) {
        const int cell = game::dentCell(q);
        if (cell >= 0 && cell < 256) old[size_t(cell)] = std::min(old[size_t(cell)] + amount, 20.0f);
    };
    if (pattern == 2) {
        // One side, three times as hard.
        const bool right = float(random.next()) * k2 > 0.5f;
        for (int i = 0; i < kHits; ++i) {
            const float y = float(random.next() % 100 + 40);
            const float z = (float(random.next()) * k2 - 0.5f) * kReach;
            hit({right ? kReach : -kReach, y, z}, kAmount * 3.0f);
        }
    } else {
        // The front (1) or the rear (3).
        for (int i = 0; i < kHits; ++i) {
            float x = float(random.next()) * k1 * kReach + kMinX;
            if (float(random.next()) * k2 > 0.5f) x = -x;
            const float y = float(random.next() % 30 + 40);
            hit({x, y, pattern == 1 ? kReach : -kReach}, kAmount);
        }
    }
    for (size_t c = 0; c < old.size(); ++c) out.cells[c] = old[c];
    return out;
}

CarRecord newCarRecord(const CareerData& data, int car) {
    CarRecord r;
    const CareerCar& c = data.cars[size_t(car)];
    const std::string name = (c.def ? c.def->id : c.id) + "_STOCK";
    std::memcpy(r.name.data(), name.data(), std::min(name.size(), r.name.size() - 1));
    r.hasDamageGrid = true;
    return r;
}

FittedParts recordParts(const CarRecord& car, bool wear) {
    FittedParts parts;
    for (int c = 0; c < kSlots; ++c) parts.slot[size_t(c)] = car.parts[size_t(c)];
    parts.nitroTank = car.nitroTank;
    if (wear) {
        parts.tyreWear = car.tyreWear;
        parts.brakeWear = car.brakeWear;
    }
    parts.gearSlider = car.gearSlider;
    parts.chip = car.chip;
    parts.horn = int(car.horn);
    parts.gearbox = car.gearboxFitted;
    return parts;
}

int recordCar(const CarRecord& car, const CareerData& data) {
    return data.carIndex(car.id());
}

std::vector<GarageRow> garageRows(const std::vector<CarRecord>& garage, const CareerData& data) {
    std::vector<GarageRow> rows;
    rows.reserve(garage.size());
    for (size_t i = 0; i < garage.size(); ++i) {
        const CarRecord& r = garage[i];
        GarageRow row;
        row.index = int(i);
        row.car = recordCar(r, data);
        const float damage = bodyDamage(r);
        row.damaged = damage > 0.0f;
        row.prototype = prototypeParts(r.parts, data) >= 4;
        row.bhp = int(r.bhp);  // truncated
        row.sellValue = sellValue(r, data, repairCost(r, data, damage));
        row.drive = data.cars[size_t(row.car)].drive;
        rows.push_back(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const GarageRow& a, const GarageRow& b) { return a.bhp > b.bhp; });
    std::stable_sort(rows.begin(), rows.end(),
                     [](const GarageRow& a, const GarageRow& b) { return a.damaged && !b.damaged; });
    return rows;
}

void randomiseRecord(CarRecord& car, const CareerData& data, bool best, int level, core::CrtRandom& random) {
    // docs/formats/car-dynamics.md, "Upgrades"; car-defs.md, "Visual parts".
    car.rideHeight = best ? 1.0f : 0.8f;
    car.tintPercent = int16_t(best ? 80 : 50);
    const CareerCar& info = data.cars[size_t(recordCar(car, data))];
    for (int slot = 0; slot < 8; ++slot) {
        const int n = info.visualParts[size_t(slot)];
        if (n == 1) car.visual[size_t(slot)] = 0;
        if (n > 1) car.visual[size_t(slot)] = int8_t(1 + random.below(n - 1));
    }
    const int decals = info.visualParts[8];
    if (best) {
        car.visual[8] = 0;  // the PROTO decal
    } else if (decals > 9) {
        car.visual[8] = int8_t(1 + random.below(decals - 1 - 8));  // never the crews' own decals
    }
    car.visual[9] = 1;  // neon
    int horn = 1;
    const FittedParts parts = randomParts(data.parts->catalogue, best, level, random, horn);
    for (int c = 0; c < kSlots; ++c) car.parts[size_t(c)] = int8_t(parts.slot[size_t(c)]);
    car.neonColour = pick(data.neonColours, random, car.neonColour);
    car.decalColour = pick(data.decalColours, random, car.decalColour);
    car.nitroTank = 15.0f;
}

void computePower(CarRecord& car, const CareerData& data) {
    car.bhp = data.power(recordCar(car, data), car.parts, car.chip);
}

void applyCrewLook(CarRecord& car, int crew, const CareerData& data) {
    if (crew < 1 || crew >= kCrews) return;
    const assets::CrewFile& f = data.crews[size_t(crew)].file;
    // The paint, its alpha 0x80 as the crew file's colours are read.
    const auto argb = [](const assets::CrewFile::Rgb& c) {
        return 0x80000000u | uint32_t(c.r) << 16 | uint32_t(c.g) << 8 | uint32_t(c.b);
    };
    car.base = argb(f.base);
    car.metallic = argb(f.metallic);
    car.pearl = argb(f.pearl);
    car.metallicShine = f.metallicShine;
    car.pearlShine = f.pearlShine;
    // The rim (a wheels.txt part), the neon (its colour: the cardefs list,
    // the first out of range), the rim colour (the game does not check its
    // range: the port leaves the car's own out of range).
    car.parts[size_t(assets::PartCategory::Wheel)] = int8_t(f.wheels);
    car.visual[9] = 1;
    if (!data.neonColours.empty()) {
        const bool in = f.neon >= 0 && size_t(f.neon) < data.neonColours.size();
        car.neonColour = data.neonColours[in ? size_t(f.neon) : 0];
    }
    car.rimColoured = 1;
    if (f.wheelColour >= 0 && size_t(f.wheelColour) < data.wheelColours.size())
        car.rimColour = data.wheelColours[size_t(f.wheelColour)];
    // The vinyl: PROTO on a prototype, else the crew's of the car's DECAL
    // list (counted from its end); no decal colour.
    if (prototypeParts(car.parts, data) > 3) {
        car.visual[8] = 0;
    } else {
        const int index = recordCar(car, data);
        const assets::CarDef* def = index > 0 ? data.cars[size_t(index)].def : nullptr;
        const int n = def ? int(assets::partList(*def, 8).meshes.size()) : 0;
        const int vinyl = n - data.crewVinyls[size_t(crew)];
        if (vinyl >= 0) car.visual[8] = int8_t(vinyl);
    }
    car.decalColour = 0;
}

int prototypeParts(const std::array<int8_t, kSlots>& parts, const CareerData& data) {
    int n = 0;
    for (int c = 0; c < kSlots; ++c) {
        if (parts[size_t(c)] == -1) continue;
        const assets::PerformancePart* p =
            data.parts->catalogue.find(assets::PartCategory(c), int(uint8_t(parts[size_t(c)])));
        if (p && p->level == 3) ++n;
    }
    return n;
}

void unlockFittedParts(PlayerState& player, const CarRecord& car, const CareerData& data) {
    const int index = recordCar(car, data);
    if (index < 0 || size_t(index) >= player.partUnlocks.size()) return;
    auto& parts = player.partUnlocks[size_t(index)];
    for (size_t k = 0; k < car.parts.size(); ++k) {
        if (car.parts[k] < 0 || !data.parts) continue;
        if (const assets::PerformancePart* p = data.parts->catalogue.find(assets::PartCategory(k), car.parts[k]))
            parts[k] = std::max(parts[k], int8_t(p->level));
    }
}

void unlockFitted(PlayerState& player, const CarRecord& car, const CareerData& data) {
    unlockFittedParts(player, car, data);
    const int index = recordCar(car, data);
    if (index < 0 || size_t(index) >= player.visualUnlocks.size()) return;
    auto& visual = player.visualUnlocks[size_t(index)];
    for (size_t k = 0; k < car.visual.size(); ++k) {
        if (car.visual[k] >= 0 && car.visual[k] > visual[k]) visual[k] = k == 3 ? int8_t(100) : car.visual[k];
    }
}

bool gearboxUnlocked(const PlayerState& player, int car, int n) {
    if (n < 1 || car < 0 || size_t(car) >= player.partUnlocks.size()) return false;
    int level = -1;
    for (const int category : {0, 1, 2, 3, 4, 5, 6, 8}) {  // not 7 nor 9: the career opens neither
        level = std::max(level, int(player.partUnlocks[size_t(car)][size_t(category)]));
    }
    return level >= n - 1;
}

void fitCarTables(PlayerState& player, const CareerData& data) {
    const size_t from = player.unlockPlace.size(), to = std::max(data.cars.size(), size_t(kCarTable));
    if (from >= to) return;
    std::array<int8_t, kSlots> none;
    none.fill(-1);
    player.partUnlocks.resize(to, none);
    player.visualUnlocks.resize(to, none);
    player.paintUnlock.resize(to, -1);
    player.unlockPlace.resize(to, 0);
    for (size_t car = from; car < to; ++car) giveUnlocks(player, int(car), 9, data);
}

bool giveUnlocks(PlayerState& player, int car, int count, const CareerData& data) {
    // docs/formats/career.md, "Unlocks".
    if (car < 0 || size_t(car) >= player.unlockPlace.size()) return false;
    auto raise = [](int8_t& b, int level) {
        if (b >= level) return false;
        b = int8_t(level);
        return true;
    };
    uint8_t& place = player.unlockPlace[size_t(car)];
    while (count != 0) {
        if (place >= data.unlocks.size()) return false;
        const UnlockEntry& u = data.unlocks[place++];
        bool raised = false;
        switch (u.kind) {
            case UnlockEntry::Kind::Part:
                raised = raise(player.partUnlocks[size_t(car)][size_t(u.slot)], u.level);
                break;
            case UnlockEntry::Kind::Visual: {
                auto& v = player.visualUnlocks[size_t(car)];
                raised = raise(v[size_t(u.slot)], u.level);
                if (u.slot == 0) {  // the front bumper brings the rear one and the skirts, uncounted
                    raise(v[1], u.level);
                    raise(v[4], u.level);
                }
                break;
            }
            case UnlockEntry::Kind::Paint:
                raised = raise(player.paintUnlock[size_t(car)], u.level);
                break;
        }
        if (raised) --count;
    }
    return true;
}

} // namespace game::career
