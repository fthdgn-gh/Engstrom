#pragma once

// Where the port reads data from, above the user's Juiced install
// (docs/port/modding.md, "Layers"): the port's own folder (its config/
// files) and the enabled mods, in load order. Set once at startup
// (setLayers); core::GameFiles consults it on every read. Without a call,
// there are no mods and config/ is looked for next to the working folder.

#include <string>
#include <vector>

namespace core {

struct Mod {
    std::string id;           // mod.toml `id` (the folder's name without one)
    std::string name;         // `name`, for people
    std::string version;      // `version`
    std::string author;       // `author`
    std::string description;  // `description`
    std::vector<std::string>
        requires;                        // `requires = ["id", ...]`: mods it needs, loaded before it
    std::vector<std::string> conflicts;  // `conflicts = ["id", ...]`: mods it cannot run with
    std::string folder;                  // its folder, absolute
};

struct Layers {
    std::string portDir;    // the folder holding the port's config/
    std::vector<Mod> mods;  // first loaded first; a later one wins
};

void setLayers(Layers layers);
const Layers& layers();

// The mods in `modsDir` (usually <port>/mods): those listed in
// load-order.txt, in its order (one folder per line, `pack/mod` inside a
// pack, '#' comments); without that file every folder holding a mod.toml,
// in packs too, by name. Then a mod whose requirement is missing, or that
// conflicts with one enabled before it, is left out (in turn, until none
// is); a requirement loaded after it is only reported. Problems (a listed
// folder missing, a malformed manifest) go to `warnings`.
std::vector<Mod> findMods(const std::string& modsDir, std::vector<std::string>* warnings = nullptr);

// A mod.toml's keys (TOML, core/config_file.h; other keys ignored). False
// when the text is not TOML, with the line and the reason in `error`.
bool parseModManifest(const std::string& text, Mod& mod, std::string* error = nullptr);

// `relativePath` under `base`, each part matched ignoring case (the game
// names its files inconsistently). The full path, or empty.
std::string findIgnoringCase(const std::string& base, const std::string& relativePath);

} // namespace core
