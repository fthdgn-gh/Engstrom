// Zip files (core/zip): unpacking a mod's zip safely.

#include "core/zip.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::vector<uint8_t> bytes(const std::string& s) {
    return {s.begin(), s.end()};
}

std::string text(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "engstrom_zip_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    const core::ZipLimits limits;
    std::string error;

    // Names.
    check(core::safeZipName("mod.toml") && core::safeZipName("config/ui.toml") && core::safeZipName("ui/textures/") &&
              core::safeZipName("a b/c-d_e.png"),
          "names: plain relative paths are safe");
    for (const char* bad : {"", "/etc/x", "../x", "a/../../x", "a/./b", "a//b", "c:x", "a\\b", "con", "ui/NUL.txt",
                            "a./b", "a /b", "a\x01", "\xc3\xa9.txt", "a?b"}) {
        if (core::safeZipName(bad)) std::printf("  unsafe name passed: %s\n", bad);
        check(!core::safeZipName(bad), "names: an unsafe one refused");
    }

    // A round trip, a big file streamed in pieces.
    std::string big(300 * 1024, 'x');
    for (size_t i = 0; i < big.size(); i += 7) big[i] = char('a' + i % 26);
    const fs::path zip = dir / "mod.zip";
    check(core::writeZip(zip.string(), {{"mod.toml", bytes("id = \"m\"\n")},
                                        {"config/", {}},
                                        {"config/ui.toml", bytes("[recolour]\n")},
                                        {"big/file.bin", bytes(big)}}),
          "write: a zip");
    uint64_t lastDone = 0, lastTotal = 0;
    check(core::unpackZip(zip.string(), (dir / "out").string(), limits, &error,
                          [&](uint64_t done, uint64_t total) {
                              lastDone = done, lastTotal = total;
                              return true;
                          }),
          "unpack: done");
    check(text(dir / "out" / "mod.toml") == "id = \"m\"\n" &&
              text(dir / "out" / "config" / "ui.toml") == "[recolour]\n" &&
              text(dir / "out" / "big" / "file.bin") == big,
          "unpack: every file as it was");
    check(lastTotal == lastDone && lastTotal == 9 + 11 + big.size(), "unpack: progress to the end");
    check(!core::unpackZip(zip.string(), (dir / "out").string(), limits, &error), "unpack: never into a folder there");

    // Unsafe zips: nothing written.
    const auto refused = [&](const char* what, const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files) {
        const fs::path z = dir / "bad.zip", out = dir / "bad";
        core::writeZip(z.string(), files);
        const bool ok = core::unpackZip(z.string(), out.string(), limits, &error);
        check(!ok && !fs::exists(out) && !fs::exists(dir / "escaped"), what);
    };
    refused("refused: a name going up", {{"ok.txt", bytes("1")}, {"../escaped", bytes("2")}});
    refused("refused: an absolute name", {{"/escaped", bytes("2")}});
    refused("refused: two names the same with case ignored", {{"A.txt", bytes("1")}, {"a.txt", bytes("2")}});
    refused("refused: a file where a folder is", {{"a", bytes("1")}, {"a/b", bytes("2")}});
    core::ZipLimits small;
    small.maxBytes = 1000;
    {
        core::writeZip((dir / "big.zip").string(), {{"big.bin", bytes(big)}});
        check(!core::unpackZip((dir / "big.zip").string(), (dir / "small").string(), small, &error) &&
                  !fs::exists(dir / "small"),
              "refused: larger than the limit");
        core::ZipLimits tight;
        tight.maxRatio = 2;
        check(!core::unpackZip((dir / "big.zip").string(), (dir / "tight").string(), tight, &error),
              "refused: packed too tightly");
    }

    // A damaged zip: the half-made folder removed.
    {
        std::string data = text(zip);
        const size_t at = 30 + 8 + 4;  // inside mod.toml's deflated data
        data[at] = char(data[at] ^ 0x5a);
        std::ofstream(dir / "damaged.zip", std::ios::binary) << data;
        check(!core::unpackZip((dir / "damaged.zip").string(), (dir / "damaged").string(), limits, &error) &&
                  !fs::exists(dir / "damaged"),
              "refused: damaged data, nothing left");
        std::ofstream(dir / "notzip.zip", std::ios::binary) << "hello";
        check(!core::unpackZip((dir / "notzip.zip").string(), (dir / "nz").string(), limits, &error) &&
                  error == "not a zip file",
              "refused: not a zip");
    }

    // Stopped partway: nothing left.
    check(!core::unpackZip(zip.string(), (dir / "stopped").string(), limits, &error,
                           [](uint64_t done, uint64_t) { return done < 1000; }) &&
              !fs::exists(dir / "stopped"),
          "stopped: nothing left");

    fs::remove_all(dir, ec);
    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
