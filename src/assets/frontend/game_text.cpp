#include "assets/frontend/game_text.h"

#include "core/text.h"

#include <cstdint>

namespace assets {

std::vector<std::string> parseGameText(const std::vector<uint8_t>& data) {
    std::vector<std::string> lines = core::utf16Lines(data);
    for (std::string& line : lines) {
        line = core::trim(line);
        // A quoted line runs to its closing quote, or, with none (english.txt's
        // "LEVEL 2), to the end, as the game's tokenizer reads it.
        const size_t open = line.find('"'), close = line.rfind('"');
        if (open != std::string::npos && close > open) {
            line = line.substr(open + 1, close - open - 1);
        } else if (open != std::string::npos) {
            line = line.substr(open + 1);
        }
    }
    return lines;
}

} // namespace assets
