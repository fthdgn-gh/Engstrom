#pragma once

// J1CustomCars' car packages (.j1car; docs/port/modding.md, "Cars from the
// modding tools"): one car's files, its cardefs.txt block and its settings
// in one file. The plugin's settings program installs one into the game
// folder; Engstrom makes it a mod instead: a .j1car put in mods/ becomes
// mods/<car>/ (importCarPackages), so the install is never written to.
//
// A package comes from anywhere, so nothing in it is trusted: the manifest
// and every path are checked before a byte is unpacked (only the kinds of
// file a car needs, in its own folders), the sizes must add up to what the
// data holds, and a file that looks like a program or an archive refuses
// the whole package. A failure leaves nothing behind.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace assets {

struct CarPackage {
    std::string carId, carName;  // carName: custom_cars.ini's Name (empty: cardefs.txt's)
    std::string version, author, pluginVersion;
    std::string drive;               // FWD, RWD, 4WD; empty: the physics file's
    std::optional<int> unlockRaces;  // none: never at the dealer
    bool careerAI = false, arcade = true;
    std::string manufacturer, manufacturerName;  // a make the car needs (empty: one of the game's)
    std::vector<std::string> sounds;             // its audio/cars/ folders
    std::string cardefs;                         // its [BeginCar] ... [EndCar] block
    struct File {
        std::string path;  // relative to the install, '/' between folders
        uint64_t size = 0;
    };
    std::vector<File> files;
    uint64_t dataOffset = 0;  // where the zstd frame begins
};

// The manifest's text (the part after the 16-byte header) read and every
// path checked against `stock` (the game's car ids: a package cannot
// replace one). None with the reason in `error`.
std::optional<CarPackage> parseCarPackageManifest(const std::string& text, const std::vector<std::string>& stock,
                                                  std::string* error);
// A .j1car's header and manifest.
std::optional<CarPackage> readCarPackage(const std::string& path, const std::vector<std::string>& stock,
                                         std::string* error);
// Its files unpacked into `dest` (made; removed again on any failure).
bool unpackCarPackage(const std::string& path, const CarPackage& package, const std::string& dest, std::string* error);
// The rest of the mod written into `dest`: mod.toml, cardefs/<car>.txt
// (the block with the settings as OpenJuice's keys: the quoted name,
// DRIVE, CAREERUNLOCKRACES, USEDBYCAREERAI, ARCADE) and a custom make's
// plugins/J1CustomCars/custom_manufacturers.ini.
bool writeCarPackageMod(const CarPackage& package, const std::string& dest, std::string* error);

// The marker an imported car's mod folder holds: Engstrom replaces it when
// its package changes, and leaves a folder without it alone.
inline constexpr const char* kCarPackageMarker = "engstrom-j1car.toml";

// Every <name>.j1car at the top of `modsDir` into mods/<car>/ (made, or
// replaced when the package's version or size changed and the folder is
// one an import made). What was done or refused, for the player, into
// `notes`.
void importCarPackages(const std::string& modsDir, std::vector<std::string>* notes);

} // namespace assets
