// The error screen's texts (data/error-screen.toml, compiled in): every game
// language, every message with the same {n} as English's, and every letter
// in Engstrom's own font; a message formatted with its arguments.

#include "play/error_texts.h"
#include "play/text_font.h"

#include <cstdio>
#include <set>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

// The {n} a message names.
std::set<char> placeholders(const std::string& s) {
    std::set<char> out;
    for (size_t i = 0; i + 2 < s.size(); ++i) {
        if (s[i] == '{' && s[i + 2] == '}') out.insert(s[i + 1]);
    }
    return out;
}

} // namespace

int main() {
    const auto& languages = play::errorLanguages();
    check(languages.size() == 8, "the game's eight languages");
    check(!languages.empty() && languages.front().id == "english" && languages.front().text.size() > 30,
          "English first, with its texts");
    const play::ErrorLanguage& english = languages.front();
    for (const play::ErrorLanguage& l : languages) {
        check(!l.locale.empty(), l.id + ": a locale");
        for (const auto& [key, text] : english.text) {
            const auto it = l.text.find(key);
            check(it != l.text.end(), l.id + ": has " + key);
            if (it != l.text.end())
                check(placeholders(it->second) == placeholders(text), l.id + ": " + key + "'s {n} as English's");
        }
        for (const auto& [key, text] : l.text) {
            check(english.text.count(key) == 1, l.id + ": " + key + " is one of English's");
            for (char32_t c : play::TextFont::codepoints(text)) {
                char hex[16];
                std::snprintf(hex, sizeof hex, "U+%04X", unsigned(c));
                check(play::TextFont::covers(c), l.id + ": " + key + ": " + hex + " in the font");
            }
        }
    }

    // Formatting: arguments in the same language, lists joined.
    if (languages.size() > 2) {
        const play::ErrorLanguage& german = languages[2];
        const play::Message m = play::Message::text(
            "verdict_missing",
            {play::Message::list(
                {play::Message::plain("ui.dat"), play::Message::text("folder_name", {play::Message::plain("cars")})})});
        check(play::formatMessage(m, english) == "missing: ui.dat, cars (folder)", "English: a list with a folder");
        check(play::formatMessage(m, german) == "fehlt: ui.dat, cars (Ordner)", "German: the same");
    }
    check(play::TextFont::codepoints("aé\xd0\x96") == std::vector<char32_t>{U'a', 0xe9, 0x416}, "UTF-8 decoded");
    check(play::TextFont::codepoints("\xff") == std::vector<char32_t>{0xfffd}, "a bad byte: U+FFFD");

    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
