#pragma once

// The controls presets of the CONTROLS page (config/controls.toml,
// "presets"): CLASSIC is the game's own bindings, a preset with a file lays
// that controls file (config/, TOML: input::parseControlsToml) over them,
// and CUSTOM lays the user's controls.toml over them. docs/port/frontend.md,
// "Control mapping".

#include "core/game_files.h"
#include "input/actions.h"
#include "input/controls.h"
#include "platform/platform.h"

#include <string>
#include <vector>

namespace play {

struct ControlsPreset {
    std::string name;   // classic, modern, custom, ...
    std::string label;  // as the page shows it
    std::string file;   // config/<file>; empty: none (classic), or the user's (custom)
    // HOLD BRAKE TO REVERSE unless the page sets it (controls.toml's
    // `brake-reverses`; on, but CLASSIC: the game's REVERSE alone).
    bool brakeReverses = true;
};
// The preset's HOLD BRAKE TO REVERSE (on for one not listed).
bool presetBrakeReverses(const std::string& preset);
inline constexpr char kCustomPreset[] = "custom";

// The presets in order; CLASSIC and CUSTOM are always there.
std::vector<ControlsPreset> controlsPresets();

// The user's controls file in `settingsFolder`, as the CONTROLS page
// writes it (controls.toml; an older controls.txt is still read).
std::string userControlsPath(const std::string& settingsFolder);

// The controls the player drives with: the game's, with preset `name`'s
// file over them (CUSTOM: the user's controls.toml). `explicitFile` (the
// viewer's --controls) wins over all of it.
std::vector<input::ActionMap> loadPlayerControls(core::GameFiles& files, const std::string& name,
                                                 const std::string& settingsFolder,
                                                 const std::string& explicitFile = {});

// A seat whose pad is a lone Joy-Con held sideways drives with that
// controller's own layout, whatever the preset (too few buttons for any):
// config/controls-switch-joycon.toml laid over `maps`. True when it was (the
// layout then reverses on a held brake: it has no REVERSE).
bool applySidewaysLayout(std::vector<input::ActionMap>& maps, const platform::Devices& devices,
                         const input::Seat& seat);

} // namespace play
