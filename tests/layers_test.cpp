// Tests for core::GameFiles' layers (docs/port/modding.md): mods above the
// install, in load order; the port's config/; finding mods and packs.

#include "core/layers.h"
#include "assets/frontend/high_scores.h"
#include "assets/track/intro_camera.h"
#include "core/game_files.h"
#include "game/race/weather.h"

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

    // A load order: only what it lists, in its order.
    write(mods / "load-order.txt", "# first loaded first\nbeta\nalpha\npack/gamma\nmissing\n");
    warnings.clear();
    found = core::findMods(mods.string(), &warnings);
    check(found.size() == 3 && found[0].id == "beta" && found[1].id == "alpha" && found[2].id == "gamma" &&
              warnings.size() == 2,
          "load order: its order, a pack's mod by path; a missing one and beta's late requirement reported");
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

    // Requirements and conflicts.
    {
        core::Mod m;
        check(core::parseModManifest(
                  "id = \"x\"\nrequires = [\"a\", \"b\"]\nconflicts = [\"c\"]\ndescription = \"d\"\n", m) &&
                  m.requires.size() == 2 && m.requires[1] == "b" && m.conflicts.size() == 1 && m.description == "d",
              "manifest: lists and the description");
        core::Mod spread;
        check(core::parseModManifest("[mod]\nother = 1\n", spread) &&
                  core::parseModManifest("requires = [\n  \"a\",\n  \"b\",\n]\n", spread) &&
                  spread.requires.size() == 2,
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

    fs::remove_all(root);
    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
