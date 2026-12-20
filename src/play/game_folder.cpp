#include "play/game_folder.h"

#include "core/folders.h"
#include "core/log.h"
#include "core/storage.h"
#include "platform/platform.h"
#include "play/game_install.h"
#include "play/problem.h"

#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace play {

namespace {

// What Engstrom reads from the install: the archives and folders it cannot
// do without, and those it can (no movies, no sound: logged only).
const char* const kArchives[] = {"scripts.dat", "ui.dat",      "textures.dat", "mesh.dat",
                                 "models.dat",  "effects.dat", "carmesh.dat",  "cartextures.dat"};
const char* const kFolders[] = {"cars", "tracks"};
const char* const kOptionalFolders[] = {"audio", "movies"};

std::string normal(const std::string& folder) {
    if (core::storage::inTree(folder)) return folder;  // (a platform's own place: not on the file system)
    return core::absolutePath(fs::path(folder)).string();
}

// `name` in `folder`.
std::string below(const std::string& folder, const std::string& name) {
    return !folder.empty() && (folder.back() == '/' || folder.back() == '\\') ? folder + name : folder + "/" + name;
}

// True if `folder` has the archive `name`, or its folder (an install
// unpacked by the modding tools: docs/formats/dat-archive.md).
bool hasArchive(const std::string& folder, const std::string& name) {
    if (core::storage::kind(below(folder, name)) != core::storage::Kind::None) return true;
    return core::storage::isFolder(below(folder, name.substr(0, name.size() - 4)));
}

// What a candidate folder holds: a verdict's id, "" when it holds Juiced
// (scripts.dat, or its folder).
std::string verdict(const std::string& folder) {
    if (folder.empty()) return "verdict_not_set";
    if (!core::storage::isFolder(folder)) return "verdict_no_folder";
    if (!hasArchive(folder, "scripts.dat")) return "verdict_no_scripts";
    return {};
}

// A phone: the system's picker and a place of the system's for the files
// (Android, iOS). No command line there, and Engstrom's own folder is
// inside the app, out of the player's reach.
bool isPhone() {
    return platform::canPickGameFolder() && !platform::gameFolderHints().empty();
}

// What to do, by platform: a phone's (choose the folder, or copy), the
// consoles' own places, else the desktop's.
std::vector<Message> whatToDo() {
    const std::vector<std::string> hints = platform::gameFolderHints();
    if (isPhone()) {
        return {Message::text("todo_pick"),
                Message::text("todo_phone_copy", {Message::plain(platform::gameFolderShown())}),
                Message::text("todo_console_own")};
    }
    if (!hints.empty()) {
        return {Message::text("todo_console_copy", {Message::plain(platform::gameFolderShown())}),
                Message::text("todo_console_own")};
    }
    std::vector<Message> todo = {
        Message::text("todo_desktop_put"),
        Message::text("todo_desktop_game", {Message::text("example_command", {Message::text("example_folder")})})};
    // A desktop with the system's folder dialog (macOS).
    if (platform::canPickGameFolder()) todo.push_back(Message::text("todo_desktop_pick"));
    todo.push_back(Message::text("todo_desktop_own"));
    return todo;
}

// The install found lacks files Engstrom reads (a copy cut short).
void checkComplete(const std::string& folder, const char* where) {
    std::vector<Message> missing;
    std::string logged;
    for (const char* name : kArchives) {
        if (hasArchive(folder, name)) continue;
        missing.push_back(Message::plain(name));
        logged += std::string(logged.empty() ? "" : ", ") + name;
    }
    for (const char* name : kFolders) {
        if (core::storage::isFolder(below(folder, name))) continue;
        missing.push_back(Message::text("folder_name", {Message::plain(name)}));
        logged += std::string(logged.empty() ? "" : ", ") + name + "/";
    }
    for (const char* name : kOptionalFolders) {
        if (!core::storage::isFolder(below(folder, name)))
            core::logWarning("game folder " + folder + " has no " + name + " folder: Engstrom goes on without it");
    }
    if (missing.empty()) return;
    core::logInfo("game folder " + folder + " lacks " + logged);
    Problem p;
    p.title = Message::text("title_incomplete");
    p.what = {Message::text("what_incomplete", {Message::plain(folder), Message::list(missing)})};
    p.looked.push_back({Message::text(where), folder, Message::text("verdict_missing", {Message::list(missing)})});
    p.todo = whatToDo();
    p.todo.insert(p.todo.begin(), Message::text("todo_copy_missing", {Message::plain(folder)}));
    p.chooseFolder = platform::canPickGameFolder();
    throw ProblemError(std::move(p));
}

} // namespace

std::string resolveGameFolder(const std::string& given, const std::string& executableFolder, bool searchNothing) {
    const std::string settings = platform::settingsFolder();
    const fs::path remembered = settings.empty() ? fs::path() : fs::path(settings) / "game-folder.txt";
    // A folder given is the player's word: it must hold the game.
    if (!given.empty()) {
        const std::string folder = normal(given);
        if (const std::string v = verdict(folder); !v.empty()) {
            Problem p;
            p.title = Message::text("title_not_found");
            p.what = {Message::text("what_given")};
            p.looked.push_back({Message::text("place_given"), folder, Message::text(v)});
            p.todo = whatToDo();
            throw ProblemError(std::move(p));
        }
        checkComplete(folder, "place_given");
        platform::forgetPickedGameFolder();  // (tried first, it would hide this one from now on)
        if (!remembered.empty()) {
            std::ofstream out(remembered);
            out << folder << "\n";
            if (out) core::logInfo("game folder " + folder + " remembered in " + remembered.string());
        }
        return folder;
    }
    // Else the first of these that holds the game: the one remembered,
    // Engstrom's own folder (put in the game's), the system's places for it
    // (the PS5's /data/engstrom...), the game's registry hints.
    std::string rememberedFolder;
    if (!remembered.empty()) {
        std::ifstream in(remembered);
        std::getline(in, rememberedFolder);
    }
    const GameRegistry registry = readGameRegistry();
    std::vector<std::pair<std::string, const char*>> candidates;
    // The folder chosen with the system's picker (Android, iOS, macOS) first.
    bool pickedReadable = true;
    if (platform::canPickGameFolder()) {
        candidates.push_back({platform::pickedGameFolder(pickedReadable), "place_picked"});
    }
    // The folder of an earlier --game (only a command line gives one), and
    // Engstrom's own (not a phone's: inside the app).
    if (platform::hasCommandLine()) candidates.push_back({rememberedFolder, "place_remembered"});
    if (!isPhone()) candidates.push_back({executableFolder, "place_own"});
    for (const std::string& hint : platform::gameFolderHints()) candidates.push_back({hint, "place_system"});
#ifdef _WIN32
    candidates.push_back({registry.appPath, "place_registry"});
    candidates.push_back({registry.installLocation, "place_uninstall"});
#else
    (void)registry;
#endif
    Problem p;
    p.title = Message::text("title_not_found");
    p.what = {Message::text("what_searched")};
    for (const auto& [folder, where] : candidates) {
        const bool lost = std::string(where) == "place_picked" && !pickedReadable;
        const std::string v = searchNothing ? std::string("verdict_testing")
                              : lost        ? "verdict_no_access"
                                            : verdict(folder);
        if (v.empty()) {
            core::logInfo("game folder " + normal(folder) + " (" + where + ")");
            checkComplete(normal(folder), where);
            return normal(folder);
        }
        p.looked.push_back({Message::text(where), folder.empty() ? std::string() : normal(folder), Message::text(v)});
        core::logInfo("game folder: " + (folder.empty() ? std::string("(none)") : folder) + " (" + where + "): " + v);
    }
    p.todo = whatToDo();
    p.chooseFolder = platform::canPickGameFolder();
    throw ProblemError(std::move(p));
}

} // namespace play
