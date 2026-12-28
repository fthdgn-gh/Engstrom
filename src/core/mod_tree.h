#pragma once

// Every mod installed in a mods/ folder, as a tree, and which of them load
// (docs/port/modding.md, "Mods on disk"). A folder holding a mod.toml is a
// mod; a folder with mods or packs somewhere inside is a pack, to any
// depth. A mod may be a pack too: its own files, and mods in its own mods/
// folder (laid out as the user folder's mods/ is).
//
// A folder with no mod.toml may hold a mod.zip instead: the mod, its own
// mods too, read from the zip where it is (core/zip_tree.h).
//
// load-order.toml keeps every mod it knows, in load order, by its path in
// the tree, each switched on or off (one off keeps its place). A mod it
// does not name is new: on (off when experimental), loaded after the others. The MODS screen reads
// the tree and writes the order.

#include "core/layers.h"
#include "core/version.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace core {

// Why a mod cannot load.
struct ModProblem {
    enum class Kind {
        None,
        Manifest,   // its mod.toml is not TOML, or its zip unreadable: `detail` the line and reason
        Needs,      // a mod it needs (`detail`, its id) is not loaded
        Conflicts,  // it conflicts with `detail` (an id), loaded before it
        Version,    // it needs Engstrom `detail` or later (its `engstrom`)
    };
    Kind kind = Kind::None;
    std::string detail;
};

struct ModNode {
    std::string path;               // under mods/, '/' between folders: load-order.toml's name for it
    std::string name;               // for people: the manifest's name, else the folder's
    bool isMod = false;             // it holds a mod.toml
    Mod mod;                        // the manifest (isMod)
    ModProblem manifest;            // a manifest that cannot be read (Kind::Manifest)
    std::vector<ModNode> children;  // the mods and packs inside, by name
};

// The tree under `modsDir`: its mods and packs, each level by name (case
// ignored). Folders with no mod anywhere inside are a mod's content, not
// listed.
std::vector<ModNode> scanMods(const std::string& modsDir);

// Every mod's path in the tree's order (a pack's own before its insides):
// the order new mods are added in.
std::vector<std::string> modPaths(const std::vector<ModNode>& tree);

// The node at `path` (case and slashes' direction ignored), or null.
const ModNode* findModNode(const std::vector<ModNode>& tree, const std::string& path);

struct LoadOrderEntry {
    std::string path;
    bool enabled = true;
    bool isNew = false;  // (loadOrder) not in load-order.toml: installed since it was written
    // Its options' choices (`options = { <option> = "<choice>" }`); an
    // option not named takes its first choice.
    std::map<std::string, std::string> choices{};
};

// load-order.toml's entries in its order ([[mod]] tables: `path`,
// `enabled`, true when left out), or none when there is no such file or
// it cannot be read (the reason in `error`).
std::optional<std::vector<LoadOrderEntry>> readLoadOrder(const std::string& modsDir, std::string* error = nullptr);
// Writes it; false when it cannot be written.
bool writeLoadOrder(const std::string& modsDir, const std::vector<LoadOrderEntry>& order);

// The order as it stands: load-order.toml's mods still in the tree, in its
// order (each named once, by the tree's spelling), then the tree's mods it
// does not name, new, in the tree's order. Without the file none is new.
// A mod the file does not name is enabled unless it is experimental. Put
// through packsFirst.
std::vector<LoadOrderEntry> loadOrder(const std::vector<ModNode>& tree,
                                      const std::optional<std::vector<LoadOrderEntry>>& file);
// The order with every mod that holds mods (a pack that is a mod too)
// just before the first mod inside it, outermost first: the mods holding
// none keep their order, and theirs is the whole order.
std::vector<LoadOrderEntry> packsFirst(const std::vector<LoadOrderEntry>& order);

// Whether the mod at `inner` is inside the one at `outer` (a path below
// it; case and slashes' direction ignored).
bool modInside(const std::string& outer, const std::string& inner);

// The paths of the entries enabled, in order: resolveMods' `wanted`.
std::vector<std::string> enabledPaths(const std::vector<LoadOrderEntry>& order);

// The mods `wanted` asks for (paths, in load order) as they load: those
// that can, in that order. A path not in the tree or not a mod is a
// warning; a mod for a later Engstrom, whose manifest is unreadable,
// whose requirement is not loaded, or that conflicts with one loaded
// before it, is left out with its problem (in turn, until none is); a
// requirement loaded after the mod needing it is a warning.
struct ModSet {
    std::vector<Mod> loaded;
    struct Left {
        std::string path;
        ModProblem problem;
    };
    std::vector<Left> leftOut;
    std::vector<std::string> warnings;

    const ModProblem* problem(const std::string& path) const;
};
// `running`: the Engstrom a mod's `engstrom` is checked against (this
// build's unless a test says).
ModSet resolveMods(const std::vector<ModNode>& tree, const std::vector<std::string>& wanted,
                   const std::string& running = engstromVersion());

// The choice of `option` taken: `choices`' when the mod has it, else the
// first; -1 when the mod has no such option.
int chosen(const Mod& mod, const std::map<std::string, std::string>& choices, const std::string& option);
// The mod's overlays: options/<option>/<choice>/ for each option's choice
// (one with no such folder adds none).
void chooseOptions(Mod& mod, const std::map<std::string, std::string>& choices);
// Each loaded mod's choices as `order` names them.
void chooseOptions(ModSet& set, const std::vector<LoadOrderEntry>& order);

// What a loaded mod is, to tell whether loading again changes anything:
// its path (lower case), and its overlays when it has any.
std::string modKey(const Mod& mod);

// A problem in words (English, for the log).
std::string describe(const ModProblem& problem);

} // namespace core
