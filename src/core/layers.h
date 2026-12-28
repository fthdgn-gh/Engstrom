#pragma once

// Where the port reads data from, above the user's Juiced install
// (docs/port/modding.md, "Layers"): the port's own folder (its config/
// files) and the enabled mods, in load order. Set at startup and again when
// the MODS screen changes the mods (setLayers, with nothing reading files
// meanwhile); core::GameFiles consults it on every read. Without a call,
// there are no mods and config/ is looked for next to the working folder.
//
// Anything kept from files beyond one run of the front end (a table read
// once) keeps the generation it was read in and reads again when
// layersGeneration() has moved on.

#include <string>
#include <vector>

namespace core {

// An option of a mod's (mod.toml [[option]]): one of its choices is
// taken, each the folder options/<option>/<choice>/ laid over the mod's own
// files (docs/port/modding.md, "Options").
struct ModOption {
    std::string id;    // `id`, as load-order.toml names it
    std::string name;  // `name`, for people
    struct Choice {
        std::string id, name;
    };
    std::vector<Choice> choices;  // `choices = [{ id, name }, ...]`: the first unless one is chosen
};

struct Mod {
    std::string id;                      // mod.toml `id` (the folder's name without one)
    std::string name;                    // `name`, for people
    std::string version;                 // `version`
    std::string author;                  // `author`
    std::string description;             // `description`
    std::string engstrom;                // `engstrom`: the oldest Engstrom it runs on ("0.2.1"; none: any)
    bool experimental = false;           // `experimental = true`: off until the player switches it on
    std::vector<std::string> needs;      // `requires = ["id", ...]`: mods it needs, loaded before it
    std::vector<std::string> conflicts;  // `conflicts = ["id", ...]`: mods it cannot run with
    std::string folder;                  // its folder, absolute
    std::string path;                    // its place under mods/ ('/' between folders), as load-order.toml names it
    std::vector<ModOption> options;      // `[[option]]`
    std::vector<std::string> overlays;   // the chosen choices' folders, absolute (core::chooseOptions)

    // Its folders, the last winning: its own, then the chosen choices'.
    std::vector<std::string> folders() const {
        std::vector<std::string> out{folder};
        out.insert(out.end(), overlays.begin(), overlays.end());
        return out;
    }
};

struct Layers {
    std::string portDir;    // the folder holding the port's config/
    std::vector<Mod> mods;  // first loaded first; a later one wins
    // The player's own folder (UTF-8; beside settings.toml), above the mods:
    // its music/ and sounds/ (core/sound_files.h). Empty: none.
    std::string userDir;
};

void setLayers(Layers layers);
const Layers& layers();
// Counts setLayers calls: a cache read under an older one is stale.
unsigned layersGeneration();

// The mods in `modsDir` that load (core/mod_tree.h): load-order.toml's
// enabled ones in its order (`pack/mod` inside a pack, packs to any
// depth), then any it does not name (new); without that file every mod,
// packs' too, a pack's own before its insides, by name. A new mod marked
// experimental waits to be switched on. A mod whose
// manifest cannot be read, whose requirement is missing, or that conflicts
// with one loaded before it, is left out (in turn, until none is). What is
// left out and why, and a requirement loaded after the mod needing it,
// go to `warnings`.
std::vector<Mod> findMods(const std::string& modsDir, std::vector<std::string>* warnings = nullptr);

// A mod.toml's keys (TOML, core/config_file.h; other keys ignored). False
// when the text is not TOML, with the line and the reason in `error`.
bool parseModManifest(const std::string& text, Mod& mod, std::string* error = nullptr);

// `relativePath` under `base`, each part matched ignoring case (the game
// names its files inconsistently). The full path, or empty.
std::string findIgnoringCase(const std::string& base, const std::string& relativePath);

} // namespace core
