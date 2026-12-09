#pragma once

// Mods from a catalog put in the mods folder, updated and removed
// (docs/port/modding.md, "Getting mods"). Only a folder Engstrom installed
// is ever changed: it holds engstrom-install.toml (delete that file and the
// mod is the player's own, never touched again). A link or junction is
// never followed. A download is checked (size, SHA-256) before it is
// unpacked, its mod.toml's id after; all of it is built in a work folder
// beside mods/ and swapped in at the end, so a failure leaves the mods as
// they were.

#include "net/catalog.h"
#include "net/fetch.h"

#include "core/version.h"

#include <cstdint>
#include <functional>
#include <string>

namespace net {

constexpr const char* kInstallMarker = "engstrom-install.toml";

struct Installed {
    bool present = false;  // mods/<folder> is there
    bool ours = false;     // installed by Engstrom (its marker, and no link)
    bool link = false;     // a link or junction: never touched
    std::string id, version, catalog;
};
// What is in `modsDir`/`folder`.
Installed installedAt(const std::string& modsDir, const std::string& folder);

enum class Offer {
    Install,     // not there: can be installed
    Update,      // ours, an older version
    UpToDate,    // ours, this version or newer
    ByHand,      // a folder of that name not installed by Engstrom (or a link)
    NeedsNewer,  // for a later Engstrom
};
Offer offerFor(const CatalogMod& mod, const Installed& installed, const std::string& running = core::engstromVersion());

class ModInstaller {
public:
    // `workDir`: a folder beside `modsDir` (the user folder's
    // mod-downloads), on the same drive, emptied as it is used.
    ModInstaller(Fetcher& fetcher, std::string modsDir, std::string workDir);

    // Downloads, checks and puts `mod` in place (replacing our own older
    // copy). `progress` (bytes, of all) may stop it by returning false.
    bool install(const CatalogMod& mod, const std::function<bool(uint64_t, uint64_t)>& progress, std::string* error);
    // Removes a mod Engstrom installed.
    bool remove(const std::string& folder, std::string* error);

private:
    Fetcher& fetcher_;
    std::string modsDir_, workDir_;
};

} // namespace net
