// Which folder holds the user's files: the one asked for, a portable one
// next to the executable, or the system's (platform.h, settingsFolder).

#include "platform/platform.h"

#include "core/folders.h"

#include <filesystem>
#include <system_error>

namespace platform {

namespace fs = std::filesystem;

namespace {

std::string& chosen() {
    static std::string folder;
    return folder;
}

std::string withSeparator(const fs::path& p) {
    std::string s = p.string();
    if (!s.empty() && s.back() != '/' && s.back() != '\\') s += static_cast<char>(fs::path::preferred_separator);
    return s;
}

// Builds before 2026-11-28 kept everything one level deeper, in
// <system folder>/Engstrom/ (an organisation and an app folder of the same
// name). Moves what is there up, where nothing of that name is yet, once.
void moveFromOldFolder(const fs::path& folder) {
    const fs::path old = folder / "Engstrom";
    std::error_code ec;
    if (!fs::is_directory(old, ec)) return;
    for (const fs::directory_entry& entry : fs::directory_iterator(old, ec)) {
        const fs::path to = folder / entry.path().filename();
        std::error_code exists;
        if (!fs::exists(to, exists)) fs::rename(entry.path(), to, ec);
    }
    fs::remove(old, ec);  // only when it is empty now
}

} // namespace

std::string target() {
    return ENGSTROM_TARGET_NAME;
}

void useSettingsFolder(const std::string& folder) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    chosen() = withSeparator(core::absolutePath(folder));
}

std::string settingsFolder() {
    if (!chosen().empty()) return chosen();
    // Portable: a `user` folder made next to the executable keeps everything there.
    std::error_code ec;
    const std::string exe = executableFolder();
    if (!exe.empty() && fs::is_directory(fs::path(exe) / "user", ec)) {
        chosen() = withSeparator(fs::path(exe) / "user");
        return chosen();
    }
    const std::string folder = defaultSettingsFolder();
    if (folder.empty()) return folder;
    moveFromOldFolder(folder);
    chosen() = folder;
    return chosen();
}

} // namespace platform
