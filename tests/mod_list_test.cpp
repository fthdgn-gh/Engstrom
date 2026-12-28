// The MODS screen's lists (frontend::ModList): switching mods and packs,
// opening packs, the load order, and what would change.

#include "frontend/mod_list.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

using Tick = frontend::ModList::Tick;
using Kind = frontend::ModList::Row::Kind;

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "engstrom_mod_list_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    // ex: a mod and a pack; Rally inside it a pack of two mods, forest
    // needing gravel; loose conflicts with gravel.
    write(dir / "ex" / "mod.toml", "id = \"ex\"\nname = \"Engstrom eXtended\"\n");
    write(dir / "ex" / "mods" / "Rally" / "Gravel" / "mod.toml", "id = \"gravel\"\n");
    write(dir / "ex" / "mods" / "Rally" / "Forest" / "mod.toml", "id = \"forest\"\nrequires = [\"gravel\"]\n");
    write(dir / "loose" / "mod.toml", "id = \"loose\"\nconflicts = [\"gravel\"]\n");
    const auto tree = core::scanMods(dir.string());

    // No load order yet: everything on; loose conflicts with gravel.
    frontend::ModList list(tree, std::nullopt, {"ex", "ex/mods/Rally/Forest", "ex/mods/Rally/Gravel"});
    auto rows = list.treeRows();
    check(rows.size() == 6 && rows[0].path == "ex" && rows[0].pack && rows[0].expanded &&
              rows[1].path == "ex/mods/Rally" && rows[1].kind == Kind::Pack && rows[1].depth == 1 &&
              rows[2].path == "ex/mods/Rally/Forest" && rows[2].depth == 2 && rows[4].path == "loose" &&
              rows[5].kind == Kind::Problem && rows[5].problem.kind == core::ModProblem::Kind::Conflicts,
          "tree: packs open, mods under them, a problem under the mod left out");
    check(rows[0].tick == Tick::On && rows[1].tick == Tick::On && rows[4].tick == Tick::Error,
          "tree: ticks on; the conflicting one in error");
    check(!list.changed() && list.unsaved(), "nothing to read again; no file yet");

    // A pack of mods off, then on again; then one inside off (mixed).
    list.toggle("ex/mods/Rally");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Off && rows[2].tick == Tick::Off && rows[3].tick == Tick::Off &&
              rows[4].tick == Tick::On && rows.size() == 5,
          "toggle a pack: all its mods off; loose loads now");
    check(list.changed(), "changed: other mods would load");
    list.toggle("ex/mods/Rally");
    list.toggle("ex/mods/rally/forest");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Mixed && rows[2].tick == Tick::Off && rows[3].tick == Tick::On,
          "toggle a mod: the pack mixed");

    // Gravel off: forest (on again) needs it.
    list.toggle("ex/mods/Rally/Forest");
    list.toggle("ex/mods/Rally/Gravel");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Error && rows[2].tick == Tick::Error && rows[3].kind == Kind::Problem &&
              rows[3].problem.kind == core::ModProblem::Kind::Needs && rows[3].depth == 3,
          "a requirement off: the mod needing it in error, the pack too");
    list.toggle("ex/mods/Rally/Gravel");

    // A mod that is a pack switches everything inside it along with it.
    list.toggle("ex");
    rows = list.treeRows();
    check(rows[0].tick == Tick::Off && rows[1].tick == Tick::Off && rows[2].tick == Tick::Off &&
              rows[3].tick == Tick::Off,
          "a mod that is a pack: it and its insides off");
    list.toggle("ex");
    rows = list.treeRows();
    check(rows[0].tick == Tick::On && rows[1].tick == Tick::On && rows[2].tick == Tick::On,
          "a mod that is a pack: it and its insides on again");

    // Closing and opening.
    check(list.expand("ex", false) && !list.expand("ex", false) && list.treeRows().size() == 3,
          "close: its insides not listed");
    check(list.expand("ex", true) && !list.expand("ex/mods/Rally/Gravel", false),
          "open; a mod with nothing inside: no");

    // The load order: the mods holding none; moved.
    rows = list.orderRows();
    check(rows.size() == 4 && rows[0].path == "ex/mods/Rally/Forest" && rows[2].path == "loose" &&
              rows[3].kind == Kind::Problem && list.listed() == 3,
          "order: the mods holding none (not ex), the tree's order, problems under");
    check(rows[0].name == "Engstrom eXtended / Rally / forest" && rows[2].name == "loose",
          "order: a mod named with the packs it is in");
    check(list.move(2, 0) == 0 && list.order()[0].path == "loose" && list.order()[1].path == "ex" &&
              list.resolved().problem("ex/mods/Rally/Gravel"),
          "move: loose first, ex just before its first mod; gravel now conflicts");
    check(list.move(0, 9) < 0 && list.move(1, 1) < 0, "move: out of range or nowhere");
    check(list.move(0, 2) == 2 && list.order()[0].path == "ex" && list.order()[3].path == "loose",
          "move: loose last, ex first again");
    list.move(2, 0);
    check(list.changed(), "changed: loose loads instead of gravel");

    // From a file: new mods marked; saved state.
    const std::vector<core::LoadOrderEntry> file{{"ex", true}, {"ex/mods/Rally/Gravel", true}, {"loose", false}};
    frontend::ModList fromFile(tree, file, {"ex", "ex/mods/Rally/Gravel"});
    rows = fromFile.orderRows();
    check(rows.size() == 3 && rows[2].path == "ex/mods/Rally/Forest" && rows[2].isNew && rows[1].tick == Tick::Off,
          "from a file: its order, the new mod last and marked");
    check(fromFile.unsaved() && fromFile.changed(), "a new mod: to save, and it loads");
    const std::vector<core::LoadOrderEntry> same{
        {"ex", true}, {"ex/mods/Rally/Gravel", true}, {"loose", false}, {"ex/mods/Rally/Forest", true}};
    frontend::ModList saved(tree, same, {"ex", "ex/mods/Rally/Gravel", "ex/mods/Rally/Forest"});
    check(!saved.unsaved() && !saved.changed(), "as saved and loaded: nothing to do");

    // An experimental mod: off when new, with a file or without one; on
    // only by itself, off along with its pack.
    write(dir / "lab" / "mod.toml", "id = \"lab\"");
    write(dir / "lab" / "mods" / "Trial" / "mod.toml", "id = \"trial\"\nexperimental = true");
    write(dir / "lab" / "mods" / "Steady" / "mod.toml", "id = \"steady\"");
    const auto labTree = core::scanMods(dir.string());
    const auto isOn = [](const frontend::ModList& l, const std::string& path) {
        for (const core::LoadOrderEntry& e : l.order()) {
            if (e.path == path) return e.enabled;
        }
        return false;
    };
    const std::string trial = "lab/mods/Trial", steady = "lab/mods/Steady";
    frontend::ModList fresh(labTree, std::nullopt, {});
    check(!isOn(fresh, trial) && isOn(fresh, steady), "experimental: off without a file, the others on");
    frontend::ModList lab(labTree, file, {});
    check(!isOn(lab, trial) && isOn(lab, steady), "experimental: off when new");
    lab.toggle("lab");
    lab.toggle("lab");
    check(!isOn(lab, trial) && isOn(lab, steady), "experimental: not switched on with its pack");
    lab.toggle(trial);
    check(isOn(lab, trial), "experimental: switched on by itself");
    lab.toggle("lab");
    check(!isOn(lab, trial) && !isOn(lab, steady), "experimental: off with its pack");
    std::vector<core::LoadOrderEntry> known = file;
    known.push_back({trial, true});
    check(isOn(frontend::ModList(labTree, known, {}), trial), "experimental: a load order that has it on keeps it on");

    // A file with a mod before the one it is inside: put right.
    const std::vector<core::LoadOrderEntry> wrong{{"ex/mods/Rally/Gravel", true}, {"loose", true}, {"ex", true}};
    const auto fixedOrder = core::loadOrder(tree, wrong);
    check(fixedOrder.size() == 4 && fixedOrder[0].path == "ex" && fixedOrder[1].path == "ex/mods/Rally/Gravel" &&
              fixedOrder[2].path == "loose" && fixedOrder[3].path == "ex/mods/Rally/Forest",
          "load order: a mod holding mods just before the first of them");
    check(core::modInside("ex", "EX/mods/rally/gravel") && !core::modInside("ex", "ex") &&
              !core::modInside("ex", "extra/x"),
          "inside: below the path only");

    // Versions, and a mod for a later Engstrom.
    check(core::compareVersions("0.2.1", "0.2.1") == 0 && core::compareVersions("0.2", "0.2.0") == 0 &&
              core::compareVersions("0.10.0", "0.9.9") > 0 && core::compareVersions("0.2.0", "0.2.1") < 0 &&
              core::compareVersions("1", "0.99") > 0,
          "versions: number by number, missing parts 0");
    write(dir / "later" / "mod.toml", "id = \"later\"\nengstrom = \"0.3.0\"\n");
    const auto withLater = core::scanMods(dir.string());
    core::ModSet old = core::resolveMods(withLater, {"later"}, "0.2.1");
    check(old.loaded.empty() && old.problem("later") && old.problem("later")->kind == core::ModProblem::Kind::Version &&
              old.problem("later")->detail == "0.3.0",
          "a mod for a later Engstrom: left out, its version said");
    check(core::resolveMods(withLater, {"later"}, "0.3.0").loaded.size() == 1 &&
              core::resolveMods(withLater, {"later"}, "0.10").loaded.size() == 1,
          "that version or later: it loads");

    // Options: a choice's folder laid over the mod, kept in load-order.toml.
    const fs::path odir = dir / "with-options";
    write(odir / "colours" / "mod.toml",
          "id = \"colours\"\n[[option]]\nid = \"palette\"\nname = \"Palette\"\n"
          "choices = [{ id = \"neon\", name = \"Neon\" }, { id = \"ice\", name = \"Ice\" }, \"plain\"]\n"
          "[[option]]\nid = \"broken\"\n");
    write(odir / "colours" / "options" / "palette" / "neon" / "config" / "ui.toml", "");
    write(odir / "colours" / "options" / "palette" / "ice" / "config" / "ui.toml", "");
    const auto otree = core::scanMods(odir.string());
    const core::Mod& colours = otree[0].mod;
    check(colours.options.size() == 1 && colours.options[0].choices.size() == 3 &&
              colours.options[0].choices[2].name == "plain",
          "options: read, a bare choice named by its id, one without choices left out");
    core::Mod chosenMod = colours;
    core::chooseOptions(chosenMod, {});
    check(chosenMod.overlays.size() == 1 && fs::path(chosenMod.overlays[0]).filename() == "neon",
          "options: the first choice unless one is chosen");
    core::chooseOptions(chosenMod, {{"palette", "plain"}});
    check(chosenMod.overlays.empty() && core::chosen(chosenMod, {{"palette", "gone"}}, "palette") == 0,
          "options: a choice with no folder adds none; an unknown one is the first");

    core::chooseOptions(chosenMod, {});  // as loaded: the first choice
    frontend::ModList olist(otree, std::nullopt, {core::modKey(chosenMod)});
    check(!olist.changed(), "options: as loaded, nothing to load again");
    rows = olist.treeRows();
    check(rows.size() == 2 && rows[1].kind == Kind::Option && rows[1].name == "Palette" && rows[1].choice == "Neon",
          "options: a row under the mod, its choice");
    check(olist.choose("colours", "palette", 1) && olist.treeRows()[1].choice == "Ice" && olist.changed() &&
              olist.unsaved(),
          "options: RIGHT takes the next choice; a change to load again and save");
    check(olist.choose("colours", "palette", -2) && olist.treeRows()[1].choice == "plain", "options: LEFT wraps round");
    olist.toggle("colours");
    check(olist.treeRows().size() == 1, "options: none listed while the mod is off");

    std::vector<core::LoadOrderEntry> withChoice{{"colours", true, false, {{"palette", "ice"}}}};
    check(core::writeLoadOrder(odir.string(), withChoice), "options: load-order.toml written");
    const auto readBack = core::readLoadOrder(odir.string());
    check(readBack && readBack->size() == 1 && (*readBack)[0].choices.at("palette") == "ice",
          "options: the choice read back");

    // No mods.
    frontend::ModList none({}, std::nullopt, {});
    check(none.empty() && none.treeRows().empty() && !none.unsaved() && !none.changed(), "no mods");

    fs::remove_all(dir, ec);
    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
