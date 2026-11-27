#include "profile_store.h"

#include "assets/frontend/high_scores.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>

namespace engstrom {

namespace {

namespace fs = std::filesystem;

constexpr size_t kMostProfiles = 11;

// A save folder's profiles: folders whose names start with P, each named
// by its USERDATA, in name order.
std::vector<std::pair<std::string, fs::path>> scan(const fs::path& saves) {
    std::vector<std::pair<std::string, fs::path>> out;
    std::error_code ec;
    if (!fs::is_directory(saves, ec)) return out;
    std::vector<fs::path> folders;
    for (const auto& entry : fs::directory_iterator(saves, ec)) {
        const std::string folder = entry.path().filename().string();
        if (entry.is_directory() && !folder.empty() && (folder[0] == 'P' || folder[0] == 'p'))
            folders.push_back(entry.path());
    }
    std::sort(folders.begin(), folders.end());
    for (const fs::path& folder : folders) {
        const auto userData = core::GameFiles::readFile((folder / "USERDATA").string());
        if (userData) out.emplace_back(assets::parseProfileName(*userData), folder);
    }
    return out;
}

fs::path gameSaves() {
    const char* appData = std::getenv("APPDATA");
    return appData ? fs::path(appData) / "THQ" / "Juiced" / "SAVE" : fs::path();
}

bool writeFile(const fs::path& path, const std::vector<uint8_t>& data) {
    // Whole or not at all: a new file, then put in the old one's place.
    const fs::path temporary = path.string() + ".new";
    {
        std::ofstream out(temporary, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(temporary, path, ec);
    return !ec;
}

} // namespace

ProfileStore::ProfileStore(std::string settingsFolder) : settingsFolder_(std::move(settingsFolder)) {}

fs::path ProfileStore::ownFolder() const {
    return fs::path(settingsFolder_) / "profiles";
}

std::vector<ProfileStore::Profile> ProfileStore::profiles() const {
    std::vector<Profile> out;
    const auto known = [&](const std::string& name) {
        return std::any_of(out.begin(), out.end(),
                           [&](const Profile& p) { return core::toLower(p.name) == core::toLower(name); });
    };
    for (const auto& [name, folder] : scan(ownFolder())) {
        if (!known(name)) out.push_back({name, folder, true});
    }
    if (!gameSaves().empty()) {
        for (const auto& [name, folder] : scan(gameSaves())) {
            if (!known(name)) out.push_back({name, folder, false});
        }
    }
    std::sort(out.begin(), out.end(),
              [](const Profile& a, const Profile& b) { return a.folder.filename() < b.folder.filename(); });
    if (out.size() > kMostProfiles) out.resize(kMostProfiles);
    return out;
}

std::vector<std::string> ProfileStore::names() const {
    std::vector<std::string> out;
    for (const Profile& p : profiles()) out.push_back(p.name);
    return out;
}

std::optional<ProfileStore::Profile> ProfileStore::find(const std::string& name) const {
    const std::vector<Profile> all = profiles();
    if (name.empty()) {
        if (all.size() == 1) return all[0];
        if (!all.empty()) {
            core::logInfo("profiles: " + std::to_string(all.size()) + "; [game] profile names the one to read");
        }
        return std::nullopt;
    }
    for (const Profile& p : all) {
        if (core::toLower(p.name) == core::toLower(name)) return p;
    }
    return std::nullopt;
}

std::optional<ProfileStore::Sections> ProfileStore::read(const std::string& name) const {
    const auto profile = find(name);
    if (!profile) return std::nullopt;
    const auto data = core::GameFiles::readFile((profile->folder / "juicey.dat").string());
    if (!data) return std::nullopt;
    try {
        return assets::parseSaveSet(*data);
    } catch (const std::exception& e) {
        core::logWarning("profile " + profile->folder.filename().string() + ": " + e.what());
        return std::nullopt;
    }
}

std::optional<assets::ArcadeSave> ProfileStore::readArcade(const std::string& name) const {
    const auto sections = read(name);
    if (!sections) return std::nullopt;
    const auto arcade = sections->find("ArcadeUnlock.sav");
    if (arcade == sections->end()) return std::nullopt;
    try {
        return assets::parseArcadeSave(arcade->second);
    } catch (const std::exception& e) {
        core::logWarning(std::string("profile: ") + e.what());
        return std::nullopt;
    }
}

std::string ProfileStore::recordsPath() const {
    const fs::path own = ownFolder() / "HS" / "USERDATA";
    std::error_code ec;
    if (fs::exists(own, ec)) return own.string();
    const fs::path game = gameSaves().empty() ? fs::path() : gameSaves() / "HS" / "USERDATA";
    return !game.empty() && fs::exists(game, ec) ? game.string() : std::string();
}

bool ProfileStore::submitRecord(const std::string& world, const std::string& car, float score,
                                const std::string& holder) {
    const std::vector<std::string> routes = assets::readRouteList();
    size_t slot = 0;
    for (size_t i = 1; i < routes.size(); ++i) {
        if (core::toLower(routes[i]) == core::toLower(world)) slot = i;
    }
    if (slot == 0) return false;
    std::vector<uint8_t> file;
    if (const std::string path = recordsPath(); !path.empty()) {
        if (auto data = core::GameFiles::readFile(path)) file = *data;
    }
    std::vector<assets::LapRecord> records;
    try {
        records = assets::parseHighScores(file);
    } catch (const std::exception&) {
        file = assets::emptyHighScores(routes);
        records = assets::parseHighScores(file);
    }
    const bool cruise = core::toLower(world).find("cruise") != std::string::npos;
    if (slot >= records.size() || !assets::beatsRecord(cruise, score, records[slot].time)) return false;
    int carId = 0;
    const std::vector<std::string> cars = assets::readNumberedList("car-table.toml");
    for (size_t i = 1; i < cars.size(); ++i) {
        if (core::toLower(cars[i]) == core::toLower(car)) carId = int(i);
    }
    assets::putHighScore(file, slot, holder.empty() ? "-" : holder, score, carId);
    const fs::path folder = ownFolder() / "HS";
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec || !writeFile(folder / "USERDATA", file)) {
        core::logWarning("lap records: cannot write " + (folder / "USERDATA").string());
        return false;
    }
    core::logInfo("lap records: " + world + " " + std::to_string(score) + " by " + holder + " saved");
    return true;
}

bool ProfileStore::writeArcade(const std::string& name, const assets::ArcadeSave& save) {
    const auto profile = find(name);
    if (!profile) return false;
    auto sections = read(name);
    if (!sections) return false;
    // Engstrom's copy: the game's folder copied the first time (its USERDATA
    // as it is), never the game's own written.
    fs::path folder = profile->folder;
    if (!profile->own) {
        folder = ownFolder() / profile->folder.filename();
        std::error_code ec;
        fs::create_directories(folder, ec);
        const auto userData = core::GameFiles::readFile((profile->folder / "USERDATA").string());
        if (ec || !userData || !writeFile(folder / "USERDATA", *userData)) {
            core::logWarning("profile " + name + ": cannot make Engstrom's copy in " + folder.string());
            return false;
        }
        core::logInfo("profile " + name + ": Engstrom's copy made in " + folder.string());
    }
    (*sections)["ArcadeUnlock.sav"] = assets::writeArcadeSave(save);
    if (!writeFile(folder / "juicey.dat", assets::writeSaveSet(*sections))) {
        core::logWarning("profile " + name + ": cannot write " + (folder / "juicey.dat").string());
        return false;
    }
    core::logInfo("profile " + name + ": arcade progress saved");
    return true;
}

} // namespace engstrom
