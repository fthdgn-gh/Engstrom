#pragma once

// Where the player's controls are kept: the controls preset and the CUSTOM
// bindings the CONTROLS page leaves (docs/port/frontend.md, "Control
// mapping"). With a driver in use, their profile's own (its engstrom.dat
// Controls section, input::ControlsChoice); a driver who has none yet, or
// no driver, has the machine's (settings.toml's preset and controls.toml).

#include "core/game_files.h"
#include "game/options/options.h"
#include "input/controls.h"
#include "input/controls_section.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace play {

class PlayerControls {
public:
    // `settingsFolder`: the machine's (its controls.toml); `options`: the
    // machine's preset (settings.toml's). `seat` 1: split screen's player
    // 2's, kept apart from player 1's (settings.toml's [player-2] preset,
    // controls-2.toml; in a profile its own section, profileSection).
    PlayerControls(std::string settingsFolder, game::Options& options, int seat = 0);
    // The engstrom.dat section a seat's controls are kept in: Controls,
    // Controls2...
    static std::string profileSection(int seat) {
        return seat == 0 ? std::string("Controls") : "Controls" + std::to_string(seat + 1);
    }

    // The driver in use (asked at each call: the profile manager changes
    // it): whether there is one, their Controls section (none: not made
    // yet) and how to write it.
    struct Profile {
        std::function<bool()> inUse;
        std::function<std::optional<std::vector<uint8_t>>()> read;
        std::function<bool(const std::vector<uint8_t>&)> write;
    };
    void setProfile(Profile profile) { profile_ = std::move(profile); }

    // The preset and CUSTOM's bindings now: the driver's, else the machine's.
    input::ControlsChoice choice() const;
    // Kept: in the driver's profile when one is in use, else the machine's
    // preset (in the options, which the front end saves) and controls.toml.
    // False when it could not be written.
    bool save(const input::ControlsChoice& choice);

    // The controls driven with: the game's, with the choice's preset over
    // them (CUSTOM: its bindings).
    std::vector<input::ActionMap> load(core::GameFiles& files) const;
    // The same for another preset (the CONTROLS page's preset on show).
    std::vector<input::ActionMap> load(core::GameFiles& files, const std::string& preset) const;
    // HOLD BRAKE TO REVERSE: as the CONTROLS page set it, else the preset's.
    bool brakeReverses() const;

private:
    bool driver() const { return profile_.inUse && profile_.inUse(); }
    input::ControlsChoice machine() const;

    std::string customFile() const;  // CUSTOM's bindings without a driver

    std::string settingsFolder_;
    game::Options& options_;
    int seat_ = 0;
    Profile profile_;
};

} // namespace play
