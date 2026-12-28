#pragma once

// How an arcade race dresses its cars (docs/formats/car-defs.md, "Visual
// parts"): every car with a mod level gets a random body kit, vinyl, neon,
// tint and ride height (the game's part randomiser), its rims and exhaust from its
// fitted parts; the opponents a colour from the palette, the player the
// race's own livery (arcaderaces.txt CarColour, CarDecal, CarWheel,
// CarNeon) and a bonnet by the race's number.

#include "assets/car/car_defs.h"
#include "assets/car/car_look.h"
#include "assets/car/performance_parts.h"
#include "assets/career/career_files.h"
#include "game/race/race_car.h"
#include "game/race/race_spec.h"

#include <array>
#include <string>
#include <vector>

namespace game {

// cardefs.txt's colour lists the randomiser picks from.
struct LookTables {
    std::vector<std::array<float, 3>> neon, decal, wheel;  // RGB 0..255
    // The crews' own colours (cmscrews.txt) and vinyls (config/career.toml).
    std::array<assets::CrewFile, assets::kCareerCrews> crews;
    std::array<int, assets::kCareerCrews> crewVinyls{};
};
LookTables loadLookTables(const std::string& installDir);

// The sponsor stickers of a car whose stickers are on: the maker of each
// performance part fitted, categories 0..8 (slot -1: none).
void fitStickers(assets::CarLook& look, const std::array<int, assets::kPartCategories>& slots,
                 const assets::PartCatalogue& catalogue);

// Each entry's custom spoiler and front bumper from its look (slots 3 and 0
// past the STANDARD part): their downforce (FittedParts, game::applyParts).
void markBodyKit(std::vector<RaceEntry>& entries, const std::vector<assets::CarLook>& looks);

// One look per entry, in the entries' order (game::arcadeEntries).
std::vector<assets::CarLook> arcadeLooks(const RaceSpec& race, const std::vector<RaceEntry>& entries,
                                         const assets::CarDefs& defs, const assets::PartCatalogue& catalogue,
                                         const LookTables& tables);

} // namespace game
