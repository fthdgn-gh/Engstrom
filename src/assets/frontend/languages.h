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
    std::string messages = "jettexte.txt";  // the save messages, in scripts.dat (jettext<letter>.txt unless named)
    std::string letters;                    // letters its texts need that the game's fonts may lack (addLetters)
    std::string font;                       // ui.dat's fonts\<font>.ttf: where letters of another alphabet come from
    std::string thousands = ",";            // between a number's thousands
    bool dollarLast = false;                // "1.000 $", not "$1.000"
    bool plainDates = false;                // "3 May", no "3rd"
    bool added = false;                     // a mod's: a text it lacks is English's, line by line
};

// The languages in config/languages.toml (English alone if it is missing),
// then those the mods' own languages.toml add (by id: one known is changed).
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

// `lines`' empty ones (and those past its end) taken from `english`; how many.
int fillText(std::vector<std::string>& lines, const std::vector<std::string>& english);

// The game's string table in the current language (scripts.dat mounted on
// `files`), or English's when the install has none for it.
std::vector<std::string> readGameText(core::GameFiles& files);

} // namespace assets
