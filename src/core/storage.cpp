#include "core/storage.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <utility>

namespace core::storage {

namespace fs = std::filesystem;

namespace {

// A file on the file system.
class DiskFile final : public File {
public:
    explicit DiskFile(const std::string& path) : in_(path, std::ios::binary) {
        if (!in_) return;
        in_.seekg(0, std::ios::end);
        size_ = uint64_t(in_.tellg());
    }
    bool good() const { return bool(in_); }
    uint64_t size() const override { return size_; }
    bool readAt(uint64_t offset, void* out, size_t size) override {
        if (offset + size > size_) return false;
        in_.clear();
        in_.seekg(std::streamoff(offset));
        return bool(in_.read(static_cast<char*>(out), std::streamsize(size)));
    }

private:
    std::ifstream in_;
    uint64_t size_ = 0;
};

struct Mount {
    std::string root;  // without a trailing '/'
    std::shared_ptr<Tree> tree;
};

std::mutex& mountsLock() {
    static std::mutex m;
    return m;
}
std::vector<Mount>& mounts() {
    static std::vector<Mount> m;
    return m;
}

// The tree serving `path` and the path below it, if one does.
std::shared_ptr<Tree> treeOf(const std::string& path, std::string& relative) {
    const std::lock_guard<std::mutex> guard(mountsLock());
    for (const Mount& m : mounts()) {
        if (path.compare(0, m.root.size(), m.root) != 0) continue;
        if (path.size() == m.root.size()) {
            relative.clear();
            return m.tree;
        }
        if (path[m.root.size()] != '/') continue;
        relative = path.substr(m.root.size() + 1);
        // Tidy: no doubled, leading or trailing separators ("a//b/").
        std::string tidy;
        for (char c : relative) {
            if (c == '\\') c = '/';
            if (c == '/' && (tidy.empty() || tidy.back() == '/')) continue;
            tidy += c;
        }
        if (!tidy.empty() && tidy.back() == '/') tidy.pop_back();
        relative = std::move(tidy);
        return m.tree;
    }
    return nullptr;
}

} // namespace

void mount(const std::string& root, std::shared_ptr<Tree> tree) {
    std::string r = root;
    while (r.size() > 1 && r.back() == '/') r.pop_back();
    const std::lock_guard<std::mutex> guard(mountsLock());
    for (Mount& m : mounts()) {
        if (m.root == r) {
            m.tree = std::move(tree);
            return;
        }
    }
    mounts().push_back({r, std::move(tree)});
}

bool inTree(const std::string& path) {
    std::string relative;
    return treeOf(path, relative) != nullptr;
}

bool ignoresCase(const std::string& path) {
    std::string relative;
    if (const auto tree = treeOf(path, relative)) return tree->ignoresCase();
#if defined(_WIN32) || defined(__vita__)
    return true;
#else
    return false;
#endif
}

std::unique_ptr<File> open(const std::string& path) {
    std::string relative;
    if (const auto tree = treeOf(path, relative)) return tree->open(relative);
    auto file = std::make_unique<DiskFile>(path);
    if (!file->good()) return nullptr;
    return file;
}

std::optional<std::vector<uint8_t>> readAll(const std::string& path) {
    std::string relative;
    if (const auto tree = treeOf(path, relative)) {
        const auto file = tree->open(relative);
        if (!file) return std::nullopt;
        std::vector<uint8_t> out(size_t(file->size()));
        if (!out.empty() && !file->readAt(0, out.data(), out.size())) return std::nullopt;
        return out;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

Kind kind(const std::string& path) {
    std::string relative;
    if (const auto tree = treeOf(path, relative)) return tree->kind(relative);
    std::error_code ec;
    const fs::file_status status = fs::status(fs::path(path), ec);
    if (ec) return Kind::None;
    if (fs::is_directory(status)) return Kind::Folder;
    if (fs::is_regular_file(status)) return Kind::File;
    return Kind::None;
}

std::vector<std::string> list(const std::string& folder) {
    std::string relative;
    if (const auto tree = treeOf(folder, relative)) return tree->list(relative);
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(folder), ec), end; !ec && it != end; it.increment(ec)) {
        names.push_back(it->path().filename().string());
    }
    return names;
}

} // namespace core::storage
