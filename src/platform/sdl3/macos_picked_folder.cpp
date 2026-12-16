// macOS's folder dialog for the game's folder (macos_picked_folder.h).
//
// SDL_ShowOpenFolderDialog with Engstrom's window opens an NSOpenPanel as a
// sheet; its answer comes on the main thread while the error screen polls
// its events. The path chosen is kept in picked-folder.txt in the user's
// folder (platform::settingsFolder) and tried first at the next start.

#include "macos_picked_folder.h"

#include "core/log.h"
#include "platform/platform.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <fstream>

namespace {

std::atomic<int> state{0};  // as macos_picked::pickState
std::string defaultLocation;  // where the dialog opens: the folder chosen before (kept while it is up)

std::string keptPath() {
    const std::string settings = platform::settingsFolder();
    return settings.empty() ? std::string() : settings + "picked-folder.txt";
}

void SDLCALL chosen(void*, const char* const* files, int) {
    if (!files) {
        core::logWarning(std::string("folder dialog: ") + SDL_GetError());
        state = 2;
        return;
    }
    if (!files[0]) {  // closed without one
        state = 2;
        return;
    }
    const std::string path = keptPath();
    std::ofstream out(path);
    out << files[0] << "\n";
    out.close();
    if (path.empty() || !out) {
        core::logWarning(std::string("picked folder ") + files[0] + ": not kept (" + path + ")");
        state = 2;
        return;
    }
    core::logInfo(std::string("picked folder: ") + files[0]);
    state = 1;
}

} // namespace

namespace platform::macos_picked {

std::string folder(bool& readable) {
    readable = true;
    const std::string path = keptPath();
    if (path.empty()) return {};
    std::ifstream in(path);
    std::string folder;
    std::getline(in, folder);
    return folder;
}

void forget() {
    const std::string path = keptPath();
    if (!path.empty() && SDL_RemovePath(path.c_str())) core::logInfo("picked folder forgotten: --game given");
}

void pick() {
    bool readable = true;
    defaultLocation = folder(readable);
    SDL_Window* window = nullptr;
    int count = 0;
    if (SDL_Window** windows = SDL_GetWindows(&count)) {
        if (count > 0) window = windows[0];
        SDL_free(windows);
    }
    state = 0;
    SDL_ShowOpenFolderDialog(chosen, nullptr, window, defaultLocation.empty() ? nullptr : defaultLocation.c_str(), false);
}

int pickState() {
    return state;
}

} // namespace platform::macos_picked
