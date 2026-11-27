#include "settings_file.h"

#include "profile_store.h"

#include "core/byte_reader.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

namespace engstrom {

namespace {

std::filesystem::path settingsPath(const std::string& folder) {
    return std::filesystem::path(folder) / "settings.toml";
}

// The game's own graphics settings, where the game keeps them (Windows).
std::string gameRegCf1() {
    const char* appData = std::getenv("APPDATA");
    if (!appData) return {};
    const auto data =
        core::GameFiles::readFile((std::filesystem::path(appData) / "THQ" / "Juiced" / "reg.cf1").string());
    return data ? std::string(data->begin(), data->end()) : std::string();
}

} // namespace

int gameLanguageSetting() {
#ifdef _WIN32
    DWORD value = 0, size = sizeof value;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\THQ\\Juiced", L"language", RRF_RT_REG_DWORD, nullptr, &value,
                     &size) == ERROR_SUCCESS)
        return int(value);
#endif
    return -1;
}

game::Options loadOptions(const std::string& settingsFolder, bool* fresh) {
    const std::filesystem::path path = settingsPath(settingsFolder);
    if (const auto data = core::GameFiles::readFile(path.string())) {
        try {
            return game::parseOptions(std::string(data->begin(), data->end()), path.string());
        } catch (const core::ParseError& e) {
            core::logWarning(std::string(e.what()) + "; the default options");
            return {};
        }
    }
    game::Options options;
    bool fromProfile = false;
    if (game::applyGameGraphics(gameRegCf1(), options)) core::logInfo("options: the graphics from the game's reg.cf1");
    // The rest from the game's profile (the only one, on a first run).
    if (const auto sections = ProfileStore(settingsFolder).read("")) {
        const auto settings = sections->find("settings.dat");
        if (settings != sections->end() && game::applyGameSettings(settings->second, options)) {
            core::logInfo("options: the rest from the game's profile");
            fromProfile = true;
        }
    }
    if (fresh) *fresh = !fromProfile;
    saveOptions(settingsFolder, options);
    return options;
}

bool saveOptions(const std::string& settingsFolder, const game::Options& options) {
    const std::filesystem::path path = settingsPath(settingsFolder);
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    out << game::writeOptions(options);
    if (!out) {
        core::logWarning("cannot write " + path.string());
        return false;
    }
    return true;
}

} // namespace engstrom
