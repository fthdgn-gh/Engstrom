#include "assets/frontend/languages.h"

#include "assets/frontend/game_text.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>
#include <map>

namespace assets {

namespace {

Language& current() {
    static Language language;
    return language;
}

} // namespace

namespace {

// The file's languages over `out`: each by its id, changed or added.
void addLanguages(std::vector<Language>& out, const std::string& toml, const std::string& source, bool added) {
    const toml::table config = core::parseConfig(toml, source);
    const toml::array* list = config["language"].as_array();
    if (list) {
        for (const toml::node& n : *list) {
            const toml::table* t = n.as_table();
            if (!t) continue;
            std::string id = "english";
            if (const toml::node* v = t->get("id")) id = core::configText(*v);
            auto known = std::find_if(out.begin(), out.end(), [&](const Language& o) { return o.id == id; });
            if (known == out.end()) {
                known = out.insert(out.end(), Language{});
                known->windows = added ? -1 : known->windows;
                known->added = added;
            }
            Language& l = *known;
            const auto text = [&](const char* key, std::string& value) {
                if (const toml::node* v = t->get(key)) value = core::configText(*v);
            };
            text("id", l.id);
            text("name", l.name);
            text("label", l.label);
            text("letter", l.letter);
            text("text", l.text);
            text("captions", l.captions);
            text("extension", l.extension);
            if (t->get("letter")) l.messages = "jettext" + l.letter + ".txt";
            text("messages", l.messages);
            text("letters", l.letters);
            text("font", l.font);
            text("thousands", l.thousands);
            if (const toml::node* v = t->get("dollar-last")) l.dollarLast = v->value_or(false);
            if (const toml::node* v = t->get("plain-dates")) l.plainDates = v->value_or(false);
            if (const toml::node* v = t->get("windows")) l.windows = int(v->value_or<int64_t>(l.windows));
            if (const toml::node* v = t->get("movie-track")) l.movieTrack = int(v->value_or<int64_t>(0));
        }
    }
}

} // namespace

std::vector<Language> parseLanguages(const std::string& toml, const std::string& source) {
    std::vector<Language> out;
    addLanguages(out, toml, source, false);
    if (out.empty()) out.push_back(Language{});
    return out;
}

std::vector<Language> loadLanguages() {
    std::vector<Language> out;
    const auto files = core::GameFiles::readConfigLayers("languages.toml");
    for (size_t f = 0; f < files.size(); ++f) {
        std::vector<Language> with = out;
        try {
            addLanguages(with, files[f].text, files[f].source, f > 0);
            out = std::move(with);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    if (out.empty()) out.push_back(Language{});
    return out;
}

void setLanguage(const Language& language) {
    current() = language;
    core::logInfo("language: " + language.id);
}

std::string portText(const std::string& key, const std::string& fallback) {
    // Each language's table read once (the port's file, then each mod's),
    // again when the mods change.
    static std::map<std::string, std::map<std::string, std::string>> tables;
    static unsigned readIn = core::layersGeneration();
    if (readIn != core::layersGeneration()) {
        tables.clear();
        readIn = core::layersGeneration();
    }
    const auto table = [](const std::string& id) -> const std::map<std::string, std::string>& {
        auto known = tables.find(id);
        if (known != tables.end()) return known->second;
        std::map<std::string, std::string> texts;
        bool ours = false;  // one of the port's own languages
        const auto files = core::GameFiles::readConfigLayers("strings.toml");
        for (size_t f = 0; f < files.size(); ++f) {
            const core::GameFiles::ConfigText& file = files[f];
            try {
                const toml::table t = core::parseConfig(file.text, file.source);
                if (const toml::table* lang = t[id].as_table()) {
                    ours = ours || f == 0;
                    for (const auto& [name, value] : *lang) {
                        // No mod changes the way out of a mod: the MODS
                        // screen's texts are the port's (the first file) in
                        // its languages, a mod's only in one a mod adds.
                        const std::string n(name.str());
                        std::string text = core::configText(value);
                        if (f > 0 && n.compare(0, 5, "mods.") == 0 && (ours || text.empty())) continue;
                        texts[n] = std::move(text);
                    }
                }
            } catch (const std::exception& e) {
                core::logWarning(e.what());
            }
        }
        return tables[id] = std::move(texts);
    };
    for (const std::string& id : {language().id, std::string("english")}) {
        const auto& texts = table(id);
        if (auto it = texts.find(key); it != texts.end()) return it->second;
    }
    return fallback.empty() ? key : fallback;
}

const Language& language() {
    return current();
}

const Language& englishLanguage() {
    static const Language english;
    return english;
}

Language findLanguage(const std::vector<Language>& languages, const std::string& id) {
    for (const Language& l : languages) {
        if (core::toLower(l.id) == core::toLower(id)) return l;
    }
    return englishLanguage();
}

Language findLanguage(const std::vector<Language>& languages, int windows) {
    for (const Language& l : languages) {
        if (l.windows == windows) return l;
    }
    return englishLanguage();
}

std::vector<Language> installedLanguages(core::GameFiles& files) {
    std::vector<Language> out;
    for (const Language& l : loadLanguages()) {
        if (l.id == englishLanguage().id || files.read(l.text)) out.push_back(l);
    }
    if (out.empty()) out.push_back(englishLanguage());
    return out;
}

int fillText(std::vector<std::string>& lines, const std::vector<std::string>& english) {
    if (lines.size() < english.size()) lines.resize(english.size());
    int filled = 0;
    for (size_t i = 0; i < english.size(); ++i) {
        if (lines[i].empty() && !english[i].empty()) {
            lines[i] = english[i];
            ++filled;
        }
    }
    return filled;
}

std::vector<std::string> readGameText(core::GameFiles& files) {
    // English's lines where the language has none (a missing file, or a
    // shorter or partly empty table: patch 1.1's Czech lacks some).
    std::vector<std::string> english;
    if (auto text = files.read(englishLanguage().text)) english = parseGameText(*text);
    if (language().id == englishLanguage().id) return english;
    auto text = files.read(language().text);
    if (!text) {
        core::logInfo("no " + language().text + ": English text");
        return english;
    }
    std::vector<std::string> lines = parseGameText(*text);
    const int filled = fillText(lines, english);
    if (filled > 0) core::logInfo(language().text + ": " + std::to_string(filled) + " lines in English");
    return lines;
}

} // namespace assets
