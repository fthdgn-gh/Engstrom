#include "core/layers.h"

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

std::string findIgnoringCase(const std::string& base, const std::string& relativePath) {
    fs::path path = base;
    std::error_code ec;
    size_t start = 0;
    while (start <= relativePath.size()) {
        size_t end = relativePath.find_first_of("/\\", start);
        if (end == std::string::npos) end = relativePath.size();
        const std::string part = relativePath.substr(start, end - start);
        start = end + 1;
        if (part.empty()) continue;
        if (fs::exists(path / part, ec)) {
            path /= part;  // exact match (and the only kind on case-insensitive systems)
            continue;
        }
        const std::string wanted = toLower(part);
        bool found = false;
        for (fs::directory_iterator it(path, ec), endIt; !ec && it != endIt; it.increment(ec)) {
            if (toLower(it->path().filename().string()) == wanted) {
                path = it->path();
                found = true;
                break;
            }
        }
        if (!found) return {};
    }
    return path.string();
}

bool parseModManifest(const std::string& text, Mod& mod) {
    std::istringstream in(text);
    for (std::string raw; std::getline(in, raw);) {
        const std::string line = trim(raw.substr(0, raw.find('#')));
        if (line.empty() || line.front() == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) return false;
        const std::string key = trim(line.substr(0, eq));
        std::string value = trim(line.substr(eq + 1));
        if (!value.empty() && value.front() == '[') {  // a list of strings on one line
            if (value.back() != ']') return false;
            std::vector<std::string> list;
            std::istringstream items(value.substr(1, value.size() - 2));
            for (std::string item; std::getline(items, item, ',');) {
                item = trim(item);
                if (item.size() >= 2 && item.front() == '"' && item.back() == '"')
                    item = item.substr(1, item.size() - 2);
                if (!item.empty()) list.push_back(item);
            }
            if (key == "requires")
            mod.
                requires
            = list;
            if (key == "conflicts") mod.conflicts = list;
            continue;
        }
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }
        if (key == "id") mod.id = value;
        if (key == "name") mod.name = value;
        if (key == "version") mod.version = value;
        if (key == "author") mod.author = value;
        if (key == "description") mod.description = value;
    }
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
            for (const std::string& need : mods[i].requires) {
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
        for (const std::string& need : mods[i].requires) {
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
        mod.folder = fs::absolute(folder, ec).string();
        mod.id = folder.filename().string();
        const fs::path manifest = folder / "mod.toml";
        if (fs::exists(manifest, ec) && !parseModManifest(readText(manifest), mod)) {
            warn(manifest.string() + ": a line it cannot read; the mod is left out");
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
