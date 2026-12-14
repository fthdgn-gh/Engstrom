#include "assets/car/car_package.h"

#include "assets/car/car_tool_settings.h"
#include "core/log.h"
#include "core/text.h"
#include "core/zip.h"

#include <zstd.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace assets {

namespace {

namespace fs = std::filesystem;

constexpr char kMagic[8] = {'J', '1', 'C', 'A', 'R', 0x1A, 0, 0};
constexpr uint32_t kHeader = 16;             // magic, format (1), the manifest's size
constexpr uint32_t kMaxManifest = 1u << 20;  // 1 MiB of text
constexpr size_t kMaxFiles = 20000;
constexpr uint64_t kMaxFile = 256ull << 20;  // a file
constexpr uint64_t kMaxTotal = 1ull << 30;   // all of them
constexpr int kWindowLog = 27;               // the plugin's 128 MB window, zstd's largest every decoder takes

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

bool endsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

bool plainName(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    });
}

bool oneOf(const std::string& lowerPath, std::initializer_list<const char*> extensions) {
    return std::any_of(extensions.begin(), extensions.end(), [&](const char* e) { return endsWith(lowerPath, e); });
}

// Whether `path` (lower case, '/') is a file a car's package may hold.
bool allowedPath(const std::string& p, const CarPackage& pkg) {
    const std::string id = core::toLower(pkg.carId);
    const auto under = [&](const std::string& folder) { return p.rfind(folder, 0) == 0 && p.size() > folder.size(); };
    if (under("cars/" + id + "/") || under("cars/" + id + "_ui/"))
        return oneOf(p, {".boh", ".d8m", ".ocd", ".pmd", ".ddt", ".dds"});
    if (p == "scripts/dynamic_" + id + ".txt") return true;
    for (const std::string& sound : pkg.sounds) {
        const std::string folder = "audio/cars/" + core::toLower(sound) + "/";
        if (under(folder) && p.find('/', folder.size()) == std::string::npos)
            return oneOf(p, {".cfg", ".rev", ".vol", ".dat", ".wav"});
    }
    if (!pkg.manufacturer.empty()) {
        const std::string logo = "ui/textures/ui_" + core::toLower(pkg.manufacturer);
        if (p == logo + ".ddt" || p == logo + ".dds") return true;
    }
    return false;
}

#if !defined(__vita__) && !defined(__psp__)  // unpacking is off there
// A program, an archive or a script under a car file's name.
bool looksForeign(const uint8_t* b, size_t n) {
    const auto starts = [&](const char* sig, size_t len) { return n >= len && std::memcmp(b, sig, len) == 0; };
    return starts("MZ", 2) ||
           starts(
               "\x7f"
               "ELF",
               4) ||
           starts("PK\x03\x04", 4) || starts("#!", 2) || starts("Rar!", 4) || starts("7z\xbc\xaf", 4) ||
           starts("\xca\xfe\xba\xbe", 4) || starts("\xcf\xfa\xed\xfe", 4);
}
#endif

// A name in the game's text files: quotes have no escapes there, so a
// name's own quotes are dropped.
std::string gameQuoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c != '"') out += c;
    }
    return out + "\"";
}

// Whether version `a` comes before `b`, part by part ("0.8.12" < "0.9.0").
bool versionBefore(const std::string& a, const std::string& b) {
    std::istringstream x(a), y(b);
    std::string p, q;
    for (;;) {
        const bool more = bool(std::getline(x, p, '.')), moreB = bool(std::getline(y, q, '.'));
        if (!more && !moreB) return false;
        const long m = more ? std::atol(p.c_str()) : 0, n = moreB ? std::atol(q.c_str()) : 0;
        if (m != n) return m < n;
    }
}

// A TOML string.
std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string readSmall(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

void clear(const fs::path& p) {
    std::error_code ec;
    fs::remove_all(p, ec);
}

} // namespace

std::optional<CarPackage> parseCarPackageManifest(const std::string& text, const std::vector<std::string>& stock,
                                                  std::string* error) {
    const auto refuse = [&](const std::string& why) -> std::optional<CarPackage> {
        fail(error, why);
        return std::nullopt;
    };
    CarPackage pkg;
    std::istringstream lines(text);
    std::string line;
    if (!std::getline(lines, line) || trim(line) != "J1CAR 1") return refuse("not a J1CAR 1 manifest");
    bool arcadeGiven = false;
    enum class Part { Settings, Cardefs, Files } part = Part::Settings;
    std::set<std::string> seen;
    uint64_t total = 0;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = trim(line);
        if (part == Part::Cardefs) {
            if (t == "[EndCardefs]") {
                part = Part::Settings;
            } else {
                pkg.cardefs += line + "\n";
            }
            continue;
        }
        if (t.empty()) continue;
        if (t == "[Cardefs]") {
            part = Part::Cardefs;
            continue;
        }
        if (t == "[Files]") {
            part = Part::Files;
            continue;
        }
        if (part == Part::Files) {
            const size_t space = t.find(' ');
            if (space == std::string::npos) return refuse("a file line without a size: " + t);
            const std::string sizeText = t.substr(0, space);
            if (sizeText.empty() || sizeText.size() > 12 ||
                !std::all_of(sizeText.begin(), sizeText.end(), [](char c) { return c >= '0' && c <= '9'; }))
                return refuse("a file's size is not a number: " + t);
            CarPackage::File f;
            f.size = std::stoull(sizeText);
            f.path = t.substr(space + 1);
            std::replace(f.path.begin(), f.path.end(), '\\', '/');
            if (!std::all_of(f.path.begin(), f.path.end(), [](char c) { return c >= 32 && c <= 126; }) ||
                !core::safeZipName(f.path))
                return refuse("a file name that is not a plain relative path: " + f.path);
            if (!seen.insert(core::toLower(f.path)).second) return refuse("a file named twice: " + f.path);
            if (f.size > kMaxFile) return refuse("a file over 256 MiB: " + f.path);
            total += f.size;
            pkg.files.push_back(std::move(f));
            if (pkg.files.size() > kMaxFiles || total > kMaxTotal) return refuse("too many files or bytes");
            continue;
        }
        const size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = core::toLower(trim(t.substr(0, eq))), value = trim(t.substr(eq + 1));
        if (key == "carid")
            pkg.carId = value;
        else if (key == "carname")
            pkg.carName = value;
        else if (key == "version")
            pkg.version = value;
        else if (key == "author")
            pkg.author = value;
        else if (key == "pluginversion")
            pkg.pluginVersion = value;
        else if (key == "drive")
            pkg.drive = core::toUpper(value);
        else if (key == "unlockraces" && !value.empty())
            pkg.unlockRaces = std::max(0, std::atoi(value.c_str()));
        else if (key == "careerai")
            pkg.careerAI = value == "1" || core::toLower(value) == "true";
        else if (key == "arcade") {
            arcadeGiven = true;
            pkg.arcade = !(value == "0" || core::toLower(value) == "false");
        } else if (key == "manufacturer")
            pkg.manufacturer = value;
        else if (key == "manufacturername")
            pkg.manufacturerName = value;
        else if (key == "sound" && !value.empty())
            pkg.sounds.push_back(value);
    }
    // Without the line: packages from before the setting (plugin 0.9.0) put the car in the arcade.
    if (!arcadeGiven) pkg.arcade = pkg.pluginVersion.empty() || versionBefore(pkg.pluginVersion, "0.9.0");
    if (!plainName(pkg.carId)) return refuse("the car id is not plain letters, digits and _");
    for (const std::string& s : stock) {
        if (core::toLower(s) == core::toLower(pkg.carId)) return refuse(pkg.carId + " is one of the game's cars");
    }
    if (!pkg.manufacturer.empty() && !plainName(pkg.manufacturer)) return refuse("the make's name is not plain");
    for (const std::string& s : pkg.sounds) {
        if (!plainName(s)) return refuse("a sound folder's name is not plain: " + s);
    }
    if (!pkg.drive.empty() && pkg.drive != "FWD" && pkg.drive != "RWD" && pkg.drive != "4WD")
        return refuse("Drive " + pkg.drive + " is not FWD, RWD or 4WD");
    {
        // One block, for this car: a package must not bring a game car's block under another name.
        const size_t begin = pkg.cardefs.find("[BeginCar]");
        if (begin == std::string::npos || pkg.cardefs.find("[EndCar]") == std::string::npos)
            return refuse("no [BeginCar] block");
        if (pkg.cardefs.find("[BeginCar]", begin + 1) != std::string::npos ||
            pkg.cardefs.find("[EndCar]") != pkg.cardefs.rfind("[EndCar]"))
            return refuse("more than one [BeginCar] block");
        std::istringstream head(pkg.cardefs.substr(begin + 10, pkg.cardefs.find('\n', begin) - begin - 10));
        std::string blockId;
        head >> blockId;
        if (core::toLower(blockId) != core::toLower(pkg.carId))
            return refuse("its block is for " + blockId + ", not " + pkg.carId);
    }
    if (!std::all_of(pkg.cardefs.begin(), pkg.cardefs.end(),
                     [](char c) { return c == '\n' || c == '\r' || c == '\t' || (c >= 32 && c <= 126); }))
        return refuse("the cardefs block holds characters the game cannot read");
    for (const CarPackage::File& f : pkg.files) {
        if (!allowedPath(core::toLower(f.path), pkg)) return refuse("a file a car does not need: " + f.path);
    }
    if (pkg.files.empty()) return refuse("no files");
    return pkg;
}

std::optional<CarPackage> readCarPackage(const std::string& path, const std::vector<std::string>& stock,
                                         std::string* error) {
    std::ifstream in(fs::path(path), std::ios::binary);
    if (!in) {
        fail(error, "cannot be opened");
        return std::nullopt;
    }
    std::array<uint8_t, kHeader> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), kHeader) || std::memcmp(header.data(), kMagic, 8) != 0) {
        fail(error, "not a .j1car package");
        return std::nullopt;
    }
    const auto u32 = [&](size_t at) {
        return uint32_t(header[at]) | uint32_t(header[at + 1]) << 8 | uint32_t(header[at + 2]) << 16 |
               uint32_t(header[at + 3]) << 24;
    };
    if (u32(8) != 1) {
        fail(error, "package format " + std::to_string(u32(8)) + " (1 is read)");
        return std::nullopt;
    }
    const uint32_t size = u32(12);
    if (size == 0 || size > kMaxManifest) {
        fail(error, "its manifest's size is out of range");
        return std::nullopt;
    }
    std::string text(size, '\0');
    if (!in.read(text.data(), size)) {
        fail(error, "it ends in its manifest");
        return std::nullopt;
    }
    auto pkg = parseCarPackageManifest(text, stock, error);
    if (pkg) pkg->dataOffset = kHeader + size;
    return pkg;
}

bool unpackCarPackage(const std::string& path, const CarPackage& pkg, const std::string& dest, std::string* error) {
#if defined(__vita__) || defined(__psp__)
    (void)path, (void)pkg, (void)dest;
    return fail(error, "car packages need 128 MB to unpack: unpack it on a computer and copy the mod");
#else
    const fs::path root = fs::path(dest);
    std::error_code ec;
    if (fs::exists(root, ec)) return fail(error, "the folder to unpack into is there already");
    fs::create_directories(root, ec);
    if (ec) return fail(error, "cannot make " + dest);
    const auto refuse = [&](const std::string& why) {
        clear(root);
        return fail(error, why);
    };
    std::ifstream in(fs::path(path), std::ios::binary);
    if (!in.seekg(std::streamoff(pkg.dataOffset))) return refuse("cannot read its data");
    ZSTD_DCtx* z = ZSTD_createDCtx();
    if (!z) return refuse("out of memory");
    struct Free {
        ZSTD_DCtx* z;
        ~Free() { ZSTD_freeDCtx(z); }
    } freeLater{z};
    ZSTD_DCtx_setParameter(z, ZSTD_d_windowLogMax, kWindowLog);

    std::vector<char> inBuf(ZSTD_DStreamInSize()), outBuf(ZSTD_DStreamOutSize());
    size_t file = 0;
    uint64_t left = pkg.files.empty() ? 0 : pkg.files[0].size;
    std::array<uint8_t, 8> head{};
    size_t headSize = 0;
    std::ofstream out;
    const auto openFile = [&]() -> bool {
        const fs::path target = root / fs::path(pkg.files[file].path);
        fs::create_directories(target.parent_path(), ec);
        out.close();
        out.clear();
        out.open(target, std::ios::binary | std::ios::trunc);
        headSize = 0;
        return bool(out);
    };
    // Files of 0 bytes, then the first with bytes.
    const auto nextFile = [&]() -> bool {
        while (file < pkg.files.size() && left == 0) {
            if (!openFile()) return false;
            out.close();
            if (++file < pkg.files.size()) left = pkg.files[file].size;
        }
        return file >= pkg.files.size() || openFile();
    };
    if (!nextFile()) return refuse("cannot write a file");
    bool frameDone = false;
    while (!frameDone) {
        in.read(inBuf.data(), std::streamsize(inBuf.size()));
        const size_t got = size_t(in.gcount());
        if (got == 0) return refuse("it ends before its data does");
        ZSTD_inBuffer input{inBuf.data(), got, 0};
        for (;;) {
            ZSTD_outBuffer output{outBuf.data(), outBuf.size(), 0};
            const size_t r = ZSTD_decompressStream(z, &output, &input);
            if (ZSTD_isError(r)) return refuse(std::string("its data is damaged (") + ZSTD_getErrorName(r) + ")");
            // The bytes out, file after file.
            size_t at = 0;
            while (at < output.pos) {
                if (file >= pkg.files.size()) return refuse("it holds more data than its files");
                const size_t n = size_t(std::min<uint64_t>(left, output.pos - at));
                const uint8_t* bytes = reinterpret_cast<const uint8_t*>(outBuf.data()) + at;
                if (headSize < head.size()) {
                    const size_t take = std::min(head.size() - headSize, n);
                    std::memcpy(head.data() + headSize, bytes, take);
                    headSize += take;
                    if (looksForeign(head.data(), headSize) && (headSize >= 4 || headSize == pkg.files[file].size))
                        return refuse("it holds a program or an archive: " + pkg.files[file].path);
                }
                out.write(reinterpret_cast<const char*>(bytes), std::streamsize(n));
                if (!out) return refuse("cannot write " + pkg.files[file].path);
                at += n;
                left -= n;
                if (left == 0) {
                    out.close();
                    if (++file < pkg.files.size()) left = pkg.files[file].size;
                    if (!nextFile()) return refuse("cannot write a file");
                }
            }
            if (r == 0) {
                frameDone = true;
                if (input.pos != input.size || in.peek() != std::char_traits<char>::eof())
                    return refuse("it holds more than one frame");
                break;
            }
            // More input wanted, nothing left to flush.
            if (input.pos == input.size && output.pos < output.size) break;
        }
    }
    if (file < pkg.files.size()) return refuse("its data ends before its files do");
    return true;
#endif
}

bool writeCarPackageMod(const CarPackage& pkg, const std::string& dest, std::string* error) {
    const fs::path root = fs::path(dest);
    std::error_code ec;
    const std::string id = core::toLower(pkg.carId);
    {
        std::ofstream m(root / "mod.toml", std::ios::binary | std::ios::trunc);
        m << "# Made by Engstrom from the J1CustomCars package " << quoted(id + ".j1car") << ".\n"
          << "id = " << quoted("j1car-" + id) << "\nname = " << quoted(pkg.carName.empty() ? pkg.carId : pkg.carName)
          << "\nversion = " << quoted(pkg.version.empty() ? "1.0.0" : pkg.version) << "\n";
        if (!pkg.author.empty()) m << "author = " << quoted(pkg.author) << "\n";
        m << "description = " << quoted("A car from a J1CustomCars package (.j1car).") << "\n";
        if (!m) return fail(error, "cannot write mod.toml");
    }
    // The block, the settings as OpenJuice's keys before its [EndCar].
    std::string block = pkg.cardefs;
    if (!pkg.carName.empty()) {
        const size_t begin = block.find("[BeginCar]");
        const size_t end = block.find('\n', begin);
        block.replace(begin, (end == std::string::npos ? block.size() : end) - begin,
                      "[BeginCar] " + pkg.carId + " " + gameQuoted(pkg.carName));
    }
    std::string keys;
    if (!pkg.drive.empty()) keys += "DRIVE " + pkg.drive + "\n";
    if (pkg.unlockRaces) keys += "CAREERUNLOCKRACES " + std::to_string(*pkg.unlockRaces) + "\n";
    if (pkg.careerAI) keys += "USEDBYCAREERAI TRUE\n";
    if (!pkg.arcade) keys += "ARCADE FALSE\n";
    const size_t endCar = block.rfind("[EndCar]");
    block.insert(endCar, keys);
    fs::create_directories(root / "cardefs", ec);
    {
        std::ofstream c(root / "cardefs" / (id + ".txt"), std::ios::binary | std::ios::trunc);
        c << block;
        if (!c) return fail(error, "cannot write the car's cardefs block");
    }
    if (!pkg.manufacturer.empty()) {
        fs::create_directories(root / "plugins" / "J1CustomCars", ec);
        std::ofstream ini(root / "plugins" / "J1CustomCars" / "custom_manufacturers.ini",
                          std::ios::binary | std::ios::trunc);
        ini << "[BeginManufacturer] " << pkg.manufacturer << "\n";
        if (!pkg.manufacturerName.empty()) ini << "Name " << gameQuoted(pkg.manufacturerName) << "\n";
        ini << "[EndManufacturer]\n";
        if (!ini) return fail(error, "cannot write the make");
    }
    return true;
}

void importCarPackages(const std::string& modsDir, std::vector<std::string>* notes) {
    const auto note = [&](const std::string& s) {
        core::logInfo("car packages: " + s);
        if (notes) notes->push_back(s);
    };
    const fs::path mods = fs::path(modsDir);
    std::error_code ec;
    if (!fs::is_directory(mods, ec)) return;
    std::vector<fs::path> packages;
    for (fs::directory_iterator it(mods, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec) && core::toLower(it->path().extension().string()) == ".j1car")
            packages.push_back(it->path());
    }
    std::sort(packages.begin(), packages.end());
    if (packages.empty()) return;
    // Unpacked beside mods/ (the user folder's mod-downloads, as a catalog's
    // mods), so a stopped import never leaves a folder among the mods.
    const fs::path workDir =
        (mods.has_filename() ? mods : mods.parent_path()).parent_path() / "mod-downloads" / "j1car";
    const std::vector<std::string> stock = stockCarIds();
    for (const fs::path& file : packages) {
        const std::string name = file.filename().string();
        std::string why;
        const auto pkg = readCarPackage(file.string(), stock, &why);
        if (!pkg) {
            note(name + ": not installed: " + why);
            continue;
        }
        const std::string id = core::toLower(pkg->carId);
        const uint64_t size = fs::file_size(file, ec);
        const std::string stamp = "package = " + quoted(name) + "\nversion = " + quoted(pkg->version) +
                                  "\nsize = " + std::to_string(size) + "\n";
        const fs::path target = mods / id;
        const fs::path marker = target / kCarPackageMarker;
        if (fs::exists(target, ec)) {
            if (!fs::is_regular_file(marker, ec)) {
                note(name + ": mods/" + id + " is there and is not from a package: left as it is");
                continue;
            }
            if (readSmall(marker).find(stamp) != std::string::npos) continue;  // this package, already in
        }
        const fs::path work = workDir;
        const fs::path fresh = work / id;
        clear(fresh);
        fs::create_directories(work, ec);
        if (!unpackCarPackage(file.string(), *pkg, fresh.string(), &why) ||
            !writeCarPackageMod(*pkg, fresh.string(), &why)) {
            clear(fresh);
            note(name + ": not installed: " + why);
            continue;
        }
        {
            std::ofstream m(fresh / kCarPackageMarker, std::ios::binary | std::ios::trunc);
            m << "# Made by Engstrom from a .j1car in mods/: replaced when the package changes.\n"
                 "# Delete this file to keep the folder as your own.\n"
              << stamp;
        }
        // Swapped in: the old import aside, the new one in its place.
        const fs::path old = work / (id + ".old");
        clear(old);
        const bool had = fs::exists(target, ec);
        if (had) fs::rename(target, old, ec);
        if (ec) {
            clear(fresh);
            note(name + ": mods/" + id + " cannot be replaced (is it open?)");
            continue;
        }
        fs::rename(fresh, target, ec);
        if (ec) {
            std::error_code back;
            if (had) fs::rename(old, target, back);
            clear(fresh);
            note(name + ": cannot put it in mods/");
            continue;
        }
        clear(old);
        note(name + ": " + (had ? "updated" : "installed") + " as mods/" + id + " (" +
             (pkg->carName.empty() ? pkg->carId : pkg->carName) + " " + pkg->version + ")");
    }
    clear(workDir);
}

} // namespace assets
