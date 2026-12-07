#include "android_files.h"

#include "core/log.h"

#include <SDL3/SDL.h>

#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>

namespace platform::android_files {

namespace {

// The list in the APK: a first line naming the build, then one line per
// file, "<digest> <path>", the path relative to the assets' root.
constexpr const char* kList = "engstrom-files.txt";

std::string withSlash(const char* path) {
    if (!path || !*path) return {};
    std::string folder = path;
    if (folder.back() != '/') folder += '/';
    return folder;
}

// An asset (a path relative to the APK's assets) or a file, whole.
bool load(const std::string& path, std::string& out) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) return false;
    out.assign(static_cast<const char*>(data), size);
    SDL_free(data);
    return true;
}

bool copyAll(const std::string& folder, const std::string& list) {
    // Whatever an older APK left goes first.
    std::error_code ec;
    std::filesystem::remove_all(folder, ec);
    std::istringstream lines(list);
    std::string line;
    std::getline(lines, line);  // the build
    int files = 0;
    while (std::getline(lines, line)) {
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string path = line.substr(space + 1);
        std::string data;
        if (!load(path, data)) {
            core::logError("android: no " + path + " in the APK: " + SDL_GetError());
            return false;
        }
        const std::string to = folder + path;
        SDL_CreateDirectory(std::filesystem::path(to).parent_path().string().c_str());
        if (!SDL_SaveFile(to.c_str(), data.data(), data.size())) {
            core::logError("android: cannot write " + to + ": " + SDL_GetError());
            return false;
        }
        ++files;
    }
    // The list last: a copy cut short is made again next time.
    if (!SDL_SaveFile((folder + kList).c_str(), list.data(), list.size())) return false;
    core::logInfo("android: " + std::to_string(files) + " files copied out of the APK into " + folder);
    return true;
}

} // namespace

std::string userFolder() {
    const std::string folder = withSlash(SDL_GetAndroidExternalStoragePath());
    if (!folder.empty()) SDL_CreateDirectory(folder.c_str());
    return folder;
}

std::string programFolder() {
    static const std::string folder = [] {
        const std::string internal = withSlash(SDL_GetAndroidInternalStoragePath());
        if (internal.empty()) return std::string();
        const std::string to = internal + "program/";
        std::string list, copied;
        if (!load(kList, list)) {
            core::logError(std::string("android: no ") + kList + " in the APK: " + SDL_GetError());
            return std::string();
        }
        if (load(to + kList, copied) && copied == list) return to;
        return copyAll(to, list) ? to : std::string();
    }();
    return folder;
}

} // namespace platform::android_files
