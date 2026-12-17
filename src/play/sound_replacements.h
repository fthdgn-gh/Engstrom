#pragma once

// The game's recorded sounds replaced by sound packs (core/sound_files.h;
// docs/port/modding.md, "Sound packs"): a file in a mod's or the player's
// sounds/<bank>/ named after a sound of the bank plays in its place. The
// replaceable banks are the ones that are not the cars': the menus' (`ui`,
// its car horns aside), the race's 2D sounds (`race`) and Show Off's crowd
// calls (`cruise`). Engines are made from their tables; crashes, skids and
// horns stay the game's.

#include "assets/audio/audio_bank.h"
#include "game/audio/race_audio.h"

#include <optional>
#include <string>

namespace play {

// A sound file decoded whole, as a bank's sample would be: up to
// kMaxReplacementSeconds of it (a longer one is cut, with a warning).
// Nothing when it cannot be decoded (logged).
constexpr double kMaxReplacementSeconds = 20.0;
std::optional<assets::AudioSample> decodeSoundFile(const std::string& path);

// For game::RaceAudio: the race banks' replaceable sounds, the files found
// once as the race loads, each decoded when its bank asks for it.
game::RaceAudio::ReplaceSound raceSoundReplacer();

} // namespace play
