// Tests for J1CustomCars' car packages (assets/car/car_package.h): a .j1car
// in mods/ made a mod, and the packages refused whole. The packages are made
// here: the plugin's header and manifest, and a zstd frame of raw (stored)
// blocks, which every zstd decoder reads, so no compressor is needed. A
// level-19 package made by a script from the documented format was imported
// by hand (docs/port/modding.md); one made by the plugin's own packer is
// OPEN: none was at hand.

#include "assets/car/car_package.h"
#include "assets/car/car_defs.h"
#include "assets/car/car_tool_settings.h"
#include "core/layers.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

void put32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}

// A zstd frame holding `data` in raw blocks (no checksum).
std::vector<uint8_t> rawFrame(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out;
    put32(out, 0xFD2FB528);
    out.push_back(0x00);  // no content size, not single segment, no checksum, no dictionary
    out.push_back(0x38);  // window 2^(10 + 7) = 128 KiB
    const size_t kBlock = 64 * 1024;
    size_t at = 0;
    do {
        const size_t n = std::min(kBlock, data.size() - at);
        const bool last = at + n == data.size();
        const uint32_t header = uint32_t(last ? 1 : 0) | (0u << 1) | uint32_t(n) << 3;  // raw block
        out.push_back(uint8_t(header));
        out.push_back(uint8_t(header >> 8));
        out.push_back(uint8_t(header >> 16));
        out.insert(out.end(), data.begin() + std::ptrdiff_t(at), data.begin() + std::ptrdiff_t(at + n));
        at += n;
    } while (at < data.size());
    return out;
}

struct Packed {
    std::string path;
    std::vector<uint8_t> bytes;
};

std::string manifest(const std::string& settings, const std::vector<Packed>& files) {
    std::string m = "J1CAR 1\n" + settings +
                    "[Cardefs]\n[BeginCar] arrow \"ARROW\"\nMANUFACTURER arrowworks USA\nVALUE 50000\n[EndCar]\n"
                    "[EndCardefs]\n[Files]\n";
    for (const Packed& f : files) m += std::to_string(f.bytes.size()) + " " + f.path + "\n";
    return m;
}

void writePackage(const fs::path& path, const std::string& text, const std::vector<Packed>& files, size_t cut = 0) {
    std::vector<uint8_t> out = {'J', '1', 'C', 'A', 'R', 0x1A, 0, 0};
    put32(out, 1);
    put32(out, uint32_t(text.size()));
    out.insert(out.end(), text.begin(), text.end());
    std::vector<uint8_t> data;
    for (const Packed& f : files) data.insert(data.end(), f.bytes.begin(), f.bytes.end());
    const std::vector<uint8_t> frame = rawFrame(data);
    out.insert(out.end(), frame.begin(), frame.end() - std::ptrdiff_t(cut));
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
}

std::vector<uint8_t> bytes(const std::string& s) {
    return {s.begin(), s.end()};
}

std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

} // namespace

int main() {
    core::Layers layers;  // the port's config: the game's car ids
    layers.portDir = fs::path(ENGSTROM_CONFIG_DIR).parent_path().string();
    core::setLayers(layers);

    const fs::path root = fs::temp_directory_path() / "engstrom-car-package-test";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path mods = root / "mods";
    fs::create_directories(mods);

    std::vector<uint8_t> model(200000);  // over one block
    for (size_t i = 0; i < model.size(); ++i) model[i] = uint8_t(i * 7);
    const std::vector<Packed> files = {
        {"cars\\arrow\\models\\arrow_stock.boh", model},
        {"cars\\arrow\\textures\\arrow_body.dds", bytes("DDS texture")},
        {"cars\\arrow\\mesh\\empty.d8m", {}},
        {"scripts\\dynamic_arrow.txt", bytes("[BeginCar]\nName arrow\n[EndCar]\n")},
        {"audio\\cars\\arrow1\\arrow1.cfg", bytes("cfg")},
        {"ui\\textures\\ui_arrowworks.dds", bytes("DDS logo")},
    };
    const std::string settings =
        "Version=1.2.0\nAuthor=Tester\nCarId=arrow\nCarName=Arrow GT\nDrive=4WD\n"
        "UnlockRaces=6\nCareerAI=1\nArcade=0\nManufacturer=arrowworks\n"
        "ManufacturerName=Arrow Works\nSound=arrow1\n";
    writePackage(mods / "arrow.j1car", manifest(settings, files), files);

    std::vector<std::string> notes;
    assets::importCarPackages(mods.string(), &notes);
    const fs::path car = mods / "arrow";
    check(notes.size() == 1 && notes[0].find("installed as mods/arrow") != std::string::npos,
          "import: one car installed");
    check(slurp(car / "cars" / "arrow" / "models" / "arrow_stock.boh") == std::string(model.begin(), model.end()),
          "import: a file over several blocks unpacked whole");
    check(fs::is_regular_file(car / "cars" / "arrow" / "mesh" / "empty.d8m") &&
              fs::file_size(car / "cars" / "arrow" / "mesh" / "empty.d8m") == 0,
          "import: an empty file made");
    check(slurp(car / "scripts" / "dynamic_arrow.txt").find("Name arrow") != std::string::npos &&
              fs::is_regular_file(car / "audio" / "cars" / "arrow1" / "arrow1.cfg") &&
              fs::is_regular_file(car / "ui" / "textures" / "ui_arrowworks.dds"),
          "import: physics, sound and logo where a mod mirrors the install");
    const std::string block = slurp(car / "cardefs" / "arrow.txt");
    check(block.find("[BeginCar] arrow \"Arrow GT\"") != std::string::npos &&
              block.find("DRIVE 4WD") != std::string::npos && block.find("CAREERUNLOCKRACES 6") != std::string::npos &&
              block.find("USEDBYCAREERAI TRUE") != std::string::npos &&
              block.find("ARCADE FALSE") != std::string::npos && block.find("ARCADE FALSE") < block.find("[EndCar]"),
          "import: the cardefs block with the settings as OpenJuice's keys");
    // Read back as Engstrom reads them.
    const std::string blockText = slurp(car / "cardefs" / "arrow.txt");
    const assets::CarDefs defs = assets::parseCarDefs(std::vector<uint8_t>(blockText.begin(), blockText.end()));
    const assets::CarDef* arrow = defs.find("arrow");
    check(arrow && arrow->displayName == "Arrow GT" && arrow->drive == assets::CarDef::Drive::All &&
              arrow->careerUnlockRaces == 6 && arrow->usedByCareerAI && !arrow->arcade &&
              arrow->manufacturer == "arrowworks",
          "import: the block reads back with the package's settings");
    const auto makes = assets::parseToolManufacturers(
        slurp(car / "plugins" / "J1CustomCars" / "custom_manufacturers.ini"), "custom_manufacturers.ini");
    check(makes.size() == 1 && makes[0].id == "arrowworks" && makes[0].name == "Arrow Works",
          "import: the custom make reads back");
    core::Mod manifestRead;
    check(core::parseModManifest(slurp(car / "mod.toml"), manifestRead, nullptr) && manifestRead.id == "j1car-arrow" &&
              manifestRead.version == "1.2.0",
          "import: a mod.toml Engstrom reads");
    check(!fs::exists(root / "mod-downloads" / "j1car"), "import: nothing left in the work folder");

    notes.clear();
    fs::remove(car / "cars" / "arrow" / "mesh" / "empty.d8m");
    assets::importCarPackages(mods.string(), &notes);
    check(notes.empty() && !fs::exists(car / "cars" / "arrow" / "mesh" / "empty.d8m"),
          "import: the same package again changes nothing");

    // Refused whole: nothing written.
    const auto refused = [&](const char* name, const std::string& text, const std::vector<Packed>& f, size_t cut,
                             const char* what) {
        fs::remove_all(mods, ec);
        fs::create_directories(mods);
        writePackage(mods / name, text, f, cut);
        std::vector<std::string> n;
        assets::importCarPackages(mods.string(), &n);
        bool empty = true;
        for (const auto& e : fs::directory_iterator(mods)) empty = empty && e.path().extension() == ".j1car";
        check(n.size() == 1 && n[0].find("not installed") != std::string::npos && empty, what);
    };
    std::vector<Packed> outside = files;
    outside.push_back({"cars\\other\\models\\x.boh", bytes("x")});
    refused("a.j1car", manifest(settings, outside), outside, 0, "refused: a file in another car's folder");
    std::vector<Packed> climb = files;
    climb.push_back({"cars\\arrow\\..\\..\\evil.boh", bytes("x")});
    refused("b.j1car", manifest(settings, climb), climb, 0, "refused: a path that climbs out");
    std::vector<Packed> program = files;
    program.push_back({"cars\\arrow\\models\\tool.boh", bytes("MZ\x90\x00 a program")});
    refused("c.j1car", manifest(settings, program), program, 0, "refused: a program under a model's name");
    std::vector<Packed> script = files;
    script.push_back({"scripts\\autorun.bat", bytes("echo")});
    refused("d.j1car", manifest(settings, script), script, 0, "refused: a file a car does not need");
    refused("e.j1car", manifest(settings, files), files, 50, "refused: its data cut short");
    std::string viper = settings;
    viper.replace(viper.find("CarId=arrow"), 11, "CarId=viper");
    std::vector<Packed> viperFiles = {{"scripts\\dynamic_viper.txt", bytes("x")}};
    refused("f.j1car", manifest(viper, viperFiles), viperFiles, 0, "refused: one of the game's cars");
    std::string other = manifest(settings, files);
    other.replace(other.find("[BeginCar] arrow"), 16, "[BeginCar] viper");
    refused("h.j1car", other, files, 0, "refused: a game car's block under the package's id");
    std::string two = manifest(settings, files);
    two.replace(two.find("[EndCardefs]"), 12, "[BeginCar] viper\n[EndCar]\n[EndCardefs]");
    refused("i.j1car", two, files, 0, "refused: a second block");
    std::string sizes = manifest(settings, files);
    sizes.replace(sizes.find("11 cars"), 2, "12");
    refused("g.j1car", sizes, files, 0, "refused: sizes that do not add up to the data");

    // Arcade without its line: on for packages from before plugin 0.9.0 (or no version), off since.
    const auto arcadeOf = [&](const std::string& lines) {
        std::string m = manifest(lines + "CarId=arrow\n", {files[0]});
        const auto pkg = assets::parseCarPackageManifest(m, {}, nullptr);
        return pkg ? int(pkg->arcade) : -1;  // -1: refused
    };
    check(arcadeOf("") == 1 && arcadeOf("PluginVersion=0.8.12\n") == 1 && arcadeOf("PluginVersion=0.9.0\n") == 0 &&
              arcadeOf("PluginVersion=1.0\n") == 0 && arcadeOf("PluginVersion=1.0\nArcade=1\n") == 1,
          "manifest: Arcade's default by the plugin's version");
    // Quotes in names dropped: the game's files have no escapes.
    std::string quotes = settings;
    quotes.replace(quotes.find("CarName=Arrow GT"), 16, "CarName=Arrow \"GT\"");
    const auto q = assets::parseCarPackageManifest(manifest(quotes, files), {}, nullptr);
    const fs::path qDir = root / "quotes";
    fs::create_directories(qDir);
    check(q && assets::writeCarPackageMod(*q, qDir.string(), nullptr) &&
              slurp(qDir / "cardefs" / "arrow.txt").find("[BeginCar] arrow \"Arrow GT\"") != std::string::npos,
          "import: a name's quotes dropped");

    // A folder of that name the player made: left alone.
    fs::remove_all(mods, ec);
    fs::create_directories(mods / "arrow");
    std::ofstream(mods / "arrow" / "mine.txt") << "mine";
    writePackage(mods / "arrow.j1car", manifest(settings, files), files);
    notes.clear();
    assets::importCarPackages(mods.string(), &notes);
    check(notes.size() == 1 && notes[0].find("left as it is") != std::string::npos &&
              !fs::exists(mods / "arrow" / "mod.toml"),
          "import: a folder not from a package is left alone");

    fs::remove_all(root, ec);
    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
