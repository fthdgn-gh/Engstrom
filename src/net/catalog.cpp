#include "net/catalog.h"

#include "net/fetch.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/text.h"
#include "core/zip.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace net {

namespace {

std::string text(const toml::table& t, const char* key) {
    const toml::node* n = t.get(key);
    return n && !n->is_table() && !n->is_array() ? core::configText(*n) : std::string();
}

bool hex64(const std::string& s) {
    return s.size() == 64 &&
           std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

void addUrls(const fs::path& file, std::vector<std::string>& out) {
    // (Through GameFiles: the port's files are in the package on Android.)
    const auto data = core::GameFiles::readFile(file.string());
    if (!data) return;
    const std::string body(data->begin(), data->end());
    try {
        const toml::table t = core::parseConfig(body, file.filename().string());
        if (const toml::array* list = t["catalogs"].as_array()) {
            for (const toml::node& n : *list) {
                const std::string url = core::trim(core::configText(n));
                Url u;
                if (!parseUrl(url, u) || u.scheme != "https") continue;
                if (std::find(out.begin(), out.end(), url) == out.end()) out.push_back(url);
            }
        }
    } catch (const core::ParseError&) {
        // A file that is not TOML adds nothing.
    }
}

} // namespace

bool parseCatalog(const std::string& body, const std::string& url, Catalog& out, std::string* error) {
    out = Catalog{};
    out.url = url;
    toml::table t;
    try {
        t = core::parseConfig(body, "catalog");
    } catch (const core::ParseError& e) {
        if (error) *error = e.what();
        return false;
    }
    const int64_t format = t["format"].value_or(int64_t(1));
    if (format > kCatalogFormat) {
        if (error) *error = "a newer Engstrom is needed for this catalog";
        return false;
    }
    out.name = text(t, "name");
    if (out.name.empty()) {
        Url u;
        out.name = parseUrl(url, u) ? u.host : url;
    }
    const toml::array* mods = t["mod"].as_array();
    if (!mods) return true;
    for (const toml::node& node : *mods) {
        const toml::table* m = node.as_table();
        if (!m) continue;
        CatalogMod mod;
        mod.id = text(*m, "id");
        mod.name = text(*m, "name");
        mod.version = text(*m, "version");
        mod.engstrom = text(*m, "engstrom");
        mod.author = text(*m, "author");
        mod.description = text(*m, "description");
        mod.folder = text(*m, "folder");
        mod.sha256 = core::toLower(text(*m, "sha256"));
        mod.size = uint64_t(std::max<int64_t>(0, (*m)["size"].value_or(int64_t(0))));
        mod.catalog = url;
        if (mod.name.empty()) mod.name = mod.id;
        if (mod.folder.empty()) mod.folder = mod.id;
        const std::string where = mod.id.empty() ? "a mod" : mod.id;
        // An address next to the catalog's, and https:// in the end.
        mod.url = resolveUrl(url, text(*m, "url"));
        Url zip;
        if (mod.id.empty()) {
            out.warnings.push_back(where + ": no id");
        } else if (mod.folder.find('/') != std::string::npos || !core::safeZipName(mod.folder)) {
            out.warnings.push_back(where + ": an unsafe folder name");
        } else if (!parseUrl(mod.url, zip) || zip.scheme != "https") {
            out.warnings.push_back(where + ": its zip is not at an https:// address");
        } else if (!hex64(mod.sha256)) {
            out.warnings.push_back(where + ": no SHA-256");
        } else if (mod.size == 0) {
            out.warnings.push_back(where + ": no size");
        } else {
            out.mods.push_back(std::move(mod));
        }
    }
    return true;
}

std::vector<std::string> catalogUrls(const std::string& portDir, const std::string& settingsDir) {
    std::vector<std::string> out;
    addUrls(fs::path(portDir) / "config" / "catalogs.toml", out);
    if (!settingsDir.empty()) addUrls(fs::path(settingsDir) / "catalogs.toml", out);
    return out;
}

} // namespace net
