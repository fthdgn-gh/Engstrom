#pragma once

// Access to the user's Juiced installation: loose files in the install
// folder and the contents of mounted .dat archives, with the enabled mods
// above them (core::layers(); docs/port/modding.md). A mod mirrors the
// install, an archive as a folder of its name without ".dat": a mod's
// `scripts/dynamic_350z.txt` replaces that file of scripts.dat, its
// `audio/3d/3d.cfg` the loose one. The last mod loaded wins.
//
// Plays the role of the game's file system, without its reference counting.

#include "core/dat_archive.h"
#include "core/layers.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace core {

class GameFiles {
public:
    // `installDir` is the folder that contains Juiced.exe and the .dat files.
    explicit GameFiles(std::string installDir);

    // The game's files as installed, no mod's copy (the MODS screen's: no
    // mod can change the way out of a mod).
    void ignoreMods() { ignoreMods_ = true; }

    // Mounts an archive by its path relative to the install folder
    // ("textures.dat", "cars/350z.dat"). Later mounts are searched first.
    // As the game does, a folder of the archive's name without ".dat"
    // serves what the archive lacks, or all of it when there is no archive
    // (an install unpacked by the modding tools; docs/formats/dat-archive.md).
    // An archive only the enabled mods have (a mod's own car) mounts too.
    // Throws if there is none of these, or the archive cannot be opened.
    void mount(const std::string& archive);
    // The same, its entries served from `contents` (readAhead's, for it).
    void mount(const std::string& archive, std::shared_ptr<const ArchiveContents> contents);

    // Every entry of `archive` (a path as mount takes it), uncompressed: a
    // load that reads most of an archive (a car's) reads it this way on
    // another thread first, then mounts it with the contents. Any thread;
    // nothing if the archive cannot be opened or read.
    std::shared_ptr<const ArchiveContents> readAhead(const std::string& archive) const;

    // True if any mounted archive has `name` (a folder mounted in place of
    // one: has the file; as the game, not a loose file beside an archive).
    bool contains(const std::string& name) const;

    // Reads `name` from the mounted archives, newest mount first, a mod's
    // copy first.
    std::optional<std::vector<uint8_t>> read(const std::string& name);

    // Finds a loose file relative to the install folder. Each path component
    // is matched ignoring case: the game names files inconsistently ("angel
    // westside" next to "Angel Westside.dat") and Windows did not care.
    std::optional<std::string> findLoose(const std::string& relativePath) const;
    // The same, an enabled mod's file first (the last mod loaded wins): for
    // files read by path, such as movies.
    std::optional<std::string> findLayered(const std::string& relativePath) const;

    // Reads a loose file relative to the install folder (found as above),
    // a mod's copy first.
    std::optional<std::vector<uint8_t>> readLoose(const std::string& relativePath) const;

    // One of the port's own files (config/<name>, such as districts.toml),
    // a mod's config/<name> first.
    static std::optional<std::vector<uint8_t>> readConfig(const std::string& name);
    // Every layer's copy of config/<name>, the port's first, then each
    // enabled mod's in load order: read in turn, each changes what it names
    // (docs/port/modding.md, "Config files"). `source` names the file.
    struct ConfigText {
        std::string text;
        std::string source;
    };
    static std::vector<ConfigText> readConfigLayers(const std::string& name);

    // The files the enabled mods add in `folder` (e.g. "parts"): each mod's,
    // in load order, its files by name. For data that mods add to rather
    // than replace (docs/port/modding.md, "Registries and ids").
    struct ModFile {
        std::string mod;   // the mod's id
        std::string name;  // the file's name
        std::string path;  // full path
    };
    static std::vector<ModFile> modFiles(const std::string& folder);
    static std::optional<std::vector<uint8_t>> readFile(const std::string& path);

    // The archives in the install's `folder` ("tracks"), by name without
    // ".dat", sorted: each .dat, and each folder without one that holds
    // `<name in lower case><keyExtension>` (".tdf": an unpacked install's).
    std::vector<std::string> listArchives(const std::string& folder, const std::string& keyExtension) const;

    const std::string& installDir() const { return installDir_; }

private:
    // A mod's copy of `name` from a mounted archive, or of a loose file.
    std::optional<std::vector<uint8_t>> modFile(const std::string& name, bool fromArchive) const;
    // The mods read through: the layers', none when ignored.
    const std::vector<Mod>& mods() const;
    // True if an enabled mod has `folder` (an archive's, mirrored).
    bool modHasFolder(const std::string& folder) const;

    std::string installDir_;
    bool ignoreMods_ = false;
    // Shared by every GameFiles (archiveAt): an archive's entry table is
    // read once a run, not each time a screen opens one (slow from a
    // console's card). Reads are safe from any thread (DatArchive).
    std::vector<std::shared_ptr<DatArchive>> archives_;  // null: unpacked, or a mod's only
    // The archive's folder: its files by lower-case path ('/' between
    // folders), listed once a run (looseIndexAt); null when there is none.
    using LooseIndex = std::unordered_map<std::string, std::string>;
    std::vector<std::shared_ptr<const LooseIndex>> looseFolders_;
    std::vector<std::shared_ptr<const ArchiveContents>> contents_;  // each archive's read ahead, or none
    std::vector<std::string> archiveFolders_;  // each archive's path without ".dat", as mods mirror it
};

} // namespace core
