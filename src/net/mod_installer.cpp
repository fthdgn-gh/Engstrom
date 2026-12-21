#include "net/mod_installer.h"

#include "net/sha256.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/folders.h"
#include "core/layers.h"
#include "core/text.h"
#include "core/zip.h"
#include "core/zip_tree.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace net {

namespace {

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// The path as it is on disk, links resolved, for comparing.
std::string resolved(const fs::path& p) {
    std::error_code ec;
    std::string s = fs::weakly_canonical(p, ec).lexically_normal().generic_string();
    if (ec) s = fs::absolute(p, ec).lexically_normal().generic_string();
#if defined(_WIN32)
    s = core::toLower(s);
#endif
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

// A link or junction at `path` (or a folder that resolves elsewhere).
bool isLink(const fs::path& modsDir, const fs::path& path) {
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(path, ec))) return true;
    std::string expected = resolved(modsDir) + "/" + path.filename().generic_string();
#if defined(_WIN32)
    expected = core::toLower(expected);
#endif
    return resolved(path) != expected;
}

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) >= 0x20) out += c;
    }
    return out + "\"";
}

// Removes a folder of ours; false when anything is left.
// (core::removeFolder: std::filesystem's remove_all fails on the Vita.)
bool clear(const fs::path& p) {
    if (core::isFolder(p)) return core::removeFolder(p);
    std::error_code ec;
    if (!fs::exists(fs::symlink_status(p, ec))) return true;
    return fs::remove(p, ec);
}

} // namespace

Installed installedAt(const std::string& modsDir, const std::string& folder) {
    Installed out;
    const fs::path path = fs::path(modsDir) / folder;
    std::error_code ec;
    const fs::file_status st = fs::symlink_status(path, ec);
    if (ec || !fs::exists(st)) return out;
    out.present = true;
    if (!fs::is_directory(fs::status(path, ec)) || isLink(modsDir, path)) {
        out.link = fs::is_directory(fs::status(path, ec));
        return out;
    }
    const fs::path marker = path / kInstallMarker;
    if (!fs::is_regular_file(marker, ec)) return out;
    try {
        const toml::table t = core::parseConfig(readFile(marker), kInstallMarker);
        out.id = t["id"].value_or(std::string());
        out.version = t["version"].value_or(std::string());
        out.catalog = t["catalog"].value_or(std::string());
        out.ours = !out.id.empty();
    } catch (const core::ParseError&) {
        // A marker that is not TOML: not ours to touch.
    }
    return out;
}

Offer offerFor(const CatalogMod& mod, const Installed& installed, const std::string& running) {
    if (installed.present && (!installed.ours || installed.id != mod.id)) return Offer::ByHand;
    if (!mod.engstrom.empty() && core::compareVersions(running, mod.engstrom) < 0) return Offer::NeedsNewer;
    if (!installed.present) return Offer::Install;
    return core::compareVersions(installed.version, mod.version) < 0 ? Offer::Update : Offer::UpToDate;
}

ModInstaller::ModInstaller(Fetcher& fetcher, std::string modsDir, std::string workDir, Keep keep)
    : fetcher_(fetcher), modsDir_(std::move(modsDir)), workDir_(std::move(workDir)), keep_(keep) {}

bool ModInstaller::install(const CatalogMod& mod, const std::function<bool(uint64_t, uint64_t)>& progress,
                           std::string* error) {
    if (mod.folder.empty() || mod.folder.find('/') != std::string::npos || !core::safeZipName(mod.folder))
        return fail(error, "an unsafe folder name");
    const Installed now = installedAt(modsDir_, mod.folder);
    if (now.link) return fail(error, "mods/" + mod.folder + " is a link: left alone");
    if (now.present && (!now.ours || now.id != mod.id))
        return fail(error, "mods/" + mod.folder + " was not installed by Engstrom: left alone");

    std::error_code ec;
    const fs::path work = fs::path(workDir_), mods = fs::path(modsDir_);
    core::makeFolders(work);
    core::makeFolders(mods);
    const fs::path zip = work / (mod.folder + ".zip.part");
    const fs::path fresh = work / (mod.folder + ".new");
    const fs::path old = work / (mod.folder + ".old");
    if (!clear(fresh) || !clear(old)) return fail(error, "the work folder cannot be emptied");
    std::string why;
    fs::remove(zip, ec);

    // The download, summed as it comes; half the bar when it is unpacked after.
    const uint64_t part = keep_ == Keep::Files ? 2 : 1;
    {
        std::ofstream out(zip, std::ios::binary | std::ios::trunc);
        if (!out) return fail(error, "cannot write " + zip.generic_string());
        Sha256 sum;
        bool stopped = false;
        const bool ok = fetcher_.get(
            mod.url,
            [&](const uint8_t* data, size_t size) {
                sum.add(data, size);
                out.write(reinterpret_cast<const char*>(data), std::streamsize(size));
                return bool(out) && !stopped;
            },
            [&](uint64_t done, uint64_t) {
                if (progress && !progress(done / part, mod.size)) stopped = true;
            },
            mod.size, error);
        out.close();
        if (!ok || stopped) {
            fs::remove(zip, ec);
            return stopped ? fail(error, "stopped") : false;
        }
        if (fs::file_size(zip, ec) != mod.size || sum.hex() != mod.sha256) {
            fs::remove(zip, ec);
            return fail(error, "the download is not the catalog's (size or SHA-256)");
        }
    }

    // The mod to put in place: a folder holding the zip, or its files (the
    // other half of the bar).
    fs::path root = fresh;
    std::string manifestText;
    if (keep_ == Keep::Zip) {
        const std::shared_ptr<core::storage::Tree> tree = core::openZippedMod(zip.string(), &why);
        const auto file = tree ? tree->open("mod.toml") : nullptr;
        if (file) manifestText.resize(size_t(file->size()));
        if (!file || (!manifestText.empty() && !file->readAt(0, manifestText.data(), manifestText.size()))) {
            fs::remove(zip, ec);
            return fail(error, why.empty() ? "the zip's mod.toml cannot be read" : why);
        }
    } else {
        const bool unpacked =
            core::unpackZip(zip.string(), fresh.string(), core::ZipLimits{}, &why, [&](uint64_t done, uint64_t total) {
                return !progress || progress(mod.size / 2 + (total ? done * (mod.size / 2) / total : 0), mod.size);
            });
        fs::remove(zip, ec);
        if (!unpacked) return fail(error, why);
        // The mod: the zip's top, or its one folder.
        if (!fs::is_regular_file(root / "mod.toml", ec)) {
            std::vector<fs::path> inside;
            for (fs::directory_iterator it(fresh, ec), end; !ec && it != end; it.increment(ec))
                inside.push_back(it->path());
            if (inside.size() == 1 && fs::is_regular_file(inside[0] / "mod.toml", ec)) root = inside[0];
        }
        manifestText = readFile(root / "mod.toml");
    }
    core::Mod manifest;
    std::string manifestError;
    if (!core::parseModManifest(manifestText, manifest, &manifestError) || manifest.id != mod.id) {
        fs::remove(zip, ec);
        clear(fresh);
        return fail(error, manifestError.empty() ? "the zip holds no mod " + mod.id : manifestError);
    }
    if (keep_ == Keep::Zip) {
        const bool made = core::makeFolders(fresh, &why);
        if (made) fs::rename(zip, fresh / core::kZippedMod, ec);
        if (!made || ec) {
            std::error_code gone;
            fs::remove(zip, gone);
            clear(fresh);
            return fail(error, made ? "cannot put the zip in " + fresh.generic_string() : "cannot make " + why);
        }
    }
    {
        std::ofstream marker(root / kInstallMarker, std::ios::binary | std::ios::trunc);
        marker << "# Installed by Engstrom from a catalog: it updates and removes this mod.\n"
                  "# Delete this file to keep the mod as your own (Engstrom then leaves it alone).\n"
               << "id = " << quoted(mod.id) << "\nversion = " << quoted(mod.version)
               << "\ncatalog = " << quoted(mod.catalog) << "\nsha256 = " << quoted(mod.sha256) << "\n";
        if (!marker) {
            clear(fresh);
            return fail(error, "cannot write " + std::string(kInstallMarker));
        }
    }

    // Swapped in: our old copy aside, the new one in its place.
    const fs::path target = mods / mod.folder;
    if (now.present) {
        fs::rename(target, old, ec);
        if (ec) {
            clear(fresh);
            return fail(error, "mods/" + mod.folder + " cannot be replaced (is it open?)");
        }
    }
    fs::rename(root, target, ec);
    if (ec) {
        std::error_code back;
        if (now.present) fs::rename(old, target, back);
        clear(fresh);
        return fail(error, "cannot put the mod in mods/");
    }
    clear(old);
    clear(fresh);
    return true;
}

bool ModInstaller::remove(const std::string& folder, std::string* error) {
    if (folder.empty() || folder.find('/') != std::string::npos || !core::safeZipName(folder))
        return fail(error, "an unsafe folder name");
    const Installed now = installedAt(modsDir_, folder);
    if (!now.present) return true;
    if (now.link || !now.ours) return fail(error, "mods/" + folder + " was not installed by Engstrom: left alone");
    // Aside first (one step), then gone: never half a mod in mods/.
    std::error_code ec;
    const fs::path aside = fs::path(workDir_) / (folder + ".removed");
    fs::create_directories(workDir_, ec);
    if (!clear(aside)) return fail(error, "the work folder cannot be emptied");
    fs::rename(fs::path(modsDir_) / folder, aside, ec);
    if (ec) return fail(error, "mods/" + folder + " cannot be removed (is it open?)");
    clear(aside);
    return true;
}

} // namespace net
