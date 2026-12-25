#include "profile_store.h"

#include "assets/frontend/high_scores.h"
#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "platform/platform.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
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
    // The original game's saves, read only: its own folder on Windows; on
    // the other systems a copy of it the player put in Engstrom's user
    // folder (game-saves/; docs/port/building.md, "Where Engstrom keeps its files").
    if (const char* appData = std::getenv("APPDATA")) return fs::path(appData) / "THQ" / "Juiced" / "SAVE";
    const std::string user = platform::settingsFolder();
    return user.empty() ? fs::path() : fs::path(user) / "game-saves";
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
    if (!ec) return true;
    // Some file systems (a console's SD card) will not rename onto a file
    // that exists: the old one aside first, back again if the new one
    // cannot take its place.
    const fs::path old = path.string() + ".old";
    std::error_code ignored;
    fs::remove(old, ignored);
    fs::rename(path, old, ec);
    if (ec) return false;
    fs::rename(temporary, path, ec);
    if (ec) {
        fs::rename(old, path, ignored);
        return false;
    }
    fs::remove(old, ignored);
    return true;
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
    const std::vector<std::string> hide = hidden();
    const auto isHidden = [&](const std::string& name) {
        return std::find(hide.begin(), hide.end(), core::toLower(name)) != hide.end();
    };
    for (const auto& [name, folder] : scan(ownFolder())) {
        if (!known(name)) out.push_back({name, folder, true});
    }
    if (!gameSaves().empty()) {
        for (const auto& [name, folder] : scan(gameSaves())) {
            if (!known(name) && !isHidden(name)) out.push_back({name, folder, false});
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

bool ProfileStore::exists(const std::string& name) const {
    return !name.empty() && find(name).has_value();
}

std::vector<std::string> ProfileStore::hidden() const {
    // profiles\hidden.toml: the game's profiles deleted in Engstrom.
    std::vector<std::string> out;
    const auto data = core::GameFiles::readFile((ownFolder() / "hidden.toml").string());
    if (!data) return out;
    try {
        const toml::table t = core::parseConfig({data->begin(), data->end()}, "hidden.toml");
        if (const toml::node* list = t.get("hidden")) {
            for (const std::string& n : core::configList(*list)) out.push_back(core::toLower(n));
        }
    } catch (const std::exception& e) {
        core::logWarning(std::string("profiles: ") + e.what());
    }
    return out;
}

bool ProfileStore::setHidden(const std::vector<std::string>& names) {
    std::string text =
        "# The original game's profiles deleted in Engstrom: left out of its list\n"
        "# (their files in the game's save folder are untouched).\nhidden = [";
    for (size_t i = 0; i < names.size(); ++i) text += (i ? ", \"" : "\"") + names[i] + "\"";
    text += "]\n";
    std::error_code ec;
    fs::create_directories(ownFolder(), ec);
    return !ec && writeFile(ownFolder() / "hidden.toml", {text.begin(), text.end()});
}

bool ProfileStore::create(const NewProfile& profile, const assets::ArcadeSave& arcade) {
    // Names are the keyboard's letters and digits (the crew's spaces too),
    // so they are safe in a folder's name and in TOML strings.
    const fs::path folder = ownFolder() / assets::profileFolderName(profile.name);
    std::error_code ec;
    if (fs::exists(folder, ec)) core::removeFolder(folder);
    fs::create_directories(folder, ec);
    if (ec) {
        core::logWarning("profile " + profile.name + ": cannot make " + folder.string());
        return false;
    }
    std::map<std::string, std::vector<uint8_t>> sections = {
        {"ArcadeUnlock.sav", assets::writeArcadeSave(arcade)},
        {"UIHelp.sav", std::vector<uint8_t>(assets::kUiHelpSize, 0)},
    };
    if (!profile.career.empty()) sections["CMSGlobal.sav"] = profile.career;
    sections["settings.dat"] = assets::newProfileSettings(profile.crew, profile.logo, profile.kph);
    if (!writeFile(folder / "USERDATA", assets::writeProfileName(profile.name)) ||
        !writeFile(folder / "juicey.dat", assets::writeSaveSet(sections))) {
        core::logWarning("profile " + profile.name + ": cannot write " + folder.string());
        return false;
    }
    core::logInfo("profile " + profile.name + ": made in " + folder.string());
    return true;
}

bool ProfileStore::remove(const std::string& name) {
    const auto profile = find(name);
    if (!profile) return false;
    if (profile->own) {
        // Only ever a folder of Engstrom's own.
        if (profile->folder.parent_path() != ownFolder()) return false;
        if (!core::removeFolder(profile->folder)) {
            core::logWarning("profile " + name + ": cannot delete " + profile->folder.string());
            return false;
        }
        core::logInfo("profile " + name + ": Engstrom's copy deleted");
    }
    // The game's profile of the name (the copy's source, or the profile
    // itself): hidden from the list, its files untouched.
    bool inGame = false;
    if (!gameSaves().empty()) {
        for (const auto& [n, folder] : scan(gameSaves())) inGame = inGame || core::toLower(n) == core::toLower(name);
    }
    if (inGame) {
        std::vector<std::string> hide = hidden();
        if (std::find(hide.begin(), hide.end(), core::toLower(name)) == hide.end()) hide.push_back(core::toLower(name));
        if (!setHidden(hide)) return false;
        core::logInfo("profile " + name + ": the game's hidden in Engstrom (its files untouched)");
    }
    return true;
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

ProfileStore::Crew ProfileStore::crew(const std::string& name) const {
    Crew out;
    if (const auto sections = read(name)) {
        const auto it = sections->find("settings.dat");
        if (it != sections->end() && it->second.size() >= 0x60 + 15) {
            const uint8_t* d = it->second.data();
            const char* text = reinterpret_cast<const char*>(d + 0x60);
            out.name = core::latin1ToUtf8(core::fixedText(text, 15));
            out.logo = int(d[0x20] | d[0x21] << 8 | d[0x22] << 16 | uint32_t(d[0x23]) << 24);
            if (!out.name.empty()) return out;
        }
    }
    const auto profile = find(name);
    if (!profile) return out;
    const auto text = core::GameFiles::readFile((profile->folder / "profile.toml").string());
    if (!text) return out;
    try {
        const toml::table t = core::parseConfig({text->begin(), text->end()}, "profile.toml");
        out.name = t["crew"].value_or(std::string());
        out.logo = t["logo"].value_or(-1);
    } catch (const std::exception&) {
    }
    return out;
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
    if (carId == 0) {
        // A car with no place in the game's table (a modding tool's): the
        // record file keeps a place, so none is written for it yet.
        core::logInfo("lap records: " + car + " has no place in car-table.toml: not saved");
        return false;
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
    if (!writeSection(name, "ArcadeUnlock.sav", assets::writeArcadeSave(save))) return false;
    core::logInfo("profile " + name + ": arcade progress saved");
    return true;
}

std::optional<std::vector<uint8_t>> ProfileStore::readCareer(const std::string& name) const {
    const auto sections = read(name);
    if (!sections) return std::nullopt;
    const auto career = sections->find("CMSGlobal.sav");
    if (career == sections->end()) return std::nullopt;
    return career->second;
}

bool ProfileStore::writeCareer(const std::string& name, const std::vector<uint8_t>& section) {
    if (!writeSection(name, "CMSGlobal.sav", section)) return false;
    core::logInfo("profile " + name + ": career saved");
    return true;
}

bool ProfileStore::writeToolSection(const std::string& name, const std::string& section,
                                    const std::vector<uint8_t>& entry) {
    if (section.rfind("J1CustomCars", 0) != 0) return false;
    return writeSection(name, section, entry);
}

std::optional<std::vector<uint8_t>> ProfileStore::settings(const std::string& name) const {
    const auto sections = read(name);
    if (!sections) return std::nullopt;
    const auto it = sections->find("settings.dat");
    if (it == sections->end() || it->second.size() < assets::kSettingsSize) return std::nullopt;
    return it->second;
}

bool ProfileStore::writeSettings(const std::string& name, const std::vector<uint8_t>& section) {
    if (!writeSection(name, "settings.dat", section)) return false;
    core::logInfo("profile " + name + ": options saved");
    return true;
}

namespace {
constexpr size_t kSchemeAt = 0x245, kSchemeSize = 0x44;
} // namespace

// A profile Engstrom made keeps its scheme in profile.toml (no settings.dat
// yet): crew-scheme = the 17 values.
static std::optional<std::vector<uint8_t>> ownScheme(const std::filesystem::path& folder) {
    const auto text = core::GameFiles::readFile((folder / "profile.toml").string());
    if (!text) return std::nullopt;
    try {
        const toml::table t = core::parseConfig({text->begin(), text->end()}, "profile.toml");
        const toml::array* a = t["crew-scheme"].as_array();
        if (!a || a->size() != kSchemeSize / 4) return std::nullopt;
        std::vector<uint8_t> bytes;
        for (const toml::node& n : *a) {
            const uint32_t v = uint32_t(n.value_or(int64_t(0)));
            for (int k = 0; k < 4; ++k) bytes.push_back(uint8_t(v >> (8 * k)));
        }
        return bytes;
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<std::vector<uint8_t>> ProfileStore::crewScheme(const std::string& name) const {
    const auto sections = read(name);
    if (!sections) return std::nullopt;
    const auto it = sections->find("settings.dat");
    if (it == sections->end() || it->second.size() < kSchemeAt + kSchemeSize) {
        const auto profile = find(name);
        return profile ? ownScheme(profile->folder) : std::nullopt;
    }
    return std::vector<uint8_t>(it->second.begin() + long(kSchemeAt),
                                it->second.begin() + long(kSchemeAt + kSchemeSize));
}

bool ProfileStore::writeCrewScheme(const std::string& name, const std::vector<uint8_t>& scheme) {
    const auto sections = read(name);
    if (!sections || scheme.size() != kSchemeSize) return false;
    const auto it = sections->find("settings.dat");
    if (it == sections->end() || it->second.size() < kSchemeAt + kSchemeSize) {
        // Engstrom's own profile: into its profile.toml.
        const auto profile = find(name);
        if (!profile) return false;
        const std::filesystem::path file = profile->folder / "profile.toml";
        const auto old = core::GameFiles::readFile(file.string());
        std::string text = old ? std::string(old->begin(), old->end()) : std::string();
        std::string kept;
        for (size_t at = 0; at < text.size();) {
            const size_t end = text.find('\n', at);
            const std::string row = text.substr(at, end == std::string::npos ? std::string::npos : end - at + 1);
            if (row.rfind("crew-scheme", 0) != 0) kept += row;
            at = end == std::string::npos ? text.size() : end + 1;
        }
        if (!kept.empty() && kept.back() != '\n') kept += '\n';
        kept += "crew-scheme = [";
        for (size_t i = 0; i + 3 < scheme.size(); i += 4) {
            const uint32_t v = uint32_t(scheme[i]) | uint32_t(scheme[i + 1]) << 8 | uint32_t(scheme[i + 2]) << 16 |
                               uint32_t(scheme[i + 3]) << 24;
            kept += (i ? ", " : "") + std::to_string(v);
        }
        kept += "]  # the crew car scheme (settings.dat's 0x44 bytes at 0x245)\n";
        if (!writeFile(file, {kept.begin(), kept.end()})) return false;
        core::logInfo("profile " + name + ": crew scheme saved");
        return true;
    }
    std::vector<uint8_t> settings = it->second;
    std::copy(scheme.begin(), scheme.end(), settings.begin() + long(kSchemeAt));
    if (!writeSection(name, "settings.dat", settings)) return false;
    core::logInfo("profile " + name + ": crew scheme saved");
    return true;
}

std::optional<std::filesystem::path> ProfileStore::ownCopy(const std::string& name) {
    const auto profile = find(name);
    if (!profile) return std::nullopt;
    if (profile->own) return profile->folder;
    // The game's folder copied the first time (its USERDATA and juicey.dat
    // as they are), never the game's own written.
    const fs::path folder = ownFolder() / profile->folder.filename();
    std::error_code ec;
    fs::create_directories(folder, ec);
    const auto userData = core::GameFiles::readFile((profile->folder / "USERDATA").string());
    const auto saves = core::GameFiles::readFile((profile->folder / "juicey.dat").string());
    if (ec || !userData || !saves || !writeFile(folder / "USERDATA", *userData) ||
        !writeFile(folder / "juicey.dat", *saves)) {
        core::logWarning("profile " + name + ": cannot make Engstrom's copy in " + folder.string());
        return std::nullopt;
    }
    core::logInfo("profile " + name + ": Engstrom's copy made in " + folder.string());
    return folder;
}

bool ProfileStore::writeSection(const std::string& name, const std::string& section, const std::vector<uint8_t>& data) {
    auto sections = read(name);
    if (!sections) return false;
    const auto folder = ownCopy(name);
    if (!folder) return false;
    (*sections)[section] = data;
    if (!writeFile(*folder / "juicey.dat", assets::writeSaveSet(*sections))) {
        core::logWarning("profile " + name + ": cannot write " + (*folder / "juicey.dat").string());
        return false;
    }
    return true;
}

std::optional<ProfileStore::Sections> ProfileStore::readOwn(const std::string& name) const {
    const auto profile = find(name);
    if (!profile) return std::nullopt;
    // Only Engstrom's copy has one; none yet: no sections.
    if (!profile->own) return Sections{};
    const fs::path file = profile->folder / "engstrom.dat";
    std::error_code ec;
    if (!fs::exists(file, ec)) return Sections{};
    const auto data = core::GameFiles::readFile(file.string());
    try {
        if (data) return assets::parseSaveSet(*data);
    } catch (const std::exception& e) {
        core::logWarning("profile " + name + ": engstrom.dat: " + e.what());
    }
    return Sections{};
}

bool ProfileStore::writeOwn(const std::string& name, const std::string& section, const std::vector<uint8_t>& data) {
    auto sections = readOwn(name);
    if (!sections) return false;
    const auto folder = ownCopy(name);
    if (!folder) return false;
    // A file there that does not check out is set aside, not written over
    // (its other sections would be lost): engstrom.dat.unreadable.
    const fs::path file = *folder / "engstrom.dat";
    std::error_code ec;
    if (sections->empty() && fs::exists(file, ec)) {
        fs::rename(file, *folder / "engstrom.dat.unreadable", ec);
        if (ec) {
            core::logWarning("profile " + name + ": engstrom.dat cannot be read nor set aside; not written");
            return false;
        }
        core::logWarning("profile " + name + ": engstrom.dat could not be read; kept as engstrom.dat.unreadable");
    }
    (*sections)[section] = data;
    if (!writeFile(*folder / "engstrom.dat", assets::writeSaveSet(*sections))) {
        core::logWarning("profile " + name + ": cannot write " + (*folder / "engstrom.dat").string());
        return false;
    }
    return true;
}

std::optional<std::vector<uint8_t>> ProfileStore::readGhost(const std::string& name, int race) const {
    const auto profile = find(name);
    if (!profile || !profile->own) return std::nullopt;
    const fs::path file = profile->folder / "ghosts" / (std::to_string(race) + ".ghost");
    std::error_code ec;
    if (!fs::exists(file, ec)) return std::nullopt;
    return core::GameFiles::readFile(file.string());
}

bool ProfileStore::writeGhost(const std::string& name, int race, const std::vector<uint8_t>& run) {
    const auto copy = ownCopy(name);
    if (!copy) return false;
    const fs::path folder = *copy / "ghosts";
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (!ec && writeFile(folder / (std::to_string(race) + ".ghost"), run)) return true;
    core::logWarning("profile " + name + ": cannot write a ghost in " + folder.string());
    return false;
}

} // namespace engstrom
