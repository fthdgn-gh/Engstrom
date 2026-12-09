#include "core/layers.h"

#include "core/mod_tree.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>

namespace core {

namespace fs = std::filesystem;

namespace {

Layers& current() {
    static Layers l;
    return l;
}

unsigned generation = 0;

} // namespace

void setLayers(Layers layers) {
    current() = std::move(layers);
    ++generation;
}

unsigned layersGeneration() {
    return generation;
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
    copyText("engstrom", mod.engstrom);
    // clang-format off
    list("requires", mod.needs);
    // clang-format on
    list("conflicts", mod.conflicts);
    // [[option]]: id, name, choices = [{ id, name }, ...]; one with no
    // choice left out.
    if (const toml::array* options = manifest["option"].as_array()) {
        for (const toml::node& node : *options) {
            const toml::table* t = node.as_table();
            if (!t) continue;
            ModOption o;
            if (const toml::node* v = t->get("id")) o.id = configText(*v);
            if (const toml::node* v = t->get("name")) o.name = configText(*v);
            if (const toml::array* choices = (*t)["choices"].as_array()) {
                for (const toml::node& c : *choices) {
                    ModOption::Choice choice;
                    if (const toml::table* ct = c.as_table()) {
                        if (const toml::node* v = ct->get("id")) choice.id = configText(*v);
                        if (const toml::node* v = ct->get("name")) choice.name = configText(*v);
                    } else if (c.is_string()) {
                        choice.id = configText(c);
                    }
                    if (choice.id.empty()) continue;
                    if (choice.name.empty()) choice.name = choice.id;
                    o.choices.push_back(choice);
                }
            }
            if (o.id.empty() || o.choices.empty()) continue;
            if (o.name.empty()) o.name = o.id;
            mod.options.push_back(std::move(o));
        }
    }
    return true;
}

std::vector<Mod> findMods(const std::string& modsDir, std::vector<std::string>* warnings) {
    const std::vector<ModNode> tree = scanMods(modsDir);
    std::string error;
    const std::optional<std::vector<LoadOrderEntry>> file = readLoadOrder(modsDir, &error);
    const std::vector<LoadOrderEntry> order = loadOrder(tree, file);
    ModSet set = resolveMods(tree, enabledPaths(order));
    chooseOptions(set, order);
    if (warnings) {
        if (!error.empty()) warnings->push_back(error + "; every mod loads, by name");
        for (const ModSet::Left& l : set.leftOut)
            warnings->push_back(l.path + ": " + describe(l.problem) + "; it is left out");
        for (std::string& w : set.warnings) warnings->push_back(std::move(w));
    }
    return std::move(set.loaded);
}

} // namespace core
