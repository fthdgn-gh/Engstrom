#pragma once

// The game's profile saves (docs/formats/saves.md): SAVE\P<name>\ under
// %APPDATA%\THQ\Juiced, its USERDATA (the profile's name) and juicey.dat, a
// set of named sections (ArcadeUnlock.sav, CMSGlobal.sav, UIHelp.sav,
// settings.dat) with a checksum. The port reads the game's own and writes
// only its own copies (docs/formats/saves.md, "The port").

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

// juicey.dat's sections by name. Throws core::ParseError when the header,
// the directory or the checksum does not hold.
std::map<std::string, std::vector<uint8_t>> parseSaveSet(const std::vector<uint8_t>& data);

// juicey.dat from its sections: in their names' byte order (as the game's
// writer lays them out), the directory after them, then the checksum.
std::vector<uint8_t> writeSaveSet(const std::map<std::string, std::vector<uint8_t>>& sections);

// The checksum the game keeps after the sections: from 0x5a5a5a5a5a5a5a5a,
// each byte of the sections' data xored into the value turned left by one.
uint64_t saveChecksum(const uint8_t* data, size_t size);

// ArcadeUnlock.sav: per series (in arcaderaces.txt's order) and race,
// locked and completed; then the car locks (by the game's car table,
// config/car-table.toml), the location locks (by its route table,
// config/record-routes.toml), and whether the developer and Extreme
// Nitrous series are open. Throws core::ParseError when its size does not
// fit a whole number of series.
// The car table's places the save locks (0 = NONE .. 52): a car a mod
// puts past them has no lock of its own and is never locked.
inline constexpr size_t kSavedCars = 53;

struct ArcadeSave {
    struct Race {
        bool locked = true, completed = false;
    };
    std::vector<std::array<Race, 5>> series;
    std::vector<bool> carLocked;       // 53
    std::vector<bool> locationLocked;  // 109
    bool developerOpen = false, extremeOpen = false;
};
ArcadeSave parseArcadeSave(const std::vector<uint8_t>& data);
// The section again, in the same layout.
std::vector<uint8_t> writeArcadeSave(const ArcadeSave& save);

// A profile's USERDATA: a version float, then its name in UTF-16 (as UTF-8
// here). Empty when it is too short.
std::string parseProfileName(const std::vector<uint8_t>& data);
// The same written for `name` (ASCII), with the game's version 1.38.
std::vector<uint8_t> writeProfileName(const std::string& name);
// The profile's folder: P and the name, spaces as _ (the game's rule).
std::string profileFolderName(const std::string& name);
// UIHelp.sav: one 32-bit value per CMS help screen, 13; a new profile's
// all 0 (docs/formats/saves.md).
inline constexpr size_t kUiHelpSize = 13 * 4;

// settings.dat: the profile's options, 0x30d bytes (docs/formats/saves.md).
inline constexpr size_t kSettingsSize = 0x30d;
// A new driver's: the game's defaults, with the crew's name (up to 15
// characters), its logo (0..18) and UNITS (KPH or MPH, the game's default
// for the language); the bytes no reader reaches are 0.
std::vector<uint8_t> newProfileSettings(const std::string& crew, int logo, bool kph);

// settings.dat's GameSpy account: nick, e-mail and password (UTF-16 there;
// each character's low byte here, as the original sends them).
struct OnlineAccount {
    std::string nick, email, password;
};
OnlineAccount readOnlineAccount(const std::vector<uint8_t>& settings);
// Written into `settings` (each cut to its field, 0 after); false when
// `settings` is too short.
bool writeOnlineAccount(std::vector<uint8_t>& settings, const OnlineAccount& account);

// settings.dat's online arcade choices: the CREATE page's and the SEARCH
// page's (9999: any).
struct OnlineArcadeChoices {
    int access = 0, group = 9999, mods = 1, collision = 1;                                             // CREATE
    int minPlayers = 1, status = 9999, searchGroup = 9999, searchMods = 9999, searchCollision = 9999;  // SEARCH
};
// The defaults when `settings` is too short.
OnlineArcadeChoices readOnlineArcade(const std::vector<uint8_t>& settings);
bool writeOnlineArcade(std::vector<uint8_t>& settings, const OnlineArcadeChoices& choices);

// The online career pages' choices (settings.dat 0x1b1 CREATE, 0x1f9
// SEARCH; docs/formats/saves.md): CREATE's access, team, lower and upper
// class, criteria type, criteria, pink slip, collision; SEARCH's minimum
// players, status, then the same from team (9999 "Any").
struct OnlineCareerChoices {
    std::array<int, 8> create{0, 1, 7, 0, 0, 0, 0, 1};
    std::array<int, 9> search{1, 9999, 9999, 7, 0, 9999, 9999, 0, 9999};
};
OnlineCareerChoices readOnlineCareer(const std::vector<uint8_t>& settings);
bool writeOnlineCareer(std::vector<uint8_t>& settings, const OnlineCareerChoices& choices);

} // namespace assets
