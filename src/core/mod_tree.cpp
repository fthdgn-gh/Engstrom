#include "core/mod_tree.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/zip_tree.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

namespace core {

namespace fs = std::filesystem;

namespace {

// Deeper than this, folders are a mod's content (a guard against links
// that loop, and slow memory cards).
constexpr int kMaxDepth = 8;

std::string readText(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return in ? std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) : std::string();
}

// `text` as a TOML basic string: quotes, backslashes and control
// characters escaped.
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
            char escape[8];
            std::snprintf(escape, sizeof escape, "\\u%04x", unsigned(static_cast<unsigned char>(c)));
            out += escape;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

// The folders in `folder`, by name (case ignored).
std::vector<std::string> foldersIn(const std::string& folder) {
    std::vector<std::string> names;
    if (storage::inTree(folder)) {
        for (std::string& name : storage::list(folder)) {
            if (storage::isFolder(folder + "/" + name)) names.push_back(std::move(name));
        }
    } else {
        std::error_code ec;
        for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->is_directory(ec)) names.push_back(it->path().filename().string());
        }
    }
    std::sort(names.begin(), names.end(),
              [](const std::string& a, const std::string& b) { return toLower(a) < toLower(b); });
    return names;
}

// `folder`: absolute, or in a mod's zip being served; `name`: its own.
ModNode scanFolder(std::string folder, const std::string& name, const std::string& path, int depth) {
    ModNode node;
    node.path = path;
    node.name = name;
    if (!storage::isFile(folder + "/mod.toml") && storage::isFile(folder + "/" + kZippedMod)) {
        // The mod in its zip, served beside it from now on (not at the zip's
        // own path: the next scan must still find the zip there).
        const std::string zip = folder + "/" + kZippedMod;
        std::string error;
        if (std::shared_ptr<storage::Tree> tree = openZippedMod(zip, &error)) {
            folder += std::string("/@") + kZippedMod;
            storage::mount(folder, std::move(tree));
        } else {
            node.isMod = true;
            node.mod.folder = folder;
            node.mod.path = path;
            node.mod.id = node.mod.name = name;
            node.manifest = {ModProblem::Kind::Manifest, std::string(kZippedMod) + ": " + error};
            return node;
        }
    }
    if (const auto manifest = storage::readAll(folder + "/mod.toml")) {
        node.isMod = true;
        node.mod.folder = folder;
        node.mod.path = path;
        node.mod.id = node.name;
        std::string error;
        if (!parseModManifest({manifest->begin(), manifest->end()}, node.mod, &error)) {
            node.manifest = {ModProblem::Kind::Manifest, error};
        }
        if (node.mod.name.empty()) node.mod.name = node.mod.id;
        node.name = node.mod.name;
    }
    if (depth >= kMaxDepth) return node;
    // A mod's own mods are in its mods/ folder, as the user folder's are;
    // its other folders are its files. A folder with no mod.toml is a pack:
    // its subfolders are looked through.
    std::string inside = folder;
    std::string insidePath = path;
    if (node.isMod) {
        inside.clear();
        for (const std::string& sub : foldersIn(folder)) {
            if (toLower(sub) != "mods") continue;
            inside = folder + "/" + sub;
            insidePath = path + "/" + sub;
        }
        if (inside.empty()) return node;
    }
    for (const std::string& sub : foldersIn(inside)) {
        ModNode child = scanFolder(inside + "/" + sub, sub, insidePath + "/" + sub, depth + 1);
        if (child.isMod || !child.children.empty()) node.children.push_back(std::move(child));
    }
    return node;
}

void collectPaths(const std::vector<ModNode>& nodes, std::vector<std::string>& out) {
    for (const ModNode& n : nodes) {
        if (n.isMod) out.push_back(n.path);
        collectPaths(n.children, out);
    }
}

const ModNode* find(const std::vector<ModNode>& nodes, const std::string& wanted) {
    for (const ModNode& n : nodes) {
        if (toLower(n.path) == wanted) return &n;
        if (const ModNode* inside = find(n.children, wanted)) return inside;
    }
    return nullptr;
}

std::string normalised(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    while (!path.empty() && path.back() == '/') path.pop_back();
    while (!path.empty() && path.front() == '/') path.erase(path.begin());
    return toLower(path);
}

} // namespace

std::vector<ModNode> scanMods(const std::string& modsDir) {
    std::vector<ModNode> out;
    std::error_code ec;
    if (!fs::is_directory(modsDir, ec)) return out;
    std::string top = absolutePath(modsDir).generic_string();
    while (top.size() > 1 && top.back() == '/') top.pop_back();
    for (const std::string& name : foldersIn(top)) {
        ModNode node = scanFolder(top + "/" + name, name, name, 1);
        if (node.isMod || !node.children.empty()) out.push_back(std::move(node));
    }
    return out;
}

std::vector<std::string> modPaths(const std::vector<ModNode>& tree) {
    std::vector<std::string> out;
    collectPaths(tree, out);
    return out;
}

const ModNode* findModNode(const std::vector<ModNode>& tree, const std::string& path) {
    return find(tree, normalised(path));
}

std::optional<std::vector<LoadOrderEntry>> readLoadOrder(const std::string& modsDir, std::string* error) {
    const fs::path file = fs::path(modsDir) / "load-order.toml";
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) return std::nullopt;
    toml::table table;
    try {
        table = parseConfig(readText(file), "load-order.toml");
    } catch (const ParseError& e) {
        if (error) *error = e.what();
        return std::nullopt;
    }
    std::vector<LoadOrderEntry> out;
    if (const toml::array* mods = table["mod"].as_array()) {
        for (const toml::node& node : *mods) {
            const toml::table* t = node.as_table();
            if (!t) continue;
            LoadOrderEntry e;
            if (const toml::node* path = t->get("path")) e.path = trim(configText(*path));
            if (e.path.empty()) continue;
            e.enabled = (*t)["enabled"].value_or(true);
            if (const toml::table* options = (*t)["options"].as_table()) {
                for (const auto& [option, choice] : *options) {
                    if (choice.is_string()) e.choices[std::string(option.str())] = configText(choice);
                }
            }
            out.push_back(e);
        }
    }
    return out;
}

std::vector<LoadOrderEntry> loadOrder(const std::vector<ModNode>& tree,
                                      const std::optional<std::vector<LoadOrderEntry>>& file) {
    std::vector<LoadOrderEntry> out;
    std::vector<std::string> named;  // (normalised)
    if (file) {
        for (const LoadOrderEntry& e : *file) {
            const std::string key = normalised(e.path);
            if (std::find(named.begin(), named.end(), key) != named.end()) continue;
            const ModNode* node = find(tree, key);
            if (!node || !node->isMod) continue;  // gone, or a pack that is no mod
            named.push_back(key);
            out.push_back({node->path, e.enabled, false, e.choices});
        }
    }
    for (const std::string& path : modPaths(tree)) {
        if (std::find(named.begin(), named.end(), normalised(path)) != named.end()) continue;
        const ModNode* node = find(tree, normalised(path));
        out.push_back({path, !node->mod.experimental, file.has_value(), {}});
    }
    return packsFirst(out);
}

std::vector<LoadOrderEntry> packsFirst(const std::vector<LoadOrderEntry>& order) {
    const auto isPack = [&](size_t i) {
        for (const LoadOrderEntry& e : order) {
            if (modInside(order[i].path, e.path)) return true;
        }
        return false;
    };
    std::vector<LoadOrderEntry> out;
    std::vector<bool> done(order.size(), false);
    for (size_t i = 0; i < order.size(); ++i) {
        if (done[i] || isPack(i)) continue;
        // The mods it is inside not placed yet, outermost first, then it.
        std::vector<size_t> packs;
        for (size_t j = 0; j < order.size(); ++j) {
            if (!done[j] && modInside(order[j].path, order[i].path)) packs.push_back(j);
        }
        std::sort(packs.begin(), packs.end(),
                  [&](size_t a, size_t b) { return order[a].path.size() < order[b].path.size(); });
        for (size_t j : packs) {
            out.push_back(order[j]);
            done[j] = true;
        }
        out.push_back(order[i]);
        done[i] = true;
    }
    for (size_t i = 0; i < order.size(); ++i) {
        if (!done[i]) out.push_back(order[i]);
    }
    return out;
}

bool modInside(const std::string& outer, const std::string& inner) {
    const std::string o = normalised(outer), i = normalised(inner);
    return i.size() > o.size() + 1 && i.compare(0, o.size(), o) == 0 && i[o.size()] == '/';
}

std::vector<std::string> enabledPaths(const std::vector<LoadOrderEntry>& order) {
    std::vector<std::string> out;
    for (const LoadOrderEntry& e : order) {
        if (e.enabled) out.push_back(e.path);
    }
    return out;
}

bool writeLoadOrder(const std::string& modsDir, const std::vector<LoadOrderEntry>& order) {
    std::error_code ec;
    fs::create_directories(modsDir, ec);
    const fs::path file = fs::path(modsDir) / "load-order.toml";
    const fs::path temporary = fs::path(modsDir) / "load-order.toml.new";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << "# Engstrom's mods, first loaded first: a later mod wins. Written by the MODS screen.\n"
               "# A mod not listed here is new: it is switched on (unless experimental) and loads after these.\n";
        for (const LoadOrderEntry& e : order) {
            out << "\n[[mod]]\npath = " << quoted(e.path) << "\nenabled = " << (e.enabled ? "true" : "false") << "\n";
            if (!e.choices.empty()) {
                out << "options = {";
                const char* comma = " ";
                for (const auto& [option, choice] : e.choices) {
                    out << comma << quoted(option) << " = " << quoted(choice);
                    comma = ", ";
                }
                out << " }\n";
            }
        }
        if (!out) return false;
    }
    fs::rename(temporary, file, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return false;
    }
    return true;
}

const ModProblem* ModSet::problem(const std::string& path) const {
    const std::string wanted = normalised(path);
    for (const Left& l : leftOut) {
        if (normalised(l.path) == wanted) return &l.problem;
    }
    return nullptr;
}

ModSet resolveMods(const std::vector<ModNode>& tree, const std::vector<std::string>& wanted,
                   const std::string& running) {
    ModSet set;
    std::vector<std::string> seen;
    for (const std::string& entry : wanted) {
        const std::string key = normalised(entry);
        if (std::find(seen.begin(), seen.end(), key) != seen.end()) continue;  // listed twice: the first counts
        seen.push_back(key);
        const ModNode* node = find(tree, key);
        if (!node || !node->isMod) {
            set.warnings.push_back("load-order.toml: no mod " + entry);
            continue;
        }
        if (node->manifest.kind != ModProblem::Kind::None) {
            set.leftOut.push_back({node->path, node->manifest});
            continue;
        }
        if (!node->mod.engstrom.empty() && compareVersions(running, node->mod.engstrom) < 0) {
            set.leftOut.push_back({node->path, {ModProblem::Kind::Version, node->mod.engstrom}});
            continue;
        }
        set.loaded.push_back(node->mod);
    }
    // Requirements and conflicts, in turn until none is left out.
    std::vector<Mod>& mods = set.loaded;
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
                if (position(need) < 0) {
                    set.leftOut.push_back({mods[i].path, {ModProblem::Kind::Needs, need}});
                    mods.erase(mods.begin() + std::ptrdiff_t(i));
                    changed = true;
                    break;
                }
            }
            if (changed) break;
            for (const std::string& other : mods[i].conflicts) {
                const int at = position(other);
                if (at >= 0) {
                    // The one loaded later goes, named by the other.
                    const size_t gone = size_t(std::max(at, int(i)));
                    const size_t kept = gone == i ? size_t(at) : i;
                    set.leftOut.push_back({mods[gone].path, {ModProblem::Kind::Conflicts, mods[kept].id}});
                    mods.erase(mods.begin() + std::ptrdiff_t(gone));
                    changed = true;
                    break;
                }
            }
        }
    }
    for (size_t i = 0; i < mods.size(); ++i) {
        for (const std::string& need : mods[i].needs) {
            if (position(need) > int(i)) set.warnings.push_back(mods[i].id + " needs " + need + " loaded before it");
        }
    }
    return set;
}

int chosen(const Mod& mod, const std::map<std::string, std::string>& choices, const std::string& option) {
    for (const ModOption& o : mod.options) {
        if (o.id != option) continue;
        if (const auto it = choices.find(option); it != choices.end()) {
            for (size_t i = 0; i < o.choices.size(); ++i) {
                if (o.choices[i].id == it->second) return int(i);
            }
        }
        return 0;
    }
    return -1;
}

void chooseOptions(Mod& mod, const std::map<std::string, std::string>& choices) {
    mod.overlays.clear();
    for (const ModOption& o : mod.options) {
        const ModOption::Choice& c = o.choices[size_t(chosen(mod, choices, o.id))];
        const std::string dir = findIgnoringCase(mod.folder, "options/" + o.id + "/" + c.id);
        if (!dir.empty() && storage::isFolder(dir)) mod.overlays.push_back(dir);
    }
}

void chooseOptions(ModSet& set, const std::vector<LoadOrderEntry>& order) {
    for (Mod& mod : set.loaded) {
        const std::string key = normalised(mod.path);
        static const std::map<std::string, std::string> none;
        const std::map<std::string, std::string>* choices = &none;
        for (const LoadOrderEntry& e : order) {
            if (normalised(e.path) == key) choices = &e.choices;
        }
        chooseOptions(mod, *choices);
    }
}

std::string modKey(const Mod& mod) {
    std::string key = toLower(mod.path);
    for (const std::string& o : mod.overlays) key += "|" + toLower(o);
    return key;
}

std::string describe(const ModProblem& problem) {
    switch (problem.kind) {
        case ModProblem::Kind::None:
            return "";
        case ModProblem::Kind::Manifest:
            return "its mod.toml cannot be read: " + problem.detail;
        case ModProblem::Kind::Needs:
            return "it needs " + problem.detail + ", which is not loaded";
        case ModProblem::Kind::Conflicts:
            return "it conflicts with " + problem.detail;
        case ModProblem::Kind::Version:
            return "it needs Engstrom " + problem.detail + " or later";
    }
    return "";
}

} // namespace core
