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
    write(dir / "ex" / "Rally" / "Gravel" / "mod.toml", "id = \"gravel\"\n");
    write(dir / "ex" / "Rally" / "Forest" / "mod.toml", "id = \"forest\"\nrequires = [\"gravel\"]\n");
    write(dir / "loose" / "mod.toml", "id = \"loose\"\nconflicts = [\"gravel\"]\n");
    const auto tree = core::scanMods(dir.string());

    // No load order yet: everything on; loose conflicts with gravel.
    frontend::ModList list(tree, std::nullopt, {"ex", "ex/Rally/Forest", "ex/Rally/Gravel"});
    auto rows = list.treeRows();
    check(rows.size() == 6 && rows[0].path == "ex" && rows[0].pack && rows[0].expanded && rows[1].path == "ex/Rally" &&
              rows[1].kind == Kind::Pack && rows[1].depth == 1 && rows[2].path == "ex/Rally/Forest" &&
              rows[2].depth == 2 && rows[4].path == "loose" && rows[5].kind == Kind::Problem &&
              rows[5].problem.kind == core::ModProblem::Kind::Conflicts,
          "tree: packs open, mods under them, a problem under the mod left out");
    check(rows[0].tick == Tick::On && rows[1].tick == Tick::On && rows[4].tick == Tick::Error,
          "tree: ticks on; the conflicting one in error");
    check(!list.changed() && list.unsaved(), "nothing to read again; no file yet");

    // A pack of mods off, then on again; then one inside off (mixed).
    list.toggle("ex/Rally");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Off && rows[2].tick == Tick::Off && rows[3].tick == Tick::Off &&
              rows[4].tick == Tick::On && rows.size() == 5,
          "toggle a pack: all its mods off; loose loads now");
    check(list.changed(), "changed: other mods would load");
    list.toggle("ex/Rally");
    list.toggle("ex/rally/forest");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Mixed && rows[2].tick == Tick::Off && rows[3].tick == Tick::On,
          "toggle a mod: the pack mixed");

    // Gravel off: forest (on again) needs it.
    list.toggle("ex/Rally/Forest");
    list.toggle("ex/Rally/Gravel");
    rows = list.treeRows();
    check(rows[1].tick == Tick::Error && rows[2].tick == Tick::Error && rows[3].kind == Kind::Problem &&
              rows[3].problem.kind == core::ModProblem::Kind::Needs && rows[3].depth == 3,
          "a requirement off: the mod needing it in error, the pack too");
    list.toggle("ex/Rally/Gravel");

    // A mod that is a pack switches itself only.
    list.toggle("ex");
    rows = list.treeRows();
    check(rows[0].tick == Tick::Off && rows[2].tick == Tick::On, "a mod that is a pack: itself only");
    list.toggle("ex");

    // Closing and opening.
    check(list.expand("ex", false) && !list.expand("ex", false) && list.treeRows().size() == 3,
          "close: its insides not listed");
    check(list.expand("ex", true) && !list.expand("ex/Rally/Gravel", false), "open; a mod with nothing inside: no");

    // The load order: every mod; moved.
    rows = list.orderRows();
    check(rows.size() == 5 && rows[0].path == "ex" && rows[1].path == "ex/Rally/Forest" && rows[3].path == "loose" &&
              rows[4].kind == Kind::Problem,
          "order: every mod, the tree's order, problems under");
    check(list.move(3, 0) && list.order()[0].path == "loose" && list.resolved().problem("ex/Rally/Gravel"),
          "move: loose first, gravel now conflicts");
    check(!list.move(0, 9) && !list.move(1, 1), "move: out of range or nowhere");
    check(list.changed(), "changed: loose loads instead of gravel");

    // From a file: new mods marked; saved state.
    const std::vector<core::LoadOrderEntry> file{{"ex", true}, {"ex/Rally/Gravel", true}, {"loose", false}};
    frontend::ModList fromFile(tree, file, {"ex", "ex/Rally/Gravel"});
    rows = fromFile.orderRows();
    check(rows.size() == 4 && rows[3].path == "ex/Rally/Forest" && rows[3].isNew && rows[2].tick == Tick::Off,
          "from a file: its order, the new mod last and marked");
    check(fromFile.unsaved() && fromFile.changed(), "a new mod: to save, and it loads");
    const std::vector<core::LoadOrderEntry> same{
        {"ex", true}, {"ex/Rally/Gravel", true}, {"loose", false}, {"ex/Rally/Forest", true}};
    frontend::ModList saved(tree, same, {"ex", "ex/Rally/Gravel", "ex/Rally/Forest"});
    check(!saved.unsaved() && !saved.changed(), "as saved and loaded: nothing to do");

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

    // No mods.
    frontend::ModList none({}, std::nullopt, {});
    check(none.empty() && none.treeRows().empty() && !none.unsaved() && !none.changed(), "no mods");

    fs::remove_all(dir, ec);
    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
