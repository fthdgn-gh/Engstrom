#include "play/game_folder.h"

#include "core/log.h"
#include "platform/platform.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace play {

std::string resolveGameFolder(const std::string& given) {
    const std::string settings = platform::settingsFolder();
    const fs::path remembered = settings.empty() ? fs::path() : fs::path(settings) / "game-folder.txt";
    std::string folder = given;
    if (folder.empty() && !remembered.empty()) {
        std::ifstream in(remembered);
        std::getline(in, folder);
    }
    if (folder.empty()) throw std::runtime_error("no game folder: give the Juiced install once with --game DIR");
    folder = fs::absolute(fs::path(folder)).lexically_normal().string();
    if (!fs::exists(fs::path(folder) / "scripts.dat")) {
        throw std::runtime_error("no Juiced install in " + folder + " (no scripts.dat)");
    }
    if (!given.empty() && !remembered.empty()) {
        std::ofstream out(remembered);
        out << folder << "\n";
        if (out) core::logInfo("game folder " + folder + " remembered in " + remembered.string());
    }
    return folder;
}

} // namespace play
