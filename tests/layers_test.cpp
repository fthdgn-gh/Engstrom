// Tests for core::GameFiles' layers (docs/port/modding.md): mods above the
// install, in load order; the port's config/; finding mods and packs.

#include "core/layers.h"
#include "assets/frontend/high_scores.h"
#include "assets/track/intro_camera.h"
#include "core/game_files.h"
#include "core/mod_tree.h"
#include "game/race/weather.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

void write(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string text(const std::optional<std::vector<uint8_t>>& data) {
    return data ? std::string(data->begin(), data->end()) : std::string("(none)");
}

} // namespace

int main() {
    const fs::path root = fs::temp_directory_path() / "engstrom_layers_test";
    fs::remove_all(root);
    const fs::path install = root / "install", port = root / "port", mods = port / "mods";
    write(install / "Audio" / "3d" / "3d.cfg", "base");
    write(install / "audio" / "dry" / "dry.cfg", "base dry");
    write(port / "config" / "districts.toml", "port");
    write(mods / "alpha" / "mod.toml", "id = \"alpha\"\nname = \"Alpha\"\nversion = \"1.0\"\n");
    write(mods / "alpha" / "audio" / "3d" / "3d.cfg", "alpha");
    write(mods / "beta" / "mod.toml", "id = \"beta\"\nrequires = [\"alpha\"]\n[extra]\nkey = 1\n");
    write(mods / "beta" / "AUDIO" / "3D" / "3d.cfg", "beta");
    write(mods / "beta" / "config" / "districts.toml", "beta config");
    write(mods / "pack" / "gamma" / "mod.toml", "name = \"Gamma\"\n");
    write(mods / "broken" / "mod.toml", "this is not toml\n");

    // No load order: every mod by folder, packs' too; a bad manifest left out.
    std::vector<std::string> warnings;
    std::vector<core::Mod> found = core::findMods(mods.string(), &warnings);
    check(found.size() == 3 && found[0].id == "alpha" && found[0].name == "Alpha" && found[0].version == "1.0" &&
              found[1].id == "beta" && found[2].id == "gamma" && found[2].name == "Gamma" && warnings.size() == 1,
          "mods: found by name, a pack's included, a broken manifest left out");

    // With mods: the last loaded wins; loose files matched in any case.
    core::Layers layers;
    layers.portDir = port.string();
    layers.mods = found;
    core::setLayers(layers);
    core::GameFiles files(install.string());
    check(text(files.readLoose("audio/3d/3d.cfg")) == "beta", "loose: the last mod's copy");
    check(text(files.readLoose("audio/dry/dry.cfg")) == "base dry", "loose: the game's where no mod has one");
    check(text(core::GameFiles::readConfig("districts.toml")) == "beta config", "config: a mod's first");

    // A load order: its order, a mod switched off left out, one gone skipped.
    write(mods / "load-order.toml",
          "# first loaded first\n"
          "[[mod]]\npath = \"beta\"\n"
          "[[mod]]\npath = \"alpha\"\nenabled = true\n"
          "[[mod]]\npath = \"pack/gamma\"\n"
          "[[mod]]\npath = \"missing\"\n"
          "[[mod]]\npath = \"broken\"\nenabled = false\n");
    warnings.clear();
    found = core::findMods(mods.string(), &warnings);
    check(found.size() == 3 && found[0].id == "beta" && found[1].id == "alpha" && found[2].id == "gamma" &&
              warnings.size() == 1,
          "load order: its order, a pack's mod by path; one switched off left out; beta's late requirement reported");
    layers.mods = found;
    core::setLayers(layers);
    check(text(files.readLoose("audio/3d/3d.cfg")) == "alpha", "load order: now alpha is last and wins");

    // Files mods add to a folder: by load order (beta, alpha), then by name.
    write(mods / "alpha" / "parts" / "b.txt", "");
    write(mods / "alpha" / "parts" / "A.txt", "");
    write(mods / "beta" / "Parts" / "z.txt", "");
    const auto added = core::GameFiles::modFiles("parts");
    check(added.size() == 3 && added[0].mod == "beta" && added[0].name == "z.txt" && added[1].mod == "alpha" &&
              added[1].name == "A.txt" && added[2].name == "b.txt",
          "mod files: in load order, then by name, folders matched in any case");

    // Config files read in layers: the port's, then each mod's in load
    // order (beta, alpha), each changing what it names.
    write(port / "config" / "weather.toml", "[Clear]\natmosphere = \"dry\"\n[Wet]\natmosphere = \"wet\"\n");
    write(mods / "alpha" / "config" / "weather.toml", "[Wet]\natmosphere = \"storm\"\n[Fog]\natmosphere = \"fog\"\n");
    write(port / "config" / "scattered-effects.toml", "\"Track A\" = \"Leaves\"\n\"Track B\" = \"Litter\"\n");
    write(mods / "beta" / "config" / "scattered-effects.toml", "\"Track B\" = \"none\"\n");
    write(port / "config" / "record-routes.toml", "1 = \"A_R1\"\n2 = \"A_R2\"\n");
    write(mods / "alpha" / "config" / "record-routes.toml", "2 = \"Mod_R2\"\n4 = \"Mod_R4\"\n");
    const auto layered = core::GameFiles::readConfigLayers("weather.toml");
    check(layered.size() == 2 && layered[1].source == "alpha: config/weather.toml",
          "config layers: the port's, then the mods'");
    const auto presets = game::readWeatherPresets();
    check(presets.size() == 3 && presets.at("clear").atmosphere == "dry" && presets.at("wet").atmosphere == "storm" &&
              presets.at("fog").atmosphere == "fog",
          "config layers: a mod replaces the presets it names and adds its own");
    const auto byTrack = assets::readByTrack("scattered-effects.toml");
    check(byTrack.size() == 2 && byTrack.at("track a") == "Leaves" && byTrack.at("track b") == "none",
          "config layers: a mod changes only the tracks it names");
    const auto routes = assets::readRouteList();
    check(routes.size() == 5 && routes[1] == "A_R1" && routes[2] == "Mod_R2" && routes[4] == "Mod_R4" &&
              routes[3].empty(),
          "config layers: a mod sets only the route slots it lists");

    // No mods: the game and the port's config as they are.
    layers.mods.clear();
    core::setLayers(layers);
    check(text(files.readLoose("audio/3d/3d.cfg")) == "base" &&
              text(core::GameFiles::readConfig("districts.toml")) == "port",
          "no mods: the game's files and the port's config");

    // Unpacked installs (docs/formats/dat-archive.md, "Folders and loose
    // files"): an archive's folder in place of the archive, and loose files
    // beside an archive for what it lacks.
    {
        const fs::path unpacked = root / "unpacked";
        write(unpacked / "Scripts" / "cardefs.txt", "loose cardefs");
        write(unpacked / "tracks" / "Some Track" / "some track.tdf", "tdf");
        write(unpacked / "tracks" / "1]" / "stray.txt", "not a track");
        write(unpacked / "tracks" / "Packed.dat", std::string("\0\0\0\0\x08\0\0\0", 8));  // no entries
        write(unpacked / "tracks" / "packed" / "extra.spl", "beside");
        core::GameFiles u(unpacked.string());
        u.mount("scripts.dat");
        check(text(u.read("cardefs.txt")) == "loose cardefs" && u.contains("cardefs.txt") && !u.contains("x.txt"),
              "unpacked: the folder in place of the archive");
        u.mount("tracks/Packed.dat");
        check(text(u.read("extra.spl")) == "beside" && !u.contains("extra.spl"),
              "unpacked: a loose file beside an archive read, not counted as in it");
        bool threw = false;
        try {
            u.mount("ui.dat");
        } catch (const std::exception&) {
            threw = true;
        }
        check(threw, "unpacked: neither archive nor folder throws");
        const auto tracks = u.listArchives("tracks", ".tdf");
        check(tracks.size() == 2 && tracks[0] == "Packed" && tracks[1] == "Some Track",
              "unpacked: tracks listed packed and unpacked, a stray folder left out");
    }

    // Requirements and conflicts.
    {
        core::Mod m;
        check(core::parseModManifest(
                  "id = \"x\"\nrequires = [\"a\", \"b\"]\nconflicts = [\"c\"]\ndescription = \"d\"\n", m) &&
                  m.needs.size() == 2 && m.needs[1] == "b" && m.conflicts.size() == 1 && m.description == "d",
              "manifest: lists and the description");
        core::Mod spread;
        check(core::parseModManifest("[mod]\nother = 1\n", spread) &&
                  core::parseModManifest("requires = [\n  \"a\",\n  \"b\",\n]\n", spread) && spread.needs.size() == 2,
              "manifest: other keys ignored, a list over lines");
        check(!core::parseModManifest("id = \"x\nname = \"y\"\n", spread), "manifest: not TOML");
        const fs::path dir = root / "deps";
        write(dir / "base" / "mod.toml", "id = \"base\"\n");
        write(dir / "addon" / "mod.toml", "id = \"addon\"\nrequires = [\"base\"]\n");
        write(dir / "orphan" / "mod.toml", "id = \"orphan\"\nrequires = [\"gone\"]\n");
        write(dir / "rival" / "mod.toml", "id = \"rival\"\nconflicts = [\"addon\"]\n");
        warnings.clear();
        found = core::findMods(dir.string(), &warnings);
        check(found.size() == 2 && found[0].id == "addon" && found[1].id == "base" && warnings.size() == 3,
              "requirements: a missing one and a conflict left out, a late requirement reported");
    }

    // The tree: packs to any depth, a pack that is a mod too, a mod's own
    // folders not listed.
    {
        const fs::path dir = root / "tree";
        write(dir / "ex" / "mod.toml", "id = \"ex\"\nname = \"Engstrom eXtended\"\n");
        write(dir / "ex" / "config" / "a.toml", "");
        write(dir / "ex" / "cars" / "x" / "car.txt", "");
        write(dir / "ex" / "mods" / "Rally" / "Gravel" / "mod.toml", "id = \"gravel\"\n");
        write(dir / "ex" / "mods" / "Rally" / "Forest" / "mod.toml", "id = \"forest\"\nrequires = [\"gravel\"]\n");
        write(dir / "ex" / "mods" / "Rally" / "Forest" / "scripts" / "f.txt", "");
        write(dir / "loose" / "mod.toml", "id = \"loose\"\nconflicts = [\"gravel\"]\n");
        write(dir / "bad" / "mod.toml", "id = \"bad\n");
        write(dir / "empty" / "readme.txt", "");
        const std::vector<core::ModNode> tree = core::scanMods(dir.string());
        check(tree.size() == 3 && tree[0].path == "bad" && tree[1].path == "ex" && tree[2].path == "loose",
              "tree: the top's mods and packs by name; a folder with no mod left out");
        const core::ModNode& ex = tree[1];
        check(ex.isMod && ex.name == "Engstrom eXtended" && ex.children.size() == 1 &&
                  ex.children[0].path == "ex/mods/Rally" && !ex.children[0].isMod &&
                  ex.children[0].children.size() == 2 && ex.children[0].children[0].path == "ex/mods/Rally/Forest" &&
                  ex.children[0].children[1].path == "ex/mods/Rally/Gravel",
              "tree: a mod that is a pack, a pack inside it, its mods by name; content folders not listed");
        check(tree[0].isMod && tree[0].manifest.kind == core::ModProblem::Kind::Manifest,
              "tree: an unreadable manifest is listed, with its problem");
        const std::vector<std::string> paths = core::modPaths(tree);
        check(paths.size() == 5 && paths[0] == "bad" && paths[1] == "ex" && paths[2] == "ex/mods/Rally/Forest" &&
                  paths[3] == "ex/mods/Rally/Gravel" && paths[4] == "loose",
              "tree: every mod's path, a pack's own first");
        check(core::findModNode(tree, "EX\\mods\\rally\\gravel") == &ex.children[0].children[1],
              "tree: a node by path, case and slashes ignored");

        // Everything asked for: the bad manifest, the late requirement and
        // the conflict reported per mod.
        core::ModSet set = core::resolveMods(tree, paths);
        check(set.loaded.size() == 3 && set.loaded[0].id == "ex" && set.loaded[1].id == "forest" &&
                  set.loaded[2].id == "gravel" && set.loaded[2].path == "ex/mods/Rally/Gravel" &&
                  set.leftOut.size() == 2 && set.problem("bad") &&
                  set.problem("bad")->kind == core::ModProblem::Kind::Manifest && set.problem("loose") &&
                  set.problem("loose")->kind == core::ModProblem::Kind::Conflicts &&
                  set.problem("loose")->detail == "gravel" && set.warnings.size() == 1,
              "resolve: what can load does; each left out with its problem");
        set = core::resolveMods(tree, {"ex/mods/Rally/Forest", "nowhere", "ex", "ex/mods/Rally"});
        check(set.loaded.size() == 1 && set.loaded[0].id == "ex" && set.problem("ex/mods/rally/forest") &&
                  set.problem("ex/mods/rally/forest")->kind == core::ModProblem::Kind::Needs &&
                  set.problem("ex/mods/rally/forest")->detail == "gravel" && set.warnings.size() == 2,
              "resolve: a missing requirement; a path not there and a pack that is no mod warned");

        // No file: every mod enabled, in the tree's order, none new.
        check(!core::readLoadOrder(dir.string()), "load order: none yet");
        std::vector<core::LoadOrderEntry> order = core::loadOrder(tree, std::nullopt);
        check(order.size() == 5 && order[1].path == "ex" && order[4].path == "loose" &&
                  std::all_of(order.begin(), order.end(),
                              [](const core::LoadOrderEntry& e) { return e.enabled && !e.isNew; }),
              "load order: without the file, every mod enabled in the tree's order");

        // Written (one switched off) and read back.
        check(core::writeLoadOrder(dir.string(), {{"ex/mods/Rally/Gravel", true}, {"ex", true}, {"bad", false}}),
              "load order: written");
        const auto file = core::readLoadOrder(dir.string());
        check(file && file->size() == 3 && (*file)[0].path == "ex/mods/Rally/Gravel" && (*file)[1].path == "ex" &&
                  (*file)[2].path == "bad" && (*file)[0].enabled && !(*file)[2].enabled,
              "load order: read back as TOML");

        // Mods installed since: enabled, new, after the file's; gravel,
        // inside ex, after it.
        order = core::loadOrder(tree, file);
        check(order.size() == 5 && order[0].path == "ex" && order[1].path == "ex/mods/Rally/Gravel" &&
                  !order[1].isNew && order[2].path == "bad" && !order[2].enabled &&
                  order[3].path == "ex/mods/Rally/Forest" && order[3].isNew && order[3].enabled &&
                  order[4].path == "loose" && order[4].isNew,
              "load order: the file's order, then new mods enabled");
        const std::vector<std::string> on = core::enabledPaths(order);
        check(on.size() == 4 && on[0] == "ex" && on[1] == "ex/mods/Rally/Gravel" && on[2] == "ex/mods/Rally/Forest",
              "load order: the enabled paths in order");
        std::vector<std::string> w;
        const std::vector<core::Mod> loaded = core::findMods(dir.string(), &w);
        check(loaded.size() == 3 && loaded[0].id == "ex" && loaded[1].id == "gravel" && loaded[2].id == "forest" &&
                  w.size() == 1,
              "load order: findMods follows it (the new conflicting one left out)");

        // A name with a quote and a backslash survives the round trip.
        {
            const fs::path odd = root / "odd";
            check(core::writeLoadOrder(odd.string(), {{"a \"b\" \\ c", false}}), "load order: an odd name written");
            const auto back = core::readLoadOrder(odd.string());
            check(back && back->size() == 1 && (*back)[0].path == "a \"b\" \\ c" && !(*back)[0].enabled,
                  "load order: an odd name read back");
        }

        // A file that is not TOML: reported, every mod loads.
        write(dir / "load-order.toml", "[[mod]\npath = \n");
        std::string error;
        check(!core::readLoadOrder(dir.string(), &error) && !error.empty(), "load order: not TOML, reported");
    }

    // The generation: each setLayers moves it on.
    {
        const unsigned before = core::layersGeneration();
        core::setLayers(layers);
        check(core::layersGeneration() == before + 1, "generation: moved on by setLayers");
    }

    fs::remove_all(root);
    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
