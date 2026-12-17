#include "core/sound_files.h"

#include "core/layers.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>

namespace core {

namespace fs = std::filesystem;

namespace {

// One source's folder (a mod's, the player's): its sound files, sorted.
std::vector<SoundFile> listFolder(const fs::path& folder, const std::string& idPrefix) {
    std::vector<SoundFile> out;
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return out;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        // UTF-8 throughout: players' music has names in every script, and
        // FFmpeg's file protocol takes UTF-8 paths.
        const std::string name = it->path().filename().u8string();
        if (!isSoundFile(name)) continue;
        out.push_back({idPrefix + "/" + name, it->path().u8string(), name});
    }
    std::sort(out.begin(), out.end(),
              [](const SoundFile& a, const SoundFile& b) { return toLower(a.name) < toLower(b.name); });
    return out;
}

// `folder` under `base` matched ignoring case, as a path (none: empty).
fs::path findFolder(const std::string& base, const std::string& folder) {
    const std::string found = findIgnoringCase(base, folder);
    return found.empty() ? fs::path() : fs::path(found);
}

std::string stem(const std::string& name) {
    const size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

} // namespace

bool isSoundFile(const std::string& name) {
    static const char* const kExtensions[] = {".ogg", ".opus", ".mp3", ".flac", ".wav", ".m4a"};
    const std::string lower = toLower(name);
    for (const char* e : kExtensions) {
        const std::string ext(e);
        if (lower.size() > ext.size() && lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0) return true;
    }
    return false;
}

std::vector<SoundFile> soundFiles(const std::string& folder) {
    std::vector<SoundFile> out;
    for (const Mod& mod : layers().mods) {
        // A chosen option's file replaces the mod's own of the same name.
        std::vector<SoundFile> files;
        for (const std::string& f : mod.folders()) {
            const fs::path dir = findFolder(f, folder);
            if (dir.empty()) continue;
            for (SoundFile& s : listFolder(dir, mod.id)) {
                auto same = std::find_if(files.begin(), files.end(),
                                         [&](const SoundFile& x) { return toLower(x.name) == toLower(s.name); });
                if (same != files.end())
                    *same = std::move(s);
                else
                    files.push_back(std::move(s));
            }
        }
        out.insert(out.end(), files.begin(), files.end());
    }
    const std::string& user = layers().userDir;
    if (!user.empty()) {
        const std::vector<SoundFile> own = listFolder(fs::u8path(user) / fs::u8path(folder), "user");
        out.insert(out.end(), own.begin(), own.end());
    }
    return out;
}

std::map<std::string, std::string> replacementSounds(const std::string& folder) {
    std::map<std::string, std::string> out;
    for (const SoundFile& s : soundFiles(folder)) out[toLower(stem(s.name))] = s.path;  // the last source wins
    return out;
}

} // namespace core
