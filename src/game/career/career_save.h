#pragma once

// A career as the game saves it: the CMSGlobal.sav section of a profile's
// juicey.dat (docs/formats/saves.md, "CMSGlobal.sav"). Reading and writing
// keep every byte, the leftovers in fields no rule reads too, so a career
// read and written back is the same section. The port writes only its own
// copy of a profile (docs/formats/saves.md, "The port").

#include "game/career/career_state.h"

#include <cstdint>
#include <vector>

namespace game::career {

inline constexpr size_t kCareerSaveSize = 48214;  // with every car's damage kept

// Throws core::ParseError when the section ends early or a count is out of
// range.
CareerState readCareerSave(const std::vector<uint8_t>& section);
std::vector<uint8_t> writeCareerSave(const CareerState& state);

} // namespace game::career
