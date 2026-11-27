#pragma once

// The player's profiles (docs/formats/saves.md, "The port"): the original
// game's, in its save folder (%APPDATA%\THQ\Juiced\SAVE), and Engstrom's
// own copies of them in its settings folder (profiles\P<name>). A profile
// is read from Engstrom's copy when there is one, else from the game's;
// it is written only to Engstrom's copy, made from the game's files the
// first time. The game's own saves are never written.

#include "assets/frontend/profile_save.h"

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
    // each), in their folders' order; at most 11, as the game lists.
    std::vector<std::string> names() const;

    using Sections = std::map<std::string, std::vector<uint8_t>>;
    // Profile `name`'s juicey.dat sections (any case; empty: the only
    // profile there is); none when there is no such profile or its file
    // does not check out.
    std::optional<Sections> read(const std::string& name) const;
    std::optional<assets::ArcadeSave> readArcade(const std::string& name) const;

    // Its ArcadeUnlock.sav replaced by `save` in Engstrom's copy (the
    // other sections kept as they are). False when it cannot be written.
    bool writeArcade(const std::string& name, const assets::ArcadeSave& save);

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
    std::optional<Profile> find(const std::string& name) const;
    std::filesystem::path ownFolder() const;

    std::string settingsFolder_;
};

} // namespace engstrom
