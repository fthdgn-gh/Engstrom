// Tests for core/sound_files.h (docs/port/modding.md, "Sound packs"): the
// sound files of the enabled mods and of the player's folder, in layer
// order, and the sounds they replace by name. Names only: no decoding.

#include "core/sound_files.h"
#include "core/layers.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

namespace fs = std::filesystem;

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

void touch(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << "x";
}

core::Mod mod(const std::string& id, const fs::path& folder) {
    core::Mod m;
    m.id = id;
    m.folder = folder.string();
    return m;
}

} // namespace

int main() {
    const fs::path root = fs::temp_directory_path() / "engstrom_sound_files_test";
    fs::remove_all(root);
    const fs::path alpha = root / "mods" / "alpha", beta = root / "mods" / "beta", user = root / "user";
    // One folder per name: "Music" and "music" side by side are two folders
    // on a case-sensitive file system (Linux), one on Windows.
    touch(alpha / "Music" / "b.mp3");
    touch(alpha / "Music" / "a.OGG");
    touch(alpha / "Music" / "notes.txt");
    touch(alpha / "Music" / "menu" / "theme.flac");
    touch(alpha / "sounds" / "ui" / "select.wav");
    touch(alpha / "sounds" / "ui" / "click.wav");
    touch(beta / "sounds" / "UI" / "Select.opus");
    touch(user / "music" / "mine.m4a");
    touch(user / "sounds" / "ui" / "click.ogg");

    check(core::isSoundFile("x.mp3") && core::isSoundFile("X.FLAC") && core::isSoundFile("a.b.opus") &&
              !core::isSoundFile("x.txt") && !core::isSoundFile(".ogg") && !core::isSoundFile("mp3"),
          "isSoundFile: the decoded extensions, any case");

    core::Layers layers;
    layers.mods = {mod("alpha", alpha), mod("beta", beta)};
    layers.userDir = user.u8string() + "/";
    core::setLayers(layers);

    const std::vector<core::SoundFile> music = core::soundFiles("music");
    check(music.size() == 3 && music[0].id == "alpha/a.OGG" && music[1].id == "alpha/b.mp3" &&
              music[2].id == "user/mine.m4a",
          "soundFiles: mods in load order then the player's, each sorted, folder case ignored, other files left out");
    check(core::soundFiles("music/menu").size() == 1 && core::soundFiles("music/menu")[0].name == "theme.flac",
          "soundFiles: music/menu/ apart from music/");

    const auto ui = core::replacementSounds("sounds/ui");
    check(ui.size() == 2 && fs::path(ui.at("select")).filename() == "Select.opus" &&
              fs::path(ui.at("click")).parent_path().parent_path().parent_path() == user,
          "replacementSounds: by lower-case name, the later mod's over the earlier's, the player's over both");
    check(core::replacementSounds("sounds/race").empty(), "replacementSounds: none where no source has the folder");

    core::setLayers({});
    check(core::soundFiles("music").empty(), "no mods and no user folder: nothing");

    fs::remove_all(root);
    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
