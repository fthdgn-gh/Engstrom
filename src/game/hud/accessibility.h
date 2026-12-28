#pragma once

// What a mod's config/accessibility.toml changes to make the game easier to
// read: the colours that carry a meaning, and the sizes of the race HUD and
// the menus' text.
// Engstrom's own: with no file everything is the game's.
// docs/port/accessibility.md.

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace game {

// What a coloured text or sign says.
enum class Signal { Good, Caution, Bad };

struct Accessibility {
    float hudSize = 1;       // 1..1.5 times the race HUD's
    float menuText = 1;      // 1..1.5 times the menus' text, as far as it has room
    bool markLines = false;  // the respect graph's lines named by their crews' leaders, not by colour alone
    std::optional<std::array<float, 3>> colours[3];  // by Signal; none: the game's

    // The colour for `signal`, where the game has `own`; `own`'s alpha stays.
    std::array<float, 4> colour(Signal signal, const float own[4]) const;
    std::array<float, 4> colour(Signal signal, uint32_t ownArgb) const;
    uint32_t argb(Signal signal, uint32_t ownArgb) const;
};

// Adds one file's keys. Throws core::ParseError naming the line.
void addAccessibility(Accessibility& to, const std::string& text, const std::string& source);

// The one in use. Read once the mods are known, and again when they change;
// a file that cannot be read is logged and left out.
const Accessibility& accessibility();
void readAccessibility();

} // namespace game
