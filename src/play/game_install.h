#pragma once

// What the original game's installer and JuicedConfig.exe leave in the
// Windows registry (docs/formats/startup.md, "Settings"): read only, and
// only as hints (the game folder, the first run's language and display).
// Elsewhere than Windows there is none: every field stays unset.

#include <string>

namespace play {

struct GameRegistry {
    std::string appPath;          // HKCU Software\THQ\Juiced apppath: the install folder
    std::string installLocation;  // the uninstall entry's InstallLocation (the same, from the installer)
    int language = -1;            // language: the install's language index
    int width = 0, height = 0;    // RezWidth, RezHeight
    int windowed = -1;            // Windowed: 0 full screen, 1 a window
    int widescreen = -1;          // widescreen: 0 / 1
};

GameRegistry readGameRegistry();

} // namespace play
