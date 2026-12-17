#pragma once

// Sound files added by the player and by the enabled mods (sound packs,
// docs/port/modding.md, "Sound packs"): music for the soundtrack and the
// menus, and sounds that replace the game's own by name. Their folders:
//
//   music/          the soundtrack's added tracks
//   music/menu/     the menu music, in place of the game's loop
//   sounds/<bank>/  a sound of the game's bank by its name (`ui`, `race`, `cruise`)
//
// in each enabled mod and in the player's own folder (core::Layers::userDir),
// which is searched last and wins. Only the files' names are read here: the
// sound is FFmpeg's to decode (video::decodeAudio), its tags video::readTags.

#include <map>
#include <string>
#include <vector>

namespace core {

// A name ending in an extension the build decodes as sound: .ogg, .opus,
// .mp3, .flac, .wav, .m4a (any case).
bool isSoundFile(const std::string& name);

struct SoundFile {
    std::string id;    // "<mod id>/<file name>" or "user/<file name>": stable across runs
    std::string path;  // UTF-8, for FFmpeg
    std::string name;  // the file's name
};

// The sound files directly in `folder` ("music", "music/menu"; matched
// ignoring case) of every enabled mod in load order, then of the player's
// folder; each source's sorted by name.
std::vector<SoundFile> soundFiles(const std::string& folder);

// The files replacing sounds of `folder` ("sounds/ui"), by the sound's name
// in lower case (the file's without its extension): the player's own, else
// the last loaded mod's. Read once per bank loaded, not per sound.
std::map<std::string, std::string> replacementSounds(const std::string& folder);

} // namespace core
