#pragma once

// UI windows (ui.dat windows\<name>.ui, "Jet UI Window File") and their
// captions (windows\<language>\<name>.<ext>). Format:
// docs/formats/ui-windows.md.

#include <cstdint>
#include <string>
#include <vector>

namespace assets {

struct UiProperty {
    std::string key;                  // e.g. Colour, Texture, Font, Transition
    std::vector<std::string> values;  // the words after it, as written
};

struct UiElement {
    std::string type;  // Box, Text, Button, Menu, Meter, Ticker, 3d, Movie, Dial, Slider, ColourChart
    std::string id;    // e.g. POSNUM1
    float x = 0, y = 0, width = 0, height = 0;  // fractions of the screen
    std::vector<UiProperty> properties;         // in file order (some repeat, e.g. VertexColour)

    const UiProperty* find(const std::string& key) const;  // the first with `key` (any case), or null
};

struct UiWindow {
    int nextStringId = 0;
    std::vector<UiElement> elements;

    const UiElement* find(const std::string& id) const;  // by id (any case), or null
};

// Throws core::ParseError on a malformed file.
UiWindow parseUiWindow(const std::string& text, const std::string& name);

// A caption file: UTF-16LE lines (CRLF) up to a line "END", as UTF-8.
std::vector<std::string> parseUiCaptions(const std::vector<uint8_t>& data);

} // namespace assets
