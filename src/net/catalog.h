#pragma once

// Catalogs of mods to get (docs/port/modding.md, "Getting mods"): a TOML
// file at an https:// address listing mods, each with its zip's address,
// size and SHA-256. Engstrom's own (Engstrom eXtended) is built in
// (config/catalogs.toml, read from the port's folder only); a player adds
// others in their user folder's catalogs.toml. Mods cannot add or change
// catalogs.
//
//   format = 1
//   name = "Engstrom eXtended"
//   [[mod]]
//   id = "ex"
//   name = "Engstrom eXtended"
//   version = "0.1.0"
//   engstrom = "0.2.1"              # the oldest Engstrom it runs on
//   author = "..."
//   description = "..."
//   folder = "ex"                   # its folder in mods/
//   url = "engstrom-ex-0.1.0.zip"   # https://, or next to the catalog
//   size = 123456                   # the zip's bytes
//   sha256 = "..."                  # the zip's

#include <cstdint>
#include <string>
#include <vector>

namespace net {

constexpr int kCatalogFormat = 1;  // the newest format this Engstrom reads

struct CatalogMod {
    std::string id, name, version, engstrom, author, description;
    std::string folder;  // a single safe folder name
    std::string url;     // absolute https://
    uint64_t size = 0;
    std::string sha256;   // lower-case hex
    std::string catalog;  // the catalog's address
};

struct Catalog {
    std::string url;
    std::string name;  // `name`, else the address's host
    std::vector<CatalogMod> mods;
    std::vector<std::string> warnings;  // entries left out, and why
};

// Reads a catalog fetched from `url`. False (the reason in `error`) when it
// is not TOML or is a newer format; a bad entry is left out with a warning.
bool parseCatalog(const std::string& text, const std::string& url, Catalog& out, std::string* error);

// The catalogs' addresses, the built-in ones first: `<portDir>config/
// catalogs.toml`, then `<settingsDir>/catalogs.toml` (`catalogs = [...]`),
// each named once, https:// only.
std::vector<std::string> catalogUrls(const std::string& portDir, const std::string& settingsDir);

} // namespace net
