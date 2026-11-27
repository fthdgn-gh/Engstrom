#include "settings_file.h"

#include "core/byte_reader.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdlib>
#include <filesystem>
#include <fstream>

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

std::optional<assets::ArcadeSave> readGameArcadeSave(const std::string& name) {
    namespace fs = std::filesystem;
    const char* appData = std::getenv("APPDATA");
    if (!appData) return std::nullopt;
    const fs::path saves = fs::path(appData) / "THQ" / "Juiced" / "SAVE";
    std::error_code ec;
    if (!fs::is_directory(saves, ec)) return std::nullopt;
    // A profile is a folder whose name starts with P; its USERDATA names it.
    std::vector<std::pair<std::string, fs::path>> profiles;
    for (const auto& entry : fs::directory_iterator(saves, ec)) {
        const std::string folder = entry.path().filename().string();
        if (!entry.is_directory() || folder.empty() || (folder[0] != 'P' && folder[0] != 'p')) continue;
        const auto userData = core::GameFiles::readFile((entry.path() / "USERDATA").string());
        if (!userData) continue;
        profiles.emplace_back(assets::parseProfileName(*userData), entry.path());
    }
    const fs::path* folder = nullptr;
    for (const auto& [profile, path] : profiles) {
        if (!name.empty() && core::toLower(profile) == core::toLower(name)) folder = &path;
    }
    if (name.empty() && profiles.size() == 1) folder = &profiles[0].second;
    if (!folder) {
        if (!profiles.empty()) {
            core::logInfo("profiles: " + std::to_string(profiles.size()) +
                          " in the game's saves; [game] profile names the one to read");
        }
        return std::nullopt;
    }
    const auto data = core::GameFiles::readFile((*folder / "juicey.dat").string());
    if (!data) return std::nullopt;
    try {
        const auto sections = assets::parseSaveSet(*data);
        const auto arcade = sections.find("ArcadeUnlock.sav");
        if (arcade == sections.end()) return std::nullopt;
        return assets::parseArcadeSave(arcade->second);
    } catch (const std::exception& e) {
        core::logWarning("profile " + folder->filename().string() + ": " + e.what());
        return std::nullopt;
    }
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
    if (fresh) *fresh = true;
    if (game::applyGameGraphics(gameRegCf1(), options)) core::logInfo("options: the graphics from the game's reg.cf1");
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
