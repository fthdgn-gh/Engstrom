#pragma once

// The controls presets of the CONTROLS page (config/controls.toml,
// "presets"): CLASSIC is the game's own bindings, a preset with a file lays
// that controls file (config/, in the controls files' syntax) over them,
// and CUSTOM lays the user's controls.txt over them. docs/port/frontend.md,
// "Control mapping".

#include "core/game_files.h"
#include "input/controls.h"

#include <string>
#include <vector>

namespace play {

struct ControlsPreset {
    std::string name;   // classic, modern, custom, ...
    std::string label;  // as the page shows it
    std::string file;   // config/<file>; empty: none (classic), or the user's (custom)
};
inline constexpr char kCustomPreset[] = "custom";

// The presets in order; CLASSIC and CUSTOM are always there.
std::vector<ControlsPreset> controlsPresets();

// The user's controls file in `settingsFolder`.
std::string userControlsPath(const std::string& settingsFolder);

// The controls the player drives with: the game's, with preset `name`'s
// file over them (CUSTOM: the user's controls.txt). `explicitFile` (the
// viewer's --controls) wins over all of it.
std::vector<input::ActionMap> loadPlayerControls(core::GameFiles& files, const std::string& name,
                                                 const std::string& settingsFolder,
                                                 const std::string& explicitFile = {});

} // namespace play
