#include "core/game_files.h"

#include "core/layers.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>

namespace core {

GameFiles::GameFiles(std::string installDir) : installDir_(std::move(installDir)) {
    if (!installDir_.empty() && installDir_.back() != '/' && installDir_.back() != '\\') {
        installDir_ += '/';
    }
}

std::optional<std::vector<uint8_t>> GameFiles::readFile(const std::string& path) {
    return storage::readAll(path);
}

std::vector<GameFiles::ModFile> GameFiles::modFiles(const std::string& folder) {
    namespace fs = std::filesystem;
    std::vector<ModFile> out;
    for (const Mod& mod : layers().mods) {
        std::string dir;
        for (const std::string& f : mod.folders()) {
            if (const std::string d = findIgnoringCase(f, folder); !d.empty()) dir = d;  // a choice's wins
        }
        std::error_code ec;
        if (dir.empty() || !fs::is_directory(dir, ec)) continue;
        std::vector<ModFile> files;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_regular_file(ec)) files.push_back({mod.id, it->path().filename().string(), it->path().string()});
        }
        std::sort(files.begin(), files.end(),
                  [](const ModFile& a, const ModFile& b) { return toLower(a.name) < toLower(b.name); });
        out.insert(out.end(), files.begin(), files.end());
    }
    return out;
}

namespace {

// The archive at `path`, opened once for the whole run.
std::shared_ptr<DatArchive> archiveAt(const std::string& path) {
    static std::mutex lock;
    static std::map<std::string, std::shared_ptr<DatArchive>> opened;
    const std::lock_guard<std::mutex> guard(lock);
    std::shared_ptr<DatArchive>& archive = opened[path];
    if (!archive) archive = std::make_shared<DatArchive>(path);
    return archive;
}

} // namespace

void GameFiles::mount(const std::string& archive) {
    mount(archive, nullptr);
}

void GameFiles::mount(const std::string& archive, std::shared_ptr<const ArchiveContents> contents) {
    const auto path = findLoose(archive);
    archives_.push_back(archiveAt(path ? *path : installDir_ + archive));
    contents_.push_back(std::move(contents));
    std::string folder = archive;
    if (folder.size() > 4 && toLower(folder.substr(folder.size() - 4)) == ".dat") folder.resize(folder.size() - 4);
    archiveFolders_.push_back(folder);
}

const std::vector<Mod>& GameFiles::mods() const {
    static const std::vector<Mod> none;
    return ignoreMods_ ? none : layers().mods;
}

std::optional<std::vector<uint8_t>> GameFiles::modFile(const std::string& name, bool fromArchive) const {
    const auto& mods = this->mods();
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        const std::vector<std::string> folders = mod->folders();
        for (auto base = folders.rbegin(); base != folders.rend(); ++base) {
            if (!fromArchive) {
                const std::string path = findIgnoringCase(*base, name);
                if (!path.empty() && storage::isFile(path)) return readFile(path);
                continue;
            }
            for (auto folder = archiveFolders_.rbegin(); folder != archiveFolders_.rend(); ++folder) {
                const std::string path = findIgnoringCase(*base, *folder + "/" + name);
                if (!path.empty() && storage::isFile(path)) return readFile(path);
            }
        }
    }
    return std::nullopt;
}

bool GameFiles::contains(const std::string& name) const {
    if (!mods().empty() && modFile(name, true)) return true;
    for (const auto& archive : archives_) {
        if (archive->contains(name)) return true;
    }
    return false;
}

std::optional<std::vector<uint8_t>> GameFiles::readConfig(const std::string& name) {
    const auto& l = layers();
    for (auto mod = l.mods.rbegin(); mod != l.mods.rend(); ++mod) {
        const std::vector<std::string> folders = mod->folders();
        for (auto base = folders.rbegin(); base != folders.rend(); ++base) {
            const std::string path = findIgnoringCase(*base, "config/" + name);
            if (!path.empty()) return readFile(path);
        }
    }
    const std::string path = findIgnoringCase(l.portDir.empty() ? "." : l.portDir, "config/" + name);
    return path.empty() ? std::nullopt : readFile(path);
}

std::vector<GameFiles::ConfigText> GameFiles::readConfigLayers(const std::string& name) {
    std::vector<ConfigText> out;
    const auto add = [&](const std::string& folder, const std::string& label) {
        const std::string path = findIgnoringCase(folder, "config/" + name);
        if (path.empty()) return;
        if (auto data = readFile(path)) out.push_back({std::string(data->begin(), data->end()), label});
    };
    const auto& l = layers();
    add(l.portDir.empty() ? "." : l.portDir, "config/" + name);
    for (const Mod& mod : l.mods) {
        for (const std::string& f : mod.folders())
            add(f, mod.id + ": " + (f == mod.folder ? "" : "(option) ") + "config/" + name);
    }
    return out;
}

std::optional<std::vector<uint8_t>> GameFiles::read(const std::string& name) {
    if (!mods().empty()) {
        if (auto data = modFile(name, true)) return data;
    }
    for (size_t i = archives_.size(); i-- > 0;) {
        if (contents_[i]) {
            const auto found = contents_[i]->find(datNameHash(name));
            if (found != contents_[i]->end()) return found->second;
        } else if (auto data = archives_[i]->read(name)) {
            return data;
        }
    }
    return std::nullopt;
}

std::shared_ptr<const ArchiveContents> GameFiles::readAhead(const std::string& archive) const {
    try {
        const auto path = findLoose(archive);
        return std::make_shared<const ArchiveContents>(archiveAt(path ? *path : installDir_ + archive)->readAll());
    } catch (const std::exception&) {
        return nullptr;  // (mount reports it)
    }
}

std::optional<std::string> GameFiles::findLoose(const std::string& relativePath) const {
    const std::string path = findIgnoringCase(installDir_, relativePath);
    return path.empty() ? std::nullopt : std::optional<std::string>(path);
}

std::optional<std::string> GameFiles::findLayered(const std::string& relativePath) const {
    const auto& mods = this->mods();
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        const std::vector<std::string> folders = mod->folders();
        for (auto base = folders.rbegin(); base != folders.rend(); ++base) {
            const std::string path = findIgnoringCase(*base, relativePath);
            if (!path.empty() && storage::isFile(path)) return path;
        }
    }
    return findLoose(relativePath);
}

std::optional<std::vector<uint8_t>> GameFiles::readLoose(const std::string& relativePath) const {
    if (!mods().empty()) {
        if (auto data = modFile(relativePath, false)) return data;
    }
    const auto path = findLoose(relativePath);
    return path ? readFile(*path) : std::nullopt;
}

} // namespace core
