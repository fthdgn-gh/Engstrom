#pragma once

// The MODS screen's lists, without drawing (docs/port/modding.md, "The
// MODS screen"): the installed mods as a tree to switch on and off, and
// the load order to rearrange, edited as a copy of load-order.toml. Each
// change resolves the mods again (core::resolveMods), so a mod a change
// leaves out shows its problem at once; nothing is read or written here.
//
// SELECT on a mod switches it, and every mod inside it along with it; on
// a pack that is no mod, every mod inside: all on, or all off when they
// all are; an experimental mod is only switched on by itself, never along
// with others. LEFT and RIGHT close and open a pack. Under a mod switched on,
// a row for each of its options (mod.toml [[option]]): SELECT and RIGHT
// take its next choice, LEFT the one before. The load order lists the mods
// that hold none; a mod holding mods loads just before the first of them
// (core::packsFirst).

#include "core/mod_tree.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace frontend {

class ModList {
public:
    // `tree` and `file` as scanned and read when the screen opens;
    // `loaded`: the mods loaded now (core::layers()), each core::modKey.
    ModList(std::vector<core::ModNode> tree, const std::optional<std::vector<core::LoadOrderEntry>>& file,
            std::vector<std::string> loaded);

    enum class Tick { None, On, Off, Mixed, Error };
    struct Row {
        enum class Kind { Pack, Mod, Problem, Option };
        Kind kind = Kind::Mod;
        std::string path;  // the node's (a problem: its mod's)
        std::string name;
        int depth = 0;
        bool pack = false;      // it has mods or packs inside
        bool expanded = false;  // (pack) its insides listed
        bool isNew = false;
        Tick tick = Tick::None;
        core::ModProblem problem;  // (Problem) why its mod is not loaded
        std::string option;        // (Option) its id; `name` the option's, `choice` the one taken
        std::string choice;
    };
    // The tree as listed: each node, its insides under it when open, under
    // a mod that will not load, its problem, and under one on, its options.
    std::vector<Row> treeRows() const;
    // Every mod holding no mods, first loaded first, named with the packs
    // it is in ("Engstrom eXtended / Menu Colors"), with its problem under
    // one that will not load.
    std::vector<Row> orderRows() const;

    void toggle(const std::string& path);
    // The mod's option takes the choice `step` along (wrapping); false when
    // it has no such option.
    bool choose(const std::string& path, const std::string& option, int step);
    // A pack opened or closed; false when it is no pack or already so.
    bool expand(const std::string& path, bool open);
    // The mod listed at `from` in the load order (orderRows' mods, counted
    // from 0) moved to `to`; `to`, or -1 when it did not move.
    int move(size_t from, size_t to);
    // How many mods the load order lists.
    size_t listed() const;

    const std::vector<core::LoadOrderEntry>& order() const { return order_; }
    const core::ModSet& resolved() const { return resolved_; }
    bool empty() const { return order_.empty(); }
    // The mods that would load differ from those loaded (the game is read
    // again).
    bool changed() const;
    // load-order.toml differs from the order (or names no new mods yet).
    bool unsaved() const;

private:
    void resolve();
    core::LoadOrderEntry* entry(const std::string& path);
    const core::LoadOrderEntry* entry(const std::string& path) const;
    Tick tick(const core::ModNode& node) const;
    void addRows(const std::vector<core::ModNode>& nodes, int depth, std::vector<Row>& out) const;
    void addProblem(const std::string& path, int depth, std::vector<Row>& out) const;
    void addOptions(const core::ModNode& node, int depth, std::vector<Row>& out) const;
    std::string fullName(const core::ModNode& node) const;
    bool holdsMods(const std::string& path) const;
    static void modsInside(const core::ModNode& node, std::vector<const core::ModNode*>& out);

    std::vector<core::ModNode> tree_;
    std::optional<std::vector<core::LoadOrderEntry>> file_;
    std::vector<std::string> loaded_;  // core::modKey each
    std::vector<core::LoadOrderEntry> order_;
    std::set<std::string> closed_;  // packs closed (lower case)
    core::ModSet resolved_;
};

} // namespace frontend
