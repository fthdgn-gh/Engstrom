#include "assets/frontend/languages.h"

#include "assets/frontend/game_text.h"
#include "core/config_file.h"
#include "core/log.h"
#include "core/text.h"

namespace assets {

namespace {

Language& current() {
    static Language language;
    return language;
}

} // namespace

std::vector<Language> parseLanguages(const std::string& toml, const std::string& source) {
    std::vector<Language> out;
    const toml::table config = core::parseConfig(toml, source);
    const toml::array* list = config["language"].as_array();
    if (list) {
        for (const toml::node& n : *list) {
            const toml::table* t = n.as_table();
            if (!t) continue;
            Language l;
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
            if (const toml::node* v = t->get("windows")) l.windows = int(v->value_or<int64_t>(9));
            if (const toml::node* v = t->get("movie-track")) l.movieTrack = int(v->value_or<int64_t>(0));
            out.push_back(l);
        }
    }
    if (out.empty()) out.push_back(Language{});
    return out;
}

std::vector<Language> loadLanguages() {
    if (auto data = core::GameFiles::readConfig("languages.toml")) {
        try {
            return parseLanguages({data->begin(), data->end()}, "languages.toml");
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return {Language{}};
}

void setLanguage(const Language& language) {
    current() = language;
    core::logInfo("language: " + language.id);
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
    if (lines.size() < english.size()) lines.resize(english.size());
    int filled = 0;
    for (size_t i = 0; i < english.size(); ++i) {
        if (lines[i].empty() && !english[i].empty()) {
            lines[i] = english[i];
            ++filled;
        }
    }
    if (filled > 0) core::logInfo(language().text + ": " + std::to_string(filled) + " lines in English");
    return lines;
}

} // namespace assets
