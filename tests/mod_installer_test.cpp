// Getting mods (src/net): catalogs read, mods installed, updated and removed,
// with a fetcher that serves files from disk.

#include "net/mod_installer.h"
#include "net/catalog.h"
#include "net/sha256.h"

#include "core/mod_tree.h"
#include "core/storage.h"
#include "core/zip.h"
#include "core/zip_tree.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::string text(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

void write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

std::vector<uint8_t> bytes(const std::string& s) {
    return {s.begin(), s.end()};
}

// Serves https://test/<name> from a folder.
class FileFetcher : public net::Fetcher {
public:
    explicit FileFetcher(fs::path dir) : dir_(std::move(dir)) {}
    bool get(const std::string& url, const net::Sink& sink, const net::Progress& progress, uint64_t maxBytes,
             std::string* error) override {
        ++fetches;
        const std::string prefix = "https://test/";
        const fs::path file = dir_ / url.substr(prefix.size());
        if (url.compare(0, prefix.size(), prefix) != 0 || !fs::exists(file)) {
            if (error) *error = "HTTP 404";
            return false;
        }
        const std::string body = text(file);
        if (body.size() > maxBytes) {
            if (error) *error = "too large";
            return false;
        }
        for (size_t at = 0; at < body.size(); at += 100) {
            const size_t n = std::min<size_t>(100, body.size() - at);
            if (!sink(reinterpret_cast<const uint8_t*>(body.data()) + at, n)) {
                if (error) *error = "stopped";
                return false;
            }
            if (progress) progress(at + n, body.size());
        }
        return true;
    }
    int fetches = 0;

private:
    fs::path dir_;
};

// A zip of a mod and its catalog entry.
net::CatalogMod makeMod(const fs::path& server, const std::string& zipName, const std::string& id,
                        const std::string& version, bool inFolder) {
    const std::string top = inFolder ? id + "/" : "";
    core::writeZip((server / zipName).string(),
                   {{top + "mod.toml", bytes("id = \"" + id + "\"\nversion = \"" + version + "\"\n")},
                    {top + "config/ui.toml", bytes("# " + version + "\n")}});
    const std::string zip = text(server / zipName);
    net::Sha256 sum;
    sum.add(reinterpret_cast<const uint8_t*>(zip.data()), zip.size());
    net::CatalogMod m;
    m.id = id;
    m.name = id;
    m.version = version;
    m.folder = id;
    m.url = "https://test/" + zipName;
    m.size = zip.size();
    m.sha256 = sum.hex();
    m.catalog = "https://test/catalog.toml";
    return m;
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "engstrom_mod_installer_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    const fs::path server = dir / "server", mods = dir / "user" / "mods", work = dir / "user" / "mod-downloads";
    fs::create_directories(server);
    fs::create_directories(mods);
    std::string error;

    // A catalog.
    {
        net::Catalog c;
        check(net::parseCatalog("format = 1\nname = \"EX\"\n"
                                "[[mod]]\nid = \"ex\"\nversion = \"1\"\nurl = \"ex-1.zip\"\nsize = 10\n"
                                "sha256 = \"" +
                                    std::string(64, 'a') +
                                    "\"\n"
                                    "[[mod]]\nid = \"bad\"\nfolder = \"../x\"\nurl = \"b.zip\"\nsize = 1\nsha256 = \"" +
                                    std::string(64, 'b') +
                                    "\"\n"
                                    "[[mod]]\nid = \"plain\"\nurl = \"http://x.org/p.zip\"\nsize = 1\nsha256 = \"" +
                                    std::string(64, 'c') +
                                    "\"\n"
                                    "[[mod]]\nid = \"nosum\"\nurl = \"n.zip\"\nsize = 1\n",
                                "https://example.org/mods/catalog.toml", c, &error),
              "catalog: read");
        check(c.name == "EX" && c.mods.size() == 1 && c.mods[0].folder == "ex" &&
                  c.mods[0].url == "https://example.org/mods/ex-1.zip" && c.warnings.size() == 3,
              "catalog: a zip next to it; unsafe folder, http:// and no sum left out");
        check(!net::parseCatalog("format = 2\n", "https://x/c", c, &error) &&
                  error.find("newer Engstrom") != std::string::npos,
              "catalog: a newer format refused");
        check(!net::parseCatalog("[[[", "https://x/c", c, &error), "catalog: not TOML");

        write(dir / "port" / "config" / "catalogs.toml", "catalogs = [\"https://builtin/c.toml\", \"http://no/c\"]\n");
        write(dir / "user" / "catalogs.toml", "catalogs = [\"https://mine/c.toml\", \"https://builtin/c.toml\"]\n");
        const auto urls = net::catalogUrls((dir / "port").string(), (dir / "user").string());
        check(urls.size() == 2 && urls[0] == "https://builtin/c.toml" && urls[1] == "https://mine/c.toml",
              "catalogs: built in first, the player's after, https:// only, each once");
    }

    FileFetcher fetcher(server);
    net::ModInstaller installer(fetcher, mods.string(), work.string());

    // Installed: in a folder in the zip, its marker written.
    net::CatalogMod v1 = makeMod(server, "ex-1.zip", "ex", "1.0", true);
    check(net::offerFor(v1, net::installedAt(mods.string(), "ex")) == net::Offer::Install, "offer: install");
    uint64_t last = 0;
    check(installer.install(v1, [&](uint64_t done, uint64_t) { return (last = done), true; }, &error), "install: done");
    check(text(mods / "ex" / "config" / "ui.toml") == "# 1.0\n" && fs::exists(mods / "ex" / net::kInstallMarker),
          "install: the mod in mods/, marked");
    const net::Installed got = net::installedAt(mods.string(), "ex");
    check(got.ours && got.id == "ex" && got.version == "1.0", "install: known as ours, its version");
    check(net::offerFor(v1, got) == net::Offer::UpToDate, "offer: up to date");
    check(!fs::exists(work / "ex.new") && !fs::exists(work / "ex.zip.part"),
          "install: nothing left in the work folder");

    // Updated: files of the old one gone.
    write(mods / "ex" / "stale.txt", "old");
    net::CatalogMod v2 = makeMod(server, "ex-2.zip", "ex", "2.0", false);
    check(net::offerFor(v2, net::installedAt(mods.string(), "ex")) == net::Offer::Update, "offer: update");
    check(installer.install(v2, {}, &error) && text(mods / "ex" / "config" / "ui.toml") == "# 2.0\n" &&
              !fs::exists(mods / "ex" / "stale.txt"),
          "update: the new one in place, the old one gone");

    // A bad download: the mod as it was.
    net::CatalogMod wrong = v2;
    wrong.version = "3.0";
    wrong.sha256 = std::string(64, '0');
    check(!installer.install(wrong, {}, &error) && error.find("SHA-256") != std::string::npos &&
              text(mods / "ex" / "config" / "ui.toml") == "# 2.0\n",
          "a wrong sum: refused, the mod as it was");
    net::CatalogMod otherId = makeMod(server, "other.zip", "other", "1", true);
    otherId.id = "ex";
    otherId.version = "4.0";
    check(!installer.install(otherId, {}, &error) && text(mods / "ex" / "config" / "ui.toml") == "# 2.0\n",
          "a zip of another mod: refused");
    check(!installer.install(
              v2, [](uint64_t done, uint64_t) { return done < 50; }, &error) &&
              error == "stopped" && text(mods / "ex" / "config" / "ui.toml") == "# 2.0\n",
          "stopped: the mod as it was");

    // Kept in its zip (as on the Vita): put in place, read, updated while an
    // older one is served, removed.
    {
        const fs::path zmods = dir / "zipped" / "mods";
        net::ModInstaller zipped(fetcher, zmods.string(), (dir / "zipped" / "work").string(), net::Keep::Zip);
        const auto uiToml = [&] {
            const auto tree = core::scanMods(zmods.string());
            const auto data =
                tree.size() == 1 ? core::storage::readAll(tree[0].mod.folder + "/config/ui.toml") : std::nullopt;
            return data ? std::string(data->begin(), data->end()) : std::string("none");
        };
        uint64_t top = 0;
        check(zipped.install(
                  v1, [&](uint64_t done, uint64_t) { return (top = done), true; }, &error) &&
                  fs::exists(zmods / "ex" / core::kZippedMod) && !fs::exists(zmods / "ex" / "mod.toml") &&
                  top == v1.size,
              "zipped: installed as its zip");
        check(uiToml() == "# 1.0\n", "zipped: read from it, the mod in the zip's one folder");
        const net::Installed z = net::installedAt(zmods.string(), "ex");
        check(z.ours && z.version == "1.0", "zipped: known as ours, its version");
        const std::string served = core::scanMods(zmods.string())[0].mod.folder;
        const auto before = makeMod(server, "ex-3.zip", "ex", "3.0-longer", false);
        check(zipped.install(before, {}, &error), "zipped: updated while served");
        check(!core::storage::readAll(served + "/config/ui.toml"), "zipped: the old list reads nothing of the new zip");
        check(uiToml() == "# 3.0-longer\n", "zipped: the new one after a scan");
        net::CatalogMod other = makeMod(server, "other-z.zip", "other", "1", true);
        other.id = "ex";
        check(!zipped.install(other, {}, &error) && uiToml() == "# 3.0-longer\n" &&
                  !fs::exists(dir / "zipped" / "work" / "ex.zip.part"),
              "zipped: a zip of another mod refused, the mod as it was");
        check(installer.install(v2, {}, &error) && zipped.remove("ex", &error) && !fs::exists(zmods / "ex"),
              "zipped: removed");
    }

    // A folder installed by hand: never touched.
    write(mods / "mine" / "mod.toml", "id = \"mine\"\n");
    net::CatalogMod mine = makeMod(server, "mine.zip", "mine", "1", true);
    check(net::offerFor(mine, net::installedAt(mods.string(), "mine")) == net::Offer::ByHand &&
              !installer.install(mine, {}, &error) && !installer.remove("mine", &error) &&
              fs::exists(mods / "mine" / "mod.toml"),
          "by hand: no install over it, no removing it");
    // Its marker deleted: the player's own.
    fs::remove(mods / "ex" / net::kInstallMarker);
    check(net::offerFor(v2, net::installedAt(mods.string(), "ex")) == net::Offer::ByHand &&
              !installer.remove("ex", &error),
          "marker deleted: the player's own");
    write(mods / "ex" / net::kInstallMarker, "id = \"ex\"\nversion = \"2.0\"\n");

    // For a later Engstrom.
    net::CatalogMod later = v2;
    later.engstrom = "99.0";
    check(net::offerFor(later, net::installedAt(mods.string(), "nothing"), "0.2.1") == net::Offer::NeedsNewer,
          "offer: needs a newer Engstrom");

    // A link: never followed.
    {
        const fs::path elsewhere = dir / "elsewhere";
        write(elsewhere / "keep.txt", "precious");
        write(elsewhere / net::kInstallMarker, "id = \"linked\"\nversion = \"1\"\n");
        fs::create_directory_symlink(elsewhere, mods / "linked", ec);
        if (!ec) {
            const net::Installed l = net::installedAt(mods.string(), "linked");
            check(l.present && l.link && !l.ours && !installer.remove("linked", &error) &&
                      text(elsewhere / "keep.txt") == "precious",
                  "a link: not ours, never removed");
        } else {
            std::printf("skip: links cannot be made here\n");
        }
#if defined(_WIN32)
        // A junction (what a developer's linked mod is): no rights needed.
        const std::string command =
            "cmd /c mklink /J \"" + (mods / "joined").string() + "\" \"" + elsewhere.string() + "\" >nul";
        if (std::system(command.c_str()) == 0) {
            const net::Installed j = net::installedAt(mods.string(), "joined");
            check(j.present && j.link && !j.ours && !installer.remove("joined", &error) &&
                      text(elsewhere / "keep.txt") == "precious",
                  "a junction: not ours, never removed");
            net::CatalogMod over = makeMod(server, "joined.zip", "linked", "9", true);
            over.folder = "joined";
            check(!installer.install(over, {}, &error) && text(elsewhere / "keep.txt") == "precious",
                  "a junction: never installed over");
            fs::remove(mods / "joined", ec);  // the junction only
        }
#endif
    }

    // Removed.
    check(installer.remove("ex", &error) && !fs::exists(mods / "ex"), "remove: gone");

    // A real release (ENGSTROM_TEST_CATALOG_DIR: a folder with its
    // catalog.toml and zips, as tools/package.py writes them): every mod
    // in it installed.
    if (const char* real = std::getenv("ENGSTROM_TEST_CATALOG_DIR")) {
        FileFetcher local{fs::path(real)};
        net::ModInstaller realInstaller(local, (dir / "real" / "mods").string(), (dir / "real" / "work").string());
        net::Catalog c;
        const bool read =
            net::parseCatalog(text(fs::path(real) / "catalog.toml"), "https://test/catalog.toml", c, &error);
        check(read && !c.mods.empty() && c.warnings.empty(), "a release: its catalog read");
        for (const net::CatalogMod& m : c.mods) {
            const bool ok = realInstaller.install(m, {}, &error);
            std::printf("  %s %s: %s\n", m.id.c_str(), m.version.c_str(), ok ? "installed" : error.c_str());
            check(ok && fs::exists(dir / "real" / "mods" / m.folder / "mod.toml"), "a release: a mod installed");
        }
    }
    check(!installer.remove("../user", &error) && fs::exists(dir / "user"), "remove: an unsafe name refused");

    fs::remove_all(dir, ec);
    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
