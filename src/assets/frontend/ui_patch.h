#pragma once

// Changes to the game's UI windows as data (docs/port/modding.md, "Menus
// and HUD"): config/ui.toml, the port's and then each mod's, names a
// window's elements and the properties they get instead of the file's, so a
// mod restyles a screen without carrying the game's window files.
//
//   [menu.MENU]                          # window menu.ui, element MENU
//   HighFont = "255 255 0 200"           # a font's colour alone (ARGB), its name kept
//   Font     = "goodtime11 255 255 255 255"
//   ["*".BOTTOMPANEL]                    # that element in every window
//   Colour   = "255 200 0 160"
//   [recolour]                           # a colour swapped wherever any window has it
//   "255 0 0 255" = "255 0 200 90"       # (Colour, VertexColour, Font, HighFont)
//   [menu.FRAME_LINES]
//   VertexColour = ["TOPLEFT 50 0 255 0", "TOPRIGHT 170 255 0 255"]  # a repeated property: all of it
//
// A property set replaces every line of that key in the element (in place
// of the first); one the element lacks is added. Within a file "*" comes
// first, then the window's own, after the file's [recolour]; later files
// win. Elements sharing an id are all changed.

#include "assets/frontend/ui_window.h"

#include <string>

namespace assets {

// Applies the layers' ui.toml (core::GameFiles::readConfigLayers) to
// window file `name` (its name without .ui). Parsed once per set of layers
// (core::layersGeneration); a file that is not TOML is reported and skipped.
void patchUiWindow(UiWindow& window, const std::string& name);

// The same with one file's text (for tests): throws core::ParseError.
void patchUiWindow(UiWindow& window, const std::string& name, const std::string& text, const std::string& source);

} // namespace assets
