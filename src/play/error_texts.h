#pragma once

// The error screen's texts in the game's languages (data/error-screen.toml,
// compiled in): parsed once; a message id formatted with its arguments.

#include "play/problem.h"

#include <map>
#include <string>
#include <vector>

namespace play {

struct ErrorLanguage {
    std::string id;      // as config/languages.toml's ("english", ...)
    std::string locale;  // the system language that puts it first ("en", ...)
    std::map<std::string, std::string> text;
};

// The languages in the table's order, English first. Never throws: a table
// that does not parse leaves English with no texts (messages show their ids).
const std::vector<ErrorLanguage>& errorLanguages();

// `message` in `language` (a missing text: English's, else the id).
std::string formatMessage(const Message& message, const ErrorLanguage& language);

// The table as it is compiled in (for its test).
std::string errorTextTable();

} // namespace play
