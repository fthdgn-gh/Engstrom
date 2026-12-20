#include "core/folders.h"

#if defined(__vita__)
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#endif

#include <cstdio>
#include <string>
#include <system_error>
#include <vector>

namespace core {

namespace fs = std::filesystem;

namespace {

#if defined(__vita__)
// A system call's error, as its code (SCE_ERROR_ERRNO_*: 0x8001xxxx).
// 0x80010016: a folder deeper than the Vita allows, 10 below the device
// (seen 2026-12-20: ux0:a/b/c/d/e/f/g/h/i/j made, its subfolder refused).
std::string vitaError(int code) {
    if (unsigned(code) == 0x80010016u) return "the Vita allows 10 folder levels at most";
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", unsigned(code));
    return text;
}

// The system's word on a path: a folder, a file or not there.
enum class Kind { None, File, Folder };
Kind kindOf(const fs::path& path) {
    SceIoStat st{};
    if (sceIoGetstat(path.string().c_str(), &st) < 0) return Kind::None;
    return SCE_S_ISDIR(st.st_mode) ? Kind::Folder : Kind::File;
}
#endif

} // namespace

fs::path absolutePath(const fs::path& path) {
    // A device name: letters and digits up to a colon, before any separator
    // (Windows' "C:" is a root name std::filesystem knows already).
    const std::string text = path.generic_string();
    const size_t colon = text.find(':');
    if (colon != std::string::npos && colon > 0 && text.find('/') > colon) return path.lexically_normal();
    std::error_code error;
    const fs::path absolute = fs::absolute(path, error);
    return (error ? path : absolute).lexically_normal();
}

bool removeFolder(const fs::path& folder) {
#if defined(__vita__)
    const Kind kind = kindOf(folder);
    if (kind == Kind::None) return true;
    if (kind == Kind::File) return sceIoRemove(folder.string().c_str()) >= 0;
    // Its names read first, the listing closed, then each removed.
    std::vector<std::string> names;
    const SceUID dir = sceIoDopen(folder.string().c_str());
    if (dir >= 0) {
        SceIoDirent entry{};
        while (sceIoDread(dir, &entry) > 0) {
            const std::string name = entry.d_name;
            if (name != "." && name != "..") names.push_back(name);
            entry = {};
        }
        sceIoDclose(dir);
    }
    for (const std::string& name : names) removeFolder(folder / name);
    sceIoRmdir(folder.string().c_str());
    return kindOf(folder) == Kind::None;
#else
    std::error_code error;
    if (fs::is_directory(fs::symlink_status(folder, error))) {
        std::vector<fs::path> children;
        for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            children.push_back(it->path());
        }
        for (const fs::path& child : children) removeFolder(child);
    }
    fs::remove(folder, error);
    return !fs::exists(fs::symlink_status(folder, error));
#endif
}

bool isFolder(const fs::path& path) {
#if defined(__vita__)
    return kindOf(path) == Kind::Folder;
#else
    std::error_code error;
    return fs::is_directory(path, error);
#endif
}

bool makeFolders(const fs::path& folder, std::string* why) {
    if (folder.empty() || isFolder(folder)) return true;
    const fs::path parent = folder.parent_path();
    // (A device's root, "ux0:", is its own parent's end.)
    if (!parent.empty() && parent != folder && !makeFolders(parent, why)) return false;
#if defined(__vita__)
    const int result = sceIoMkdir(folder.string().c_str(), 0777);
    if (result >= 0 || isFolder(folder)) return true;
    if (why) *why = folder.generic_string() + " (" + vitaError(result) + ")";
    return false;
#else
    std::error_code error;
    fs::create_directory(folder, error);
    if (isFolder(folder)) return true;
    if (why) *why = folder.generic_string() + " (" + (error ? error.message() : std::string("not made")) + ")";
    return false;
#endif
}

} // namespace core
