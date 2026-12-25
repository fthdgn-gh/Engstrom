#pragma once

// The player's profiles (docs/formats/saves.md, "The port"): the original
// game's, in its save folder (%APPDATA%\THQ\Juiced\SAVE), and Engstrom's
// own copies of them in its settings folder (profiles\P<name>). A profile
// is read from Engstrom's copy when there is one, else from the game's;
// it is written only to Engstrom's copy, made from the game's files the
// first time. The game's own saves are never written: a game profile
// deleted is only hidden from Engstrom's list.

#include "assets/frontend/profile_save.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace engstrom {

class ProfileStore {
public:
    // `settingsFolder`: Engstrom's (its copies go in profiles\ there).
    explicit ProfileStore(std::string settingsFolder);

    // The profiles' names, Engstrom's copies and the game's together (one
    // each, the hidden ones left out), in their folders' order; at most 11,
    // as the game's save code reads (its list shows 10).
    std::vector<std::string> names() const;
    bool exists(const std::string& name) const;  // any case

    // A new profile (CREATE NEW DRIVER): its name, its crew's name, logo
    // (0..18) and phone (0..5, in its career), its career section (none: not
    // written), and UNITS (the game's default for the language).
    struct NewProfile {
        std::string name, crew;
        int logo = 0, phone = 0;
        std::vector<uint8_t> career;
        bool kph = false;
    };
    // Made in Engstrom's folders (one of the same name replaced): USERDATA
    // and juicey.dat, all four sections as the game writes a new driver's
    // (`arcade`, an empty UIHelp.sav, the career and settings.dat;
    // docs/formats/saves.md). False when it cannot be written.
    bool create(const NewProfile& profile, const assets::ArcadeSave& arcade);
    // DELETE: Engstrom's copy removed; a profile of the game's is hidden
    // (its files untouched). False when it cannot be done.
    bool remove(const std::string& name);

    using Sections = std::map<std::string, std::vector<uint8_t>>;
    // Profile `name`'s juicey.dat sections (any case; empty: the only
    // profile there is); none when there is no such profile or its file
    // does not check out.
    std::optional<Sections> read(const std::string& name) const;
    std::optional<assets::ArcadeSave> readArcade(const std::string& name) const;
    // The profile's crew: its name and logo (0..18, -1 none) from its
    // settings.dat (docs/formats/saves.md), else its profile.toml (a profile
    // Engstrom made).
    struct Crew {
        std::string name;
        int logo = -1;
    };
    Crew crew(const std::string& name) const;

    // Its ArcadeUnlock.sav replaced by `save` in Engstrom's copy (the
    // other sections kept as they are). False when it cannot be written.
    bool writeArcade(const std::string& name, const assets::ArcadeSave& save);
    // Its career (CMSGlobal.sav, docs/formats/saves.md): none when the
    // profile has no career section (one Engstrom made before careers).
    std::optional<std::vector<uint8_t>> readCareer(const std::string& name) const;
    // Its CMSGlobal.sav replaced in Engstrom's copy, as writeArcade.
    bool writeCareer(const std::string& name, const std::vector<uint8_t>& section);
    // One of J1CustomCars' sections (the original game's car plugin:
    // J1CustomCars.sav, J1CustomCarsGearbox.sav; career_added_cars.h)
    // replaced in Engstrom's copy, as writeArcade.
    bool writeToolSection(const std::string& name, const std::string& section, const std::vector<uint8_t>& entry);
    // Its options (settings.dat, docs/formats/saves.md); none when it has
    // none (a profile Engstrom made before it wrote them).
    std::optional<std::vector<uint8_t>> settings(const std::string& name) const;
    // Its settings.dat replaced in Engstrom's copy, as writeArcade.
    bool writeSettings(const std::string& name, const std::vector<uint8_t>& section);
    // The crew's car scheme: settings.dat's 0x44 bytes at 0x245
    // (docs/formats/saves.md); none when the profile has no settings.dat
    // (one Engstrom made).
    std::optional<std::vector<uint8_t>> crewScheme(const std::string& name) const;
    // Written into Engstrom's copy's settings.dat (the rest kept). False
    // when the profile has none or it cannot be written.
    bool writeCrewScheme(const std::string& name, const std::vector<uint8_t>& scheme);

    // Engstrom's own per-profile sections, for what juicey.dat has no place
    // for: engstrom.dat beside juicey.dat in Engstrom's copy, in juicey.dat's
    // container (docs/formats/saves.md, "engstrom.dat"). Each section begins
    // with its own 32-bit version. None when there is no such profile; no
    // sections when it has no file yet (or one that does not check out).
    std::optional<Sections> readOwn(const std::string& name) const;
    // One section replaced (the others kept), Engstrom's copy made first if
    // needed. False when it cannot be written.
    bool writeOwn(const std::string& name, const std::string& section, const std::vector<uint8_t>& data);

    // The best run of race `race` (its number), a ghost to race against
    // (docs/port/ghosts.md): ghosts\<race>.ghost in Engstrom's copy. None
    // when there is none; false when it cannot be written.
    std::optional<std::vector<uint8_t>> readGhost(const std::string& name, int race) const;
    bool writeGhost(const std::string& name, int race, const std::vector<uint8_t>& run);

    // The lap records (SAVE\HS\USERDATA): Engstrom's copy if there is one,
    // else the game's; empty when there is neither.
    std::string recordsPath() const;
    // A finished lap or Show Off score on route `world` by `holder` in car
    // `car` (an id): when it beats the route's record (assets::beatsRecord),
    // it goes into Engstrom's copy (made from the game's file, or empty, the
    // first time). True when it was a new record and written.
    bool submitRecord(const std::string& world, const std::string& car, float score, const std::string& holder);

private:
    struct Profile {
        std::string name;
        std::filesystem::path folder;
        bool own = false;  // Engstrom's copy
    };
    std::vector<Profile> profiles() const;
    // Engstrom's copy of the profile: its folder, made from the game's
    // files the first time; none when it cannot be made.
    std::optional<std::filesystem::path> ownCopy(const std::string& name);
    // One section of the profile's juicey.dat replaced in Engstrom's copy.
    bool writeSection(const std::string& name, const std::string& section, const std::vector<uint8_t>& data);
    std::optional<Profile> find(const std::string& name) const;
    std::filesystem::path ownFolder() const;
    std::vector<std::string> hidden() const;  // lower case
    bool setHidden(const std::vector<std::string>& names);

    std::string settingsFolder_;
};

} // namespace engstrom
