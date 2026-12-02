#include "play/error_texts.h"

#include "core/config_file.h"

#include <exception>

namespace play {

namespace embedded {
// data/error-screen.toml (cmake/EmbedFile.cmake).
extern const unsigned char errorScreenTexts[];
extern const std::size_t errorScreenTextsSize;
} // namespace embedded

std::string errorTextTable() {
    return {reinterpret_cast<const char*>(embedded::errorScreenTexts), embedded::errorScreenTextsSize};
}

const std::vector<ErrorLanguage>& errorLanguages() {
    static const std::vector<ErrorLanguage> languages = [] {
        std::vector<ErrorLanguage> out;
        try {
            const toml::table table = core::parseConfig(errorTextTable(), "error-screen.toml");
            if (const toml::array* list = table["language"].as_array()) {
                for (const toml::node& node : *list) {
                    const toml::table* t = node.as_table();
                    if (!t) continue;
                    ErrorLanguage l;
                    l.id = (*t)["id"].value_or(std::string());
                    l.locale = (*t)["locale"].value_or(std::string());
                    if (const toml::table* texts = (*t)["text"].as_table()) {
                        for (const auto& [key, value] : *texts)
                            l.text[std::string(key.str())] = core::configText(value);
                    }
                    if (!l.id.empty()) out.push_back(std::move(l));
                }
            }
        } catch (const std::exception&) {
            out.clear();
        }
        if (out.empty()) out.push_back({"english", "en", {}});
        return out;
    }();
    return languages;
}

std::string formatMessage(const Message& message, const ErrorLanguage& language) {
    if (message.id.empty()) return message.raw;
    if (message.id == "#list") {
        std::string out;
        for (const Message& item : message.args) out += (out.empty() ? "" : ", ") + formatMessage(item, language);
        return out;
    }
    const ErrorLanguage& english = errorLanguages().front();
    std::string pattern;
    if (auto it = language.text.find(message.id); it != language.text.end()) {
        pattern = it->second;
    } else if (auto e = english.text.find(message.id); e != english.text.end()) {
        pattern = e->second;
    } else {
        pattern = message.id;
    }
    // {n}: the n-th argument, formatted in the same language.
    std::string out;
    for (size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && pattern[i + 2] == '}' && pattern[i + 1] >= '0' &&
            pattern[i + 1] <= '9') {
            const size_t n = size_t(pattern[i + 1] - '0');
            if (n < message.args.size()) out += formatMessage(message.args[n], language);
            i += 2;
        } else {
            out += pattern[i];
        }
    }
    return out;
}

std::string Problem::text() const {
    const ErrorLanguage& en = errorLanguages().front();
    std::string out = formatMessage(title, en);
    for (const Message& m : what) out += "\n" + formatMessage(m, en);
    if (!looked.empty()) out += "\n" + formatMessage(Message::text("heading_looked"), en);
    for (const Place& p : looked) {
        out += "\n  " + formatMessage(p.where, en) + ": " +
               (p.folder.empty() ? formatMessage(Message::text("none"), en) : p.folder) + ": " +
               formatMessage(p.verdict, en);
    }
    if (!todo.empty()) out += "\n" + formatMessage(Message::text("heading_todo"), en);
    for (const Message& m : todo) out += "\n  " + formatMessage(m, en);
    return out;
}

} // namespace play
