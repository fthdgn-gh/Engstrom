#pragma once

// The race's touch keys' pictures (docs/port/touch.md, "Races"): a pedal
// for GAS and BRAKE, a lever for the handbrake, a bottle for N2O, arrows
// for the gears, a steering wheel on the pad... Drawn here from shapes
// (signed distances), white with a dark edge, so the keys read over any
// scene; tinted when drawn.

#include "play/touch_shapes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace play {

// The picture named `icon` (config/touch.toml's `icon`), `size` pixels
// square, as RGBA (4 bytes a pixel, rows from the top); empty for a name
// there is no picture for.
std::vector<uint8_t> touchIcon(const std::string& icon, int size);

// The picture's shape in a unit square (null: none of that name).
const touch_shapes::Shape* touchIconShape(const std::string& icon);

// The names there are pictures for.
const std::vector<std::string>& touchIconNames();

} // namespace play
