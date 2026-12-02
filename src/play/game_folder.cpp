#include "play/game_folder.h"

#include "core/folders.h"
#include "core/log.h"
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
    return core::absolutePath(fs::path(folder)).string();
}

// What a candidate folder holds: "" when it holds Juiced (scripts.dat).
std::string verdict(const std::string& folder) {
    if (folder.empty()) return "not set";
    std::error_code ec;
    if (!fs::is_directory(fs::path(folder), ec)) return "no such folder";
    if (!fs::exists(fs::path(folder) / "scripts.dat", ec)) return "no scripts.dat in it";
    return {};
}

// What to do, by platform: the consoles' own places, else the desktop's.
std::vector<std::string> whatToDo() {
    const std::vector<std::string> hints = platform::gameFolderHints();
    if (!hints.empty()) {
        return {
            "Copy every file and folder of your Juiced install (scripts.dat, ui.dat, the audio, cars, movies "
            "and tracks folders and the rest) into " +
                hints.front() + ", then start Engstrom again.",
            "Engstrom contains no game data: you need your own copy of Juiced."};
    }
    return {"Put Engstrom's files into your Juiced folder (the one with scripts.dat in it) and start it from there,",
            "or start Engstrom once with --game and that folder, e.g.   engstrom --game \"C:\\Games\\Juiced\"   "
            "(it is remembered after that).",
            "Engstrom contains no game data: you need your own copy of Juiced installed. "
            "The README's \"Playing\" section has the details."};
}

// The install found lacks files Engstrom reads (a copy cut short).
void checkComplete(const std::string& folder, const char* where) {
    std::vector<std::string> missing;
    std::error_code ec;
    for (const char* name : kArchives) {
        if (!fs::exists(fs::path(folder) / name, ec)) missing.push_back(name);
    }
    for (const char* name : kFolders) {
        if (!fs::is_directory(fs::path(folder) / name, ec)) missing.push_back(std::string(name) + " (folder)");
    }
    for (const char* name : kOptionalFolders) {
        if (!fs::is_directory(fs::path(folder) / name, ec))
            core::logWarning("game folder " + folder + " has no " + name + " folder: Engstrom goes on without it");
    }
    if (missing.empty()) return;
    Problem p;
    p.title = "Juiced's files are incomplete";
    std::string list;
    for (const std::string& m : missing) list += (list.empty() ? "" : ", ") + m;
    p.what = {"Engstrom found Juiced in " + folder + " (" + where + "), but these are missing there: " + list + "."};
    p.looked.push_back({where, folder, "missing: " + list});
    p.todo = whatToDo();
    p.todo.insert(p.todo.begin(),
                  "Copy the missing files from your Juiced install (or reinstall Juiced) into " + folder + ".");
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
            p.title = "Engstrom can't find Juiced";
            p.what = {"The folder given with --game does not hold Juiced (its scripts.dat)."};
            p.looked.push_back({"the folder you gave (--game)", folder, v});
            p.todo = whatToDo();
            throw ProblemError(std::move(p));
        }
        checkComplete(folder, "the folder you gave (--game)");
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
    std::vector<std::pair<std::string, std::string>> candidates = {
        {rememberedFolder, "the folder remembered from an earlier --game"},
        {executableFolder, "Engstrom's own folder"},
    };
    for (const std::string& hint : platform::gameFolderHints()) candidates.push_back({hint, "the system's place"});
#ifdef _WIN32
    candidates.push_back({registry.appPath, "the game's registry entry (App Paths)"});
    candidates.push_back({registry.installLocation, "the game's uninstall entry"});
#else
    (void)registry;
#endif
    Problem p;
    p.title = "Engstrom can't find Juiced";
    p.what = {
        "Engstrom needs the files of your own Juiced (PC) install, and none of the places it looks holds "
        "them (a folder with scripts.dat in it)."};
    for (const auto& [folder, where] : candidates) {
        const std::string v = searchNothing ? std::string("(not searched: testing)") : verdict(folder);
        if (v.empty()) {
            core::logInfo("game folder " + normal(folder) + " (" + where + ")");
            checkComplete(normal(folder), where.c_str());
            return normal(folder);
        }
        p.looked.push_back({where, folder.empty() ? std::string() : normal(folder), v});
        core::logInfo("game folder: " + (folder.empty() ? std::string("(none)") : folder) + " (" + where + "): " + v);
    }
    p.todo = whatToDo();
    throw ProblemError(std::move(p));
}

} // namespace play
