#pragma once

// What the race's screens (the HUD, the finish, the results, the replay
// screen) need to know about the game's setup: where the game is, the
// screen, and the player's display choices. The viewer fills it from its
// command line, the game from its settings.

#include "core/math.h"

#include <cmath>
#include <optional>
#include <string>

namespace play {

struct ScreenSettings {
    std::string gameDir;                         // the install
    int windowWidth = 1280, windowHeight = 720;  // pixels
    // A screen wider than this (width over height; 0: none) keeps the menus
    // and the HUD to its centred part this wide (gfx::Device::setAreaAspect)
    // and widens the race's lens to the rest (game::CameraLens::widening).
    float layoutAspect = 0.0f;
    // The width the menus and the HUD lay out in (pixels): the window's, or
    // its centred part `layoutAspect` wide.
    float layoutWidth() const {
        const float w = float(windowWidth), h = float(windowHeight);
        return layoutAspect > 0.0f && w > h * layoutAspect ? std::round(h * layoutAspect) : w;
    }
    std::string uiWindow;       // a window to show instead of the race's HUD (viewer)
    bool uiAnchored = false;    // the window's 4:3 layout kept to the screen edges (not the game's stretch)
    bool uiScaledText = false;  // text stretched with the layout, not at its own size
    bool kph = false;           // the HUD's speed in km/h (default mph, as the game)
    int hudColour = -1;         // a [DialColour] of cardefs.txt; -1 the car record's own
    // The car record's own (a career car's chosen dials), when it has them.
    bool hudOwnColours = false;
    float hudPanel[3] = {0, 0, 0}, hudText[3] = {1, 1, 1};
    std::string records;    // lap records in the game's format (SAVE/HS/USERDATA); empty: none
    bool debugHud = false;  // the viewer's own HUD instead of the game's
    // The game's widescreen option (its lenses: the race cameras', the menus'
    // 3D views'). On, as the user's game has it, until the options are read.
    bool widescreen = true;
    // Free roam over all of Angel City: from the race's world to the city's,
    // whose map is the same way up wherever the drive starts.
    std::optional<core::Mat4> city;
    bool trackMap = true;    // the GAME page's TRACK MAP: off hides the HUD's map
    bool driverAids = true;  // DRIVER AID INFO: the HUD's brake and bend hints
    // The player's crew's name (the profile's) for the results' TEAM column;
    // empty: the game text's "Player's crew".
    std::string crewName;
    // A network race: its results rows are filled the session's way.
    bool network = false;
};

} // namespace play
