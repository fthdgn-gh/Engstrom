#include "core/layers.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <sstream>

namespace core {

namespace fs = std::filesystem;

namespace {

Layers& current() {
    static Layers l;
    return l;
}

std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return in ? std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) : std::string();
}

} // namespace

void setLayers(Layers layers) {
    current() = std::move(layers);
}

const Layers& layers() {
    return current();
}

namespace {

// The path's parts from `index` on, under `path`: the exact name first, then
// every other entry of the same name in another case (on a case-sensitive
// system "Audio" and "audio" can both be there; the file may be in either).
// Whether the target's file system ignores case itself (Windows', the
// Vita's memory card; a Mac's volume may not): a name not found as it is
// asked for is then not there, and its folder need not be listed (slow on a
// console's card, and a movie is looked for under seven extensions).
#if defined(_WIN32) || defined(__vita__)
constexpr bool kFilesIgnoreCase = true;
#else
constexpr bool kFilesIgnoreCase = false;
#endif

// (Through core::storage: the game's folder may be a tree a platform serves.)
bool findParts(const std::string& path, const std::vector<std::string>& parts, size_t index, std::string& out) {
    if (index == parts.size()) {
        out = path;
        return true;
    }
    const std::string& part = parts[index];
    const auto below = [&](const std::string& name) {
        return path.empty() || path.back() == '/' || path.back() == '\\' ? path + name : path + "/" + name;
    };
    if (storage::kind(below(part)) != storage::Kind::None && findParts(below(part), parts, index + 1, out)) return true;
    if (kFilesIgnoreCase && !storage::inTree(path)) return false;
    const std::string wanted = toLower(part);
    for (const std::string& name : storage::list(path)) {
        if (name != part && toLower(name) == wanted && findParts(below(name), parts, index + 1, out)) return true;
    }
    return false;
}

} // namespace

std::string findIgnoringCase(const std::string& base, const std::string& relativePath) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= relativePath.size()) {
        size_t end = relativePath.find_first_of("/\\", start);
        if (end == std::string::npos) end = relativePath.size();
        if (end > start) parts.push_back(relativePath.substr(start, end - start));
        start = end + 1;
    }
    std::string found;
    return findParts(base, parts, 0, found) ? found : std::string();
}

bool parseModManifest(const std::string& text, Mod& mod, std::string* error) {
    toml::table manifest;
    try {
        manifest = parseConfig(text, "mod.toml");
    } catch (const ParseError& e) {
        if (error) *error = e.what();
        return false;
    }
    const auto copyText = [&](const char* key, std::string& out) {
        if (const auto* value = manifest.get(key); value && !value->is_array() && !value->is_table())
            out = configText(*value);
    };
    const auto list = [&](const char* key, std::vector<std::string>& out) {
        if (const auto* value = manifest.get(key)) out = configList(*value);
    };
    copyText("id", mod.id);
    copyText("name", mod.name);
    copyText("version", mod.version);
    copyText("author", mod.author);
    copyText("description", mod.description);
    // clang-format off
    list("requires", mod.needs);
    // clang-format on
    list("conflicts", mod.conflicts);
    return true;
}

namespace {

// Leaves out mods whose requirements are missing or that conflict with one
// enabled before them, until none is left out.
void checkRequirements(std::vector<Mod>& mods, const std::function<void(const std::string&)>& warn) {
    const auto position = [&](const std::string& id) {
        for (size_t j = 0; j < mods.size(); ++j) {
            if (mods[j].id == id) return int(j);
        }
        return -1;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (size_t i = 0; i < mods.size() && !changed; ++i) {
            for (const std::string& need : mods[i].needs) {
                const int at = position(need);
                if (at < 0) {
                    warn(mods[i].id + " needs " + need + ", which is not enabled; it is left out");
                    mods.erase(mods.begin() + std::ptrdiff_t(i));
                    changed = true;
                    break;
                }
            }
            if (changed) break;
            for (const std::string& other : mods[i].conflicts) {
                const int at = position(other);
                if (at >= 0) {
                    const size_t gone = size_t(std::max(at, int(i)));  // the one loaded later goes
                    warn(mods[i].id + " conflicts with " + other + "; " + mods[gone].id + " is left out");
                    mods.erase(mods.begin() + std::ptrdiff_t(gone));
                    changed = true;
                    break;
                }
            }
        }
    }
    for (size_t i = 0; i < mods.size(); ++i) {
        for (const std::string& need : mods[i].needs) {
            if (position(need) > int(i)) warn(mods[i].id + " needs " + need + " loaded before it");
        }
    }
}

} // namespace

std::vector<Mod> findMods(const std::string& modsDir, std::vector<std::string>* warnings) {
    std::vector<Mod> out;
    const auto warn = [&](const std::string& w) {
        if (warnings) warnings->push_back(w);
    };
    std::error_code ec;
    if (!fs::is_directory(modsDir, ec)) return out;

    const auto load = [&](const fs::path& folder) {
        Mod mod;
        mod.folder = absolutePath(folder).string();
        mod.id = folder.filename().string();
        const fs::path manifest = folder / "mod.toml";
        std::string error;
        if (fs::exists(manifest, ec) && !parseModManifest(readText(manifest), mod, &error)) {
            warn(folder.string() + ": " + error + "; the mod is left out");
            return;
        }
        if (mod.name.empty()) mod.name = mod.id;
        out.push_back(mod);
    };

    const fs::path order = fs::path(modsDir) / "load-order.txt";
    if (fs::exists(order, ec)) {
        std::istringstream in(readText(order));
        for (std::string raw; std::getline(in, raw);) {
            const std::string entry = trim(raw.substr(0, raw.find('#')));
            if (entry.empty()) continue;
            const std::string folder = findIgnoringCase(modsDir, entry);
            if (folder.empty() || !fs::is_directory(folder, ec)) {
                warn("load-order.txt: no mod folder " + entry);
                continue;
            }
            load(folder);
        }
        checkRequirements(out, warn);
        return out;
    }

    // No load order: every mod, packs' too, by name.
    std::vector<fs::path> folders;
    for (fs::directory_iterator it(modsDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        if (fs::exists(it->path() / "mod.toml", ec)) {
            folders.push_back(it->path());
            continue;
        }
        for (fs::directory_iterator sub(it->path(), ec), subEnd; !ec && sub != subEnd; sub.increment(ec)) {
            if (sub->is_directory(ec) && fs::exists(sub->path() / "mod.toml", ec)) folders.push_back(sub->path());
        }
    }
    std::sort(folders.begin(), folders.end(), [](const fs::path& a, const fs::path& b) {
        return toLower(a.generic_string()) < toLower(b.generic_string());
    });
    for (const fs::path& f : folders) load(f);
    checkRequirements(out, warn);
    return out;
}

} // namespace core
