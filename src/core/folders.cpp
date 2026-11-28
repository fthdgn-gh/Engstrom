#include "core/folders.h"

#include <string>
#include <system_error>
#include <vector>

namespace core {

namespace fs = std::filesystem;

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
}

} // namespace core
