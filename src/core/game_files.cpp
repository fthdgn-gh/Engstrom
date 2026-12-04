#include "core/game_files.h"

#include "core/layers.h"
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
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

std::vector<GameFiles::ModFile> GameFiles::modFiles(const std::string& folder) {
    namespace fs = std::filesystem;
    std::vector<ModFile> out;
    for (const Mod& mod : layers().mods) {
        const std::string dir = findIgnoringCase(mod.folder, folder);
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

std::optional<std::vector<uint8_t>> GameFiles::modFile(const std::string& name, bool fromArchive) const {
    const auto& mods = layers().mods;
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        if (!fromArchive) {
            const std::string path = findIgnoringCase(mod->folder, name);
            if (!path.empty() && std::filesystem::is_regular_file(path)) return readFile(path);
            continue;
        }
        for (auto folder = archiveFolders_.rbegin(); folder != archiveFolders_.rend(); ++folder) {
            const std::string path = findIgnoringCase(mod->folder, *folder + "/" + name);
            if (!path.empty() && std::filesystem::is_regular_file(path)) return readFile(path);
        }
    }
    return std::nullopt;
}

bool GameFiles::contains(const std::string& name) const {
    if (!layers().mods.empty() && modFile(name, true)) return true;
    for (const auto& archive : archives_) {
        if (archive->contains(name)) return true;
    }
    return false;
}

std::optional<std::vector<uint8_t>> GameFiles::readConfig(const std::string& name) {
    const auto& l = layers();
    for (auto mod = l.mods.rbegin(); mod != l.mods.rend(); ++mod) {
        const std::string path = findIgnoringCase(mod->folder, "config/" + name);
        if (!path.empty()) return readFile(path);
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
    for (const Mod& mod : l.mods) add(mod.folder, mod.id + ": config/" + name);
    return out;
}

std::optional<std::vector<uint8_t>> GameFiles::read(const std::string& name) {
    if (!layers().mods.empty()) {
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
    const auto& mods = layers().mods;
    for (auto mod = mods.rbegin(); mod != mods.rend(); ++mod) {
        const std::string path = findIgnoringCase(mod->folder, relativePath);
        if (!path.empty() && std::filesystem::is_regular_file(path)) return path;
    }
    return findLoose(relativePath);
}

std::optional<std::vector<uint8_t>> GameFiles::readLoose(const std::string& relativePath) const {
    if (!layers().mods.empty()) {
        if (auto data = modFile(relativePath, false)) return data;
    }
    const auto path = findLoose(relativePath);
    return path ? readFile(*path) : std::nullopt;
}

} // namespace core
