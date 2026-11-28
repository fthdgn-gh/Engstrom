#include "core/folders.h"

#include <system_error>
#include <vector>

namespace core {

namespace fs = std::filesystem;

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
