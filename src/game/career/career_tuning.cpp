#include "game/career/career_tuning.h"

#include "core/text.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace game::career {

namespace {

using PC = assets::PartCategory;

const assets::PerformancePart* partOf(const CareerData& data, int category, int slot) {
    return slot < 0 ? nullptr : data.parts->catalogue.find(PC(category), slot);
}

// A part's PHYSICS value as the game keeps it: a byte (x 255, rounded) / 255.
float physics(const assets::PerformancePart* p, int k) {
    return p ? std::nearbyint(p->rating[k] * 255.0f) / 255.0f : 0.0f;
}

struct ClassRecord {
    bool used = false;
    float bhp = 0, price = 0, spd = 0, acc = 0, brk = 0, hnd = 0;
    std::array<int8_t, kSlots> slots{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
};

float nitroSpeed(int level, float current) {
    // A nitro sets the TOP SPEED meter by its level (a Prototype one leaves it).
    return level == 2 ? 0.35f : level == 1 ? 0.25f : level == 0 ? 0.1f : current;
}

} // namespace

int partLevel(const CareerData& data, int category, int slot) {
    const assets::PerformancePart* p = partOf(data, category, slot);
    return p ? p->level : -1;
}

int pickPart(const CareerData& data, int category, int level, core::CrtRandom& random) {
    const auto& list = data.parts->catalogue.of(PC(category));
    std::vector<std::string> makers;
    for (const assets::PerformancePart& p : list) {
        if (p.level != level) continue;
        const std::string m = core::toLower(p.supplier);
        if (std::find(makers.begin(), makers.end(), m) == makers.end()) makers.push_back(m);
    }
    if (makers.empty()) return -1;
    const std::string& maker = makers[size_t(unsigned(random.next()) % makers.size())];
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].level == level && core::toLower(list[i].supplier) == maker) return int(i);
    }
    return -1;
}

std::vector<TuningPack> tuningPacks(const CarRecord& original, const CareerData& data, const PlayerState& player,
                                    core::CrtRandom& random) {
    // docs/formats/career.md, "The tuning shop".
    constexpr int kInduction = int(PC::Induction), kExhaust = int(PC::Exhaust), kTurbo = int(PC::Turbo),
                  kNitro = int(PC::Nitro);
    CarRecord car = original;
    const int index = recordCar(car, data);
    const auto& unlock = player.partUnlocks[size_t(index)];
    const auto U = [&](int k) { return int(unlock[size_t(k)]); };
    const int8_t oi = car.parts[kInduction], oe = car.parts[kExhaust], ot = car.parts[kTurbo];
    const int Li = partLevel(data, kInduction, oi), Le = partLevel(data, kExhaust, oe),
              Lt = partLevel(data, kTurbo, ot), Ln = partLevel(data, kNitro, car.parts[kNitro]);
    const int before = int(car.bhp);  // chopped
    std::array<ClassRecord, 8> R{};

    for (int t = -1; t < 4; ++t) {
        for (int e = -1; e < 4; ++e) {
            for (int i = -1; i < 4; ++i) {
                if (i == -1 && e == -1 && t == -1) continue;
                if (i > U(kInduction) || e > U(kExhaust) || t > U(kTurbo)) continue;
                if (i < Li || e < Le || t < Lt) continue;
                car.parts[kInduction] = oi, car.parts[kExhaust] = oe, car.parts[kTurbo] = ot;
                // Induction fitted when above the fitted level; the exhaust
                // and turbo compare the induction's level too (the game's).
                if (i == -1) {
                    car.parts[kInduction] = -1;
                } else {
                    const int p = pickPart(data, kInduction, i, random);
                    if (car.parts[kInduction] == -1 || i > partLevel(data, kInduction, car.parts[kInduction]))
                        car.parts[kInduction] = int8_t(p);
                }
                if (e == -1) {
                    car.parts[kExhaust] = -1;
                } else {
                    const int p = pickPart(data, kExhaust, e, random);
                    if (car.parts[kExhaust] == -1 || i > partLevel(data, kExhaust, car.parts[kExhaust]))
                        car.parts[kExhaust] = int8_t(p);
                }
                if (t == -1) {
                    car.parts[kTurbo] = -1;
                } else {
                    const int p = pickPart(data, kTurbo, t, random);
                    if (car.parts[kTurbo] == -1 || i > partLevel(data, kTurbo, car.parts[kTurbo]))
                        car.parts[kTurbo] = int8_t(p);
                }
                computePower(car, data);
                const float bhp = car.bhp;
                ClassRecord& r = R[size_t(std::clamp(data.classOf(bhp), 0, 7))];
                if (!(int(std::nearbyint(bhp)) > before) || (r.used && !(bhp > r.bhp))) continue;
                const int m = std::max({i, e, t});
                r.bhp = bhp;
                r.used = true;
                // Extras: nitro, suspension, brakes, tyres up to the triple's
                // highest level.
                for (int k : {kNitro, int(PC::Suspension), int(PC::Brake), int(PC::Tyre)}) {
                    if (U(k) <= -1) continue;
                    const int x = std::min(U(k), m);
                    if (original.parts[size_t(k)] == -1 || x > partLevel(data, k, original.parts[size_t(k)]))
                        r.slots[size_t(k)] = int8_t(pickPart(data, k, x, random));
                }
                r.slots[kInduction] = car.parts[kInduction];
                r.slots[kExhaust] = car.parts[kExhaust];
                r.slots[kTurbo] = car.parts[kTurbo];
                r.price = 0;
                // The price and the meters (kept from an earlier triple of
                // this class and added to, as the game does).
                const auto add = [&](int k, bool counted) {
                    const assets::PerformancePart* p = partOf(data, k, r.slots[size_t(k)]);
                    if (!p || !counted) return;
                    r.price += float(p->cost);
                    r.spd += physics(p, 1);
                    r.acc += physics(p, 0);
                };
                add(kInduction, Li != i);
                add(kExhaust, Le != e);
                add(kTurbo, Lt != t);
                if (const auto* p = partOf(data, kNitro, r.slots[kNitro])) {
                    r.price += float(p->cost);
                    r.spd = nitroSpeed(p->level, r.spd);
                }
                if (const auto* p = partOf(data, int(PC::Suspension), r.slots[size_t(PC::Suspension)])) {
                    r.price += float(p->cost);
                    r.hnd += physics(p, 3);
                }
                if (const auto* p = partOf(data, int(PC::Brake), r.slots[size_t(PC::Brake)])) {
                    r.price += float(p->cost);
                    r.brk += physics(p, 2);
                }
                if (const auto* p = partOf(data, int(PC::Tyre), r.slots[size_t(PC::Tyre)])) {
                    r.price += float(p->cost);
                    r.brk += physics(p, 2);
                    r.hnd += physics(p, 3);
                }
                r.acc *= 0.3f;
                r.hnd *= 0.4f;
                r.brk *= 0.4f;
                for (float* v : {&r.hnd, &r.brk, &r.spd, &r.acc}) *v = std::clamp(*v, 0.0f, 1.0f);
                if (Li == i) r.slots[kInduction] = -1;
                if (Le == e) r.slots[kExhaust] = -1;
                if (Lt == t) r.slots[kTurbo] = -1;
                if (std::all_of(r.slots.begin(), r.slots.end(), [](int8_t s) { return s == -1; })) r.used = false;
            }
        }
    }
    car.parts[kInduction] = oi, car.parts[kExhaust] = oe, car.parts[kTurbo] = ot;
    computePower(car, data);

    // A nitro-only pack in the car's own class.
    if (U(kNitro) > Ln) {
        ClassRecord& r = R[size_t(std::clamp(data.classOf(car.bhp), 0, 7))];
        if (!r.used) {
            r.bhp = car.bhp;
            r.used = true;
            r.slots[kNitro] = int8_t(pickPart(data, kNitro, U(kNitro), random));
            if (const auto* p = partOf(data, kNitro, r.slots[kNitro])) {
                r.price += float(p->cost);
                r.spd = nitroSpeed(p->level, r.spd);
            }
        }
    }

    std::vector<TuningPack> packs;
    for (int c = 7; c >= 0; --c) {
        const ClassRecord& r = R[size_t(c)];
        if (!r.used) continue;
        TuningPack p;
        p.classNumber = c + 1;
        p.bhp = r.bhp;
        p.price = float(data.options.price(int(r.price)));
        p.topSpeed = r.spd, p.acceleration = r.acc, p.braking = r.brk, p.handling = r.hnd;
        p.parts = r.slots;
        packs.push_back(p);
    }
    return packs;
}

void fitPack(CarRecord& car, PlayerState& player, const TuningPack& pack, const CareerData& data) {
    for (int k = 0; k < kSlots; ++k) {
        if (pack.parts[size_t(k)] != -1) car.parts[size_t(k)] = pack.parts[size_t(k)];
    }
    computePower(car, data);
    // The partial repair: tank full, no wear, the latched failures cleared
    // (this race's dents only: none on a car kept in the garage).
    car.nitroTank = 15.0f;
    car.brakeWear = car.tyreWear = 0;
    car.steeringDamaged = car.neonDamaged = car.nitroLeak = 0;
    car.invested += pack.price;
    player.carSpending = int(float(player.carSpending) + pack.price);
}

void fitPart(CarRecord& car, int category, int part, const CareerData& data) {
    car.parts[size_t(category)] = int8_t(part);
    if (category == int(PC::Nitro)) car.nitroTank = 15.0f;
    if (category == int(PC::Tyre)) car.tyreWear = 0;
    if (category == int(PC::Brake)) car.brakeWear = 0;
    computePower(car, data);
}

void removePart(CarRecord& car, int category, const CareerData& data) {
    car.parts[size_t(category)] = -1;
    if (category == int(PC::Suspension)) car.rideHeight = 0;
    computePower(car, data);
}

std::vector<std::string> partMakers(const CareerData& data, int category, int level) {
    std::vector<std::string> makers;
    for (const assets::PerformancePart& p : data.parts->catalogue.of(PC(category))) {
        if (p.level != level) continue;
        const bool seen = std::any_of(makers.begin(), makers.end(), [&](const std::string& m) {
            return core::toLower(m) == core::toLower(p.supplier);
        });
        if (!seen) makers.push_back(p.supplier);
    }
    return makers;
}

int makersPart(const CareerData& data, int category, int level, const std::string& maker) {
    const auto& list = data.parts->catalogue.of(PC(category));
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i].level == level && core::toLower(list[i].supplier) == core::toLower(maker)) return int(i);
    }
    return -1;
}

} // namespace game::career
