#include "settings_file.h"

#include "profile_store.h"

#include "core/byte_reader.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "platform/platform.h"
#include "play/game_install.h"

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
    return play::readGameRegistry().language;
}

namespace {

// The platform's own choices (config/defaults/<target>.toml, the settings
// file's form: the PS5's graphics at their highest, a console's controls):
// a first run's, and what a settings file leaves out.
game::Options platformDefaults() {
    game::Options options;
    for (const core::GameFiles::ConfigText& file :
         core::GameFiles::readConfigLayers("defaults/" + platform::target() + ".toml")) {
        try {
            options = game::parseOptions(file.text, file.source, options);
            core::logInfo("options: the platform's defaults (" + file.source + ")");
        } catch (const core::ParseError& e) {
            core::logWarning(e.what());
        }
    }
    return options;
}

} // namespace

game::Options loadOptions(const std::string& settingsFolder, bool* fresh) {
    const std::filesystem::path path = settingsPath(settingsFolder);
    game::Options options = platformDefaults();
    if (const auto data = core::GameFiles::readFile(path.string())) {
        try {
            return game::parseOptions(std::string(data->begin(), data->end()), path.string(), options);
        } catch (const core::ParseError& e) {
            core::logWarning(std::string(e.what()) + "; the default options");
            return options;
        }
    }
    // A first run: then what the original game had.
    bool fromProfile = false;
    if (game::applyGameGraphics(gameRegCf1(), options)) core::logInfo("options: the graphics from the game's reg.cf1");
    // The display as the game's JuicedConfig.exe left it (Windows registry).
    const play::GameRegistry registry = play::readGameRegistry();
    if (registry.width > 0 && registry.height > 0) {
        options.windowWidth = registry.width;
        options.windowHeight = registry.height;
        options.fullscreen = registry.windowed == 0;
        core::logInfo("options: the display from the game's registry");
    }
    if (registry.widescreen >= 0) options.widescreen = registry.widescreen != 0;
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
