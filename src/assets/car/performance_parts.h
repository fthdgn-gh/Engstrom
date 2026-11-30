#pragma once

// The garage's parts (scripts.dat suspensions.txt, exhausts.txt, nitros.txt,
// turbos.txt, wheels.txt, brakes.txt, tyres.txt, ice.txt, induction.txt,
// gearboxes.txt): [BeginMod] <TYPE> ... [EndMod] blocks. A car's fitted part
// is its index within its category, in file order. Format and what each
// part does: docs/formats/car-dynamics.md, "Upgrades".

#include <array>
#include <string>
#include <vector>

namespace assets {

// The game's category numbers (in 1.0): a car record keeps one
// part slot per category in this order.
enum class PartCategory { Suspension, Exhaust, Nitro, Turbo, Wheel, Brake, Tyre, Ice, Induction, Gearbox };
constexpr int kPartCategories = 10;

struct PerformancePart {
    int level = 0;  // 0 Street (also without a LEVEL line), 1 Sports, 2 Competition, 3 Prototype
    std::string supplier, shape;
    std::string text;       // TEXT: its name in the shops (a rim's, an ICE unit's)
    std::string uiTexture;  // UIONTEX: its picture in the shops' lists
    int cost = 0;
    float rating[4] = {};         // PHYSICS: the parts screen's four meters (0..1), not used by the physics
    float value = 0;              // DATAVAL: what the physics uses
    std::string source = "base";  // the game's, or the id of the mod that added it
};

struct PartCatalogue {
    std::array<std::vector<PerformancePart>, kPartCategories> parts;

    const std::vector<PerformancePart>& of(PartCategory c) const { return parts[size_t(c)]; }
    // The part in a slot; an index past the list gives its first, as the
    // game's lookups do. Null for -1 (stock) or an empty list.
    const PerformancePart* find(PartCategory c, int index) const;
};

// The files the game reads, in its order.
extern const char* const kPartFiles[kPartCategories];

// Adds one file's parts to `catalogue` (the type word picks the category),
// after the parts already there, marked as from `source`. Throws
// core::ParseError on an unknown type or a malformed value.
void addParts(PartCatalogue& catalogue, const std::string& text, const std::string& name,
              const std::string& source = "base");

} // namespace assets
