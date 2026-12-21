// A mod read from its zip (core/zip_tree) against the same mod unpacked:
// everything that reads a mod must find the same in both.

#include "core/game_files.h"
#include "core/layers.h"
#include "core/mod_tree.h"
#include "core/sound_files.h"
#include "core/storage.h"
#include "core/text.h"
#include "core/zip.h"
#include "core/zip_tree.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace storage = core::storage;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::vector<uint8_t> bytes(const std::string& s) {
    return {s.begin(), s.end()};
}

void write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

// `path` with the mods folder it is under, and the zip in it, cut off.
std::string inMods(std::string path, const std::string& mods) {
    std::replace(path.begin(), path.end(), '\\', '/');
    if (path.compare(0, mods.size(), mods) == 0) path = path.substr(mods.size());
    const std::string zip = std::string("/@") + core::kZippedMod;
    if (const size_t at = path.find(zip); at != std::string::npos) path.erase(at, zip.size());
    return core::toLower(path);
}

std::string text(const std::string& path) {
    const auto data = storage::readAll(path);
    return data ? std::string(data->begin(), data->end()) : "(none)";
}

// The nodes and all they hold, as text.
void describe(const std::vector<core::ModNode>& nodes, const std::string& mods, std::string& out) {
    for (const core::ModNode& n : nodes) {
        out += n.path + "|" + n.name + "|" + n.mod.id + "|" + n.mod.version + "|" + inMods(n.mod.folder, mods) + "|" +
               std::to_string(n.mod.options.size()) + "|" + core::describe(n.manifest) + "\n";
        describe(n.children, mods, out);
    }
}

// Every file below `folder`, its size and what is in it.
void readTree(const std::string& folder, const std::string& path, std::vector<std::string>& out) {
    for (const std::string& name : storage::list(folder)) {
        const std::string at = folder + "/" + name;
        if (storage::isFolder(at)) {
            readTree(at, path + "/" + name, out);
        } else {
            const std::string data = text(at);
            out.push_back(path + "/" + name + " " + std::to_string(data.size()) + " " +
                          std::to_string(std::hash<std::string>{}(data)));
        }
    }
}

// All the game reads of the mods in `mods`, as text: the tree, what loads
// with which overlays, and each way of reading files.
std::string everything(const std::string& mods, const std::vector<std::string>& folders) {
    std::string out;
    describe(core::scanMods(mods), mods, out);
    std::vector<std::string> warnings;
    core::Layers layers;
    layers.portDir = mods + "/no-port";
    layers.mods = core::findMods(mods, &warnings);
    for (const std::string& w : warnings) out += "warning: " + w + "\n";
    for (const core::Mod& m : layers.mods) {
        out += "loaded " + m.id;
        for (const std::string& f : m.folders()) out += " " + inMods(f, mods);
        out += "\n";
    }
    core::setLayers(layers);
    for (const std::string& folder : folders) {
        for (const auto& f : core::GameFiles::modFiles(folder)) {
            out += "file " + f.mod + " " + inMods(f.path, mods) + " " + text(f.path).substr(0, 40) + "\n";
        }
        for (const auto& s : core::soundFiles(folder))
            out += "sound " + s.id + " " + inMods(s.path, mods) + " " + text(s.path).substr(0, 40) + "\n";
    }
    for (const char* name : {"ui.toml", "frontend.toml", "strings.toml", "none.toml"}) {
        for (const auto& c : core::GameFiles::readConfigLayers(name))
            out += "config " + c.source + ": " + c.text + "\n";
        const auto one = core::GameFiles::readConfig(name);
        out += std::string("last ") + name + ": " + (one ? std::string(one->begin(), one->end()) : "(none)") + "\n";
    }
    core::GameFiles files(mods + "/no-game");
    for (const char* name : {"UI/Windows/hud.txt", "ui/none.txt", "movies/intro.mp4"}) {
        const auto loose = files.readLoose(name);
        const auto layered = files.findLayered(name);
        out += std::string("loose ") + name + ": " + (loose ? std::string(loose->begin(), loose->end()) : "(none)") +
               " at " + (layered ? core::toLower(inMods(*layered, mods)) : "(none)") + "\n";
    }
    core::setLayers({});
    return out;
}

// Prints the first line that differs.
bool same(const std::string& a, const std::string& b) {
    if (a == b) return true;
    size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    const size_t line = i == 0 ? 0 : a.rfind('\n', i - 1) + 1;
    std::printf("  unpacked: %s\n  zipped:   %s\n", a.substr(line, 300).c_str(), b.substr(line, 300).c_str());
    return false;
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "engstrom_zip_mod_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    std::string error;

    // A mod with one of everything, and a mod of its own deeper than the
    // Vita's file system goes.
    std::string big(300 * 1024, 'x');
    uint32_t random = 1;  // (hard to pack: more than one piece of the zip)
    for (char& c : big) c = char((random = random * 1664525u + 1013904223u) >> 24);
    const std::vector<std::pair<std::string, std::vector<uint8_t>>> files = {
        {"mod.toml", bytes("id = \"pack\"\nname = \"A pack\"\nversion = \"1.2\"\n")},
        {"config/ui.toml", bytes("# the pack's\n")},
        {"Music/song.ogg", bytes(big)},
        {"music/Other.mp3", bytes("mp3")},
        {"movies/intro.mp4", bytes(big)},
        {"mods/HUDs/mod.toml", bytes("id = \"huds\"\n[[option]]\nid = \"design\"\nchoices = [\"arc\", \"dash\"]\n")},
        {"mods/HUDs/ui/windows/hud.txt", bytes("own")},
        {"mods/HUDs/options/design/arc/ui/windows/hud.txt", bytes("arc")},
        {"mods/HUDs/options/design/dash/ui/windows/hud.txt", bytes("dash")},
        {"mods/HUDs/options/design/dash/config/ui.toml", bytes("# dash\n")},
        {"mods/HUDs/parts/b.txt", bytes("part b")},
        {"mods/HUDs/parts/A.txt", bytes("")},
        {"mods/Broken/mod.toml", bytes("id = [[[")},
    };
    const std::string order =
        "[[mod]]\npath = \"ex\"\n[[mod]]\npath = \"ex/mods/HUDs\"\noptions = { design = \"dash\" }\n";
    const auto compare = [&](const std::string& zip, const std::string& load, const std::vector<std::string>& folders,
                             const std::string& name) {
        const fs::path plain = dir / name / "plain" / "mods", zipped = dir / name / "zipped" / "mods";
        fs::create_directories(plain);
        fs::create_directories(zipped / "ex");
        std::string why;
        check(core::unpackZip(zip, (plain / "ex").string(), core::ZipLimits{}, &why), "unpacked");
        // (a zip of one folder: the installer puts that in mods/)
        if (!fs::exists(plain / "ex" / "mod.toml")) {
            const fs::path inside = fs::directory_iterator(plain / "ex")->path();
            fs::rename(inside, dir / name / "inside");
            fs::remove(plain / "ex");
            fs::rename(dir / name / "inside", plain / "ex");
        }
        fs::copy_file(zip, zipped / "ex" / core::kZippedMod);
        write(plain / "load-order.toml", load);
        write(zipped / "load-order.toml", load);
        const std::string a = plain.generic_string(), b = zipped.generic_string();
        const std::string plainAll = everything(a, folders), zippedAll = everything(b, folders);
        check(same(plainAll, zippedAll), "everything read of the mods the same");
        std::vector<std::string> plainFiles, zippedFiles;
        readTree(a + "/ex", "", plainFiles);
        const std::vector<core::ModNode> tree = core::scanMods(b);
        if (!tree.empty()) readTree(tree[0].mod.folder, "", zippedFiles);
        std::sort(plainFiles.begin(), plainFiles.end());
        std::sort(zippedFiles.begin(), zippedFiles.end());
        std::printf("  %zu files\n", plainFiles.size());
        check(!plainFiles.empty() && plainFiles == zippedFiles, "every file the same");
        return zippedAll;
    };

    const fs::path zip = dir / "pack.zip";
    // (Names of one case on a file system that tells case apart.)
    std::vector<std::pair<std::string, std::vector<uint8_t>>> oneCase = files;
    for (auto& f : oneCase) {
        if (f.first == "Music/song.ogg") f.first = "music/song.ogg";
    }
    check(core::writeZip(zip.string(), oneCase), "a zip of a mod");
    const std::string all = compare(zip.string(), order, {"parts", "music", "effects"}, "made");
    check(all.find("loaded huds /ex/mods/huds /ex/mods/huds/options/design/dash\n") != std::string::npos,
          "the chosen option's overlay in the zip");
    check(all.find("loose UI/Windows/hud.txt: dash") != std::string::npos, "a file asked for in another case");
    check(all.find("sound pack/song.ogg") != std::string::npos && all.find("file huds") != std::string::npos,
          "sounds and fragments found");
    check(all.find("ex/mods/Broken") != std::string::npos, "a broken mod.toml in the zip told");

    // One folder in the zip; two spellings of a folder are one.
    std::vector<std::pair<std::string, std::vector<uint8_t>>> inFolder;
    for (const auto& f : files) inFolder.push_back({"Top/" + f.first, f.second});
    check(core::writeZip((dir / "top.zip").string(), inFolder), "a zip of one folder");
    const auto tree = core::openZippedMod((dir / "top.zip").string(), &error);
    check(tree && tree->kind("mod.toml") == storage::Kind::File && tree->list("MUSIC").size() == 2 &&
              tree->list("").size() == 5 && tree->kind("mods/HUDs/options") == storage::Kind::Folder &&
              tree->kind("nothing") == storage::Kind::None,
          "one folder in the zip: its top; a folder spelled twice is one");

    // Reading about in a file, as a movie's decoder does.
    if (tree) {
        const auto file = tree->open("movies/intro.mp4");
        std::string got(1000, 0);
        bool right = file && file->size() == big.size();
        for (const size_t at : {size_t(200000), size_t(10), size_t(1010), big.size() - 1000, size_t(0)}) {
            right = right && file->readAt(at, got.data(), got.size()) && got == big.substr(at, got.size());
        }
        check(right, "read at any place, back and forth");
        check(file && !file->readAt(big.size() - 10, got.data(), 11) && file->readAt(5, got.data(), 5) &&
                  got.substr(0, 5) == big.substr(5, 5),
              "past the end refused, and still readable");
    }

    // Damage: a byte of a file's data changed.
    {
        std::ifstream in(zip, std::ios::binary);
        std::string raw{std::istreambuf_iterator<char>(in), {}};
        const size_t at = raw.find("movies/intro.mp4");
        raw[at + 16 + 2000] = char(raw[at + 16 + 2000] ^ 0x55);
        write(dir / "damaged.zip", raw);
        const auto damaged = core::openZippedMod((dir / "damaged.zip").string(), &error);
        const auto file = damaged ? damaged->open("movies/intro.mp4") : nullptr;
        std::string got(big.size(), 0);
        check(file && !file->readAt(0, got.data(), got.size()), "a damaged file is not read");
    }

    // Scanned again and again, as the MODS screen does.
    {
        const std::string mods = (dir / "again" / "mods").generic_string();
        fs::create_directories(mods + "/ex");
        fs::copy_file(zip, mods + "/ex/" + core::kZippedMod);
        const size_t first = core::modPaths(core::scanMods(mods)).size();
        check(first == 3 && core::modPaths(core::scanMods(mods)).size() == first, "scanned twice: the same mods");
    }

    // Zips that hold no mod.
    write(dir / "bad" / "mods" / "ex" / core::kZippedMod, "not a zip");
    const auto bad = core::scanMods((dir / "bad" / "mods").string());
    check(bad.size() == 1 && bad[0].isMod && bad[0].manifest.kind == core::ModProblem::Kind::Manifest &&
              core::findMods((dir / "bad" / "mods").string()).empty(),
          "not a zip: listed with its problem, not loaded");
    core::writeZip((dir / "unsafe.zip").string(), {{"mod.toml", {}}, {"../out.txt", bytes("x")}});
    check(!core::openZippedMod((dir / "unsafe.zip").string(), &error) && error.find("unsafe") != std::string::npos,
          "an unsafe name: refused");
    core::writeZip((dir / "two.zip").string(), {{"a/mod.toml", {}}, {"b/x.txt", bytes("x")}});
    check(!core::openZippedMod((dir / "two.zip").string(), &error), "two folders and no mod.toml on top: refused");

    // A real mod's zip (ENGSTROM_TEST_MOD_ZIP, with ENGSTROM_TEST_LOAD_ORDER).
    if (const char* real = std::getenv("ENGSTROM_TEST_MOD_ZIP")) {
        std::string load;
        if (const char* f = std::getenv("ENGSTROM_TEST_LOAD_ORDER")) load = text(f);
        const std::string got =
            compare(real, load,
                    {"cardefs", "parts", "effects", "music", "music/menu", "sounds/ui", "sounds/race", "sounds/cruise"},
                    "real");
        std::printf("%s", got.substr(0, 4000).c_str());
    }

    fs::remove_all(dir, ec);
    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
