#include "core/zip_tree.h"

#include "core/log.h"
#include "core/text.h"
#include "core/zip.h"

#include <unordered_map>
#include <utility>
#include <vector>

namespace core {

namespace {

// A file of the zip, unpacked as it is read. Going back in a deflated one
// starts it again: files are read in order, all but the odd seek.
class ZipFile final : public storage::File {
public:
    ZipFile(const std::string& zipPath, const ZipEntry& entry) : reader_(zipPath, entry) {}
    // `zipSize`: the zip's when its list was read.
    bool start(uint64_t zipSize, std::string* error) {
        if (reader_.zipSize() == zipSize) return reader_.start(error);
        if (error) *error = "the zip is gone or not the one it was";
        return false;
    }
    uint64_t size() const override { return reader_.entry().size; }
    bool readAt(uint64_t offset, void* out, size_t size) override {
        if (offset > this->size() || size > this->size() - offset) return false;
        std::string error;
        if (reader_.seek(offset, &error) && reader_.read(out, size, &error)) return true;
        logWarning("mods: " + error);
        return false;
    }

private:
    ZipEntryReader reader_;
};

class ZipTree final : public storage::Tree {
public:
    // `top`: the folder of the zip the tree is of ("" or ending in '/').
    ZipTree(std::string zipPath, uint64_t zipSize, const std::vector<ZipEntry>& entries, const std::string& top)
        : zipPath_(std::move(zipPath)), zipSize_(zipSize) {
        nodes_[""];
        for (const ZipEntry& e : entries) {
            if (e.name.size() <= top.size()) continue;
            const std::string path = e.name.substr(top.size());
            // Its folders, which a zip need not list, then the file.
            size_t start = 0;
            for (size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', start)) {
                add(path, start, slash);
                start = slash + 1;
            }
            if (start < path.size()) {
                Node& file = add(path, start, path.size());
                file.folder = false;
                file.entry = e;
            }
        }
    }

    bool ignoresCase() const override { return true; }

    storage::Kind kind(const std::string& relative) const override {
        const Node* n = find(relative);
        return !n ? storage::Kind::None : n->folder ? storage::Kind::Folder : storage::Kind::File;
    }

    std::unique_ptr<storage::File> open(const std::string& relative) const override {
        const Node* n = find(relative);
        if (!n || n->folder) return nullptr;
        auto file = std::make_unique<ZipFile>(zipPath_, n->entry);
        std::string error;
        if (file->start(zipSize_, &error)) return file;
        logWarning("mods: " + zipPath_ + ": " + error);
        return nullptr;
    }

    std::vector<std::string> list(const std::string& relative) const override {
        const Node* n = find(relative);
        return n ? n->names : std::vector<std::string>();
    }

private:
    struct Node {
        bool folder = true;
        ZipEntry entry;                  // (a file)
        std::vector<std::string> names;  // (a folder) what is in it
    };

    // The node of path[0, end), a folder until told otherwise, named in the
    // folder it is in: path[0, start).
    Node& add(const std::string& path, size_t start, size_t end) {
        if (nodes_.try_emplace(toLower(path.substr(0, end))).second) {
            nodes_[toLower(path.substr(0, start == 0 ? 0 : start - 1))].names.push_back(
                path.substr(start, end - start));
        }
        return nodes_[toLower(path.substr(0, end))];
    }

    const Node* find(const std::string& relative) const {
        const auto it = nodes_.find(toLower(relative));
        return it == nodes_.end() ? nullptr : &it->second;
    }

    std::string zipPath_;
    uint64_t zipSize_;
    std::unordered_map<std::string, Node> nodes_;  // by path, lower case, no '/' at its end
};

// The folder the mod.toml is in: "" the top, "<folder>/" the only one there
// is, or nothing.
bool findTop(const std::vector<ZipEntry>& entries, std::string& top) {
    std::string only;
    bool one = true;
    for (const ZipEntry& e : entries) {
        if (toLower(e.name) == "mod.toml") {
            top.clear();
            return true;
        }
        const size_t slash = e.name.find('/');
        const std::string first = slash == std::string::npos ? std::string() : e.name.substr(0, slash + 1);
        if (only.empty()) only = first;
        if (first.empty() || toLower(first) != toLower(only)) one = false;
    }
    if (!one) return false;
    for (const ZipEntry& e : entries) {
        if (toLower(e.name) == toLower(only) + "mod.toml") {
            top = only;
            return true;
        }
    }
    return false;
}

} // namespace

std::shared_ptr<storage::Tree> openZippedMod(const std::string& zipPath, std::string* error) {
    std::vector<ZipEntry> entries;
    uint64_t zipSize = 0;
    if (!readZipList(zipPath, ZipLimits{}, entries, error, &zipSize)) return nullptr;
    std::string top;
    if (!findTop(entries, top)) {
        if (error) *error = "the zip holds no mod.toml";
        return nullptr;
    }
    return std::make_shared<ZipTree>(zipPath, zipSize, entries, top);
}

} // namespace core
