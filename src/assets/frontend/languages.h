#pragma once

// The game's languages (config/languages.toml; docs/formats/startup.md,
// "Languages") and the one the game runs in: its string table, its windows'
// captions, its controls file and prompt textures. Set once at start-up,
// as the mod layers are (core::setLayers); everything that reads the
// game's text asks for it here. A language's file missing from an install
// is taken from English.

#include "core/game_files.h"

#include <string>
#include <vector>

namespace assets {

struct Language {
    std::string id = "english";      // english, french, ... czech, polish, russian
    std::string name = "ENGLISH";    // as the GAME page's LANGUAGE row shows it
    std::string label = "LANGUAGE";  // that row's caption in this language
    int windows = 9;                 // the game's own setting's value (JuicedConfig's `language`)
    std::string letter = "e";        // controls_dx9_<letter>.txt, ui_selecta_<letter>, speech race<letter>
    std::string text = "english.txt";
    std::string captions = "english", extension = "eng";  // windows\<captions>\<window>.<extension>
    int movieTrack = 0;  // the sound track of a movie with one per language (the game's language number)
};

// The languages in config/languages.toml (English alone if it is missing).
std::vector<Language> parseLanguages(const std::string& toml, const std::string& source);
std::vector<Language> loadLanguages();

// The language the game runs in (English until set).
void setLanguage(const Language& language);
const Language& language();
const Language& englishLanguage();
// The language with this id (any case), or with this value of the game's
// own setting; English when none has it.
Language findLanguage(const std::vector<Language>& languages, const std::string& id);
Language findLanguage(const std::vector<Language>& languages, int windows);

// Engstrom's own text `key` (config/strings.toml and the mods' over it) in
// the current language, else in English, else `fallback` (empty: the key).
std::string portText(const std::string& key, const std::string& fallback = {});

// The languages this install has text for (English always).
std::vector<Language> installedLanguages(core::GameFiles& files);

// The game's string table in the current language (scripts.dat mounted on
// `files`), or English's when the install has none for it.
std::vector<std::string> readGameText(core::GameFiles& files);

} // namespace assets
