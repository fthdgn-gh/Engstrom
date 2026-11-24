#pragma once

// scripts.dat surfaceeffects.txt: which effect each ground makes, as
// "[BeginSurfaceEffect] NAME ... [EndSurfaceEffect]" blocks of "KIND effect"
// lines (WHEELSPIN, SKID, TRACKS, SPARKS, FLAKES, RUSH). The game indexes
// the blocks in file order by the ground's surface id: 0 TARMAC_DRY,
// 1 SAND_DRY, 2 GRASS_DRY, then the wet ones. Format:
// docs/formats/effects.md "Surface effects".

#include <map>
#include <string>
#include <vector>

namespace assets {

struct SurfaceEffects {
    std::string name;                            // e.g. TARMAC_DRY
    std::map<std::string, std::string> effects;  // kind (upper case) -> effect name
};

std::vector<SurfaceEffects> parseSurfaceEffects(const std::string& text);

} // namespace assets
