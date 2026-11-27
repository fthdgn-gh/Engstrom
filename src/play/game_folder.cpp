#include "play/game_folder.h"

#include "core/log.h"
#include "platform/platform.h"
#include "play/game_install.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace play {

namespace {

bool holdsJuiced(const std::string& folder) {
    std::error_code ec;
    return !folder.empty() && fs::exists(fs::path(folder) / "scripts.dat", ec);
}

std::string normal(const std::string& folder) {
    return fs::absolute(fs::path(folder)).lexically_normal().string();
}

} // namespace

std::string resolveGameFolder(const std::string& given, const std::string& executableFolder) {
    const std::string settings = platform::settingsFolder();
    const fs::path remembered = settings.empty() ? fs::path() : fs::path(settings) / "game-folder.txt";
    // A folder given is the player's word: it must hold the game.
    if (!given.empty()) {
        const std::string folder = normal(given);
        if (!holdsJuiced(folder)) throw std::runtime_error("no Juiced install in " + folder + " (no scripts.dat)");
        if (!remembered.empty()) {
            std::ofstream out(remembered);
            out << folder << "\n";
            if (out) core::logInfo("game folder " + folder + " remembered in " + remembered.string());
        }
        return folder;
    }
    // Else the first of these that holds the game: the one remembered,
    // Engstrom's own folder (put in the game's), the game's registry hints.
    std::string rememberedFolder;
    if (!remembered.empty()) {
        std::ifstream in(remembered);
        std::getline(in, rememberedFolder);
    }
    const GameRegistry registry = readGameRegistry();
    const std::pair<std::string, const char*> candidates[] = {
        {rememberedFolder, "remembered"},
        {executableFolder, "Engstrom's own folder"},
        {registry.appPath, "the game's registry (apppath)"},
        {registry.installLocation, "the game's uninstall entry"},
    };
    for (const auto& [folder, where] : candidates) {
        if (folder.empty()) continue;
        if (holdsJuiced(folder)) {
            core::logInfo("game folder " + normal(folder) + " (" + where + ")");
            return normal(folder);
        }
        core::logInfo("game folder: " + folder + " (" + where + ") holds no Juiced");
    }
    throw std::runtime_error(
        "no game folder: put Engstrom in the Juiced folder, or give the install once with --game DIR");
}

} // namespace play
