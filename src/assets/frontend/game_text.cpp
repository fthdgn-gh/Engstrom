#include "assets/frontend/game_text.h"

#include "core/text.h"

#include <cstdint>

namespace assets {

std::vector<std::string> parseGameText(const std::vector<uint8_t>& data) {
    std::vector<std::string> lines = core::utf16Lines(data);
    for (std::string& line : lines) {
        line = core::trim(line);
        const size_t open = line.find('"'), close = line.rfind('"');
        if (open != std::string::npos && close > open) line = line.substr(open + 1, close - open - 1);
    }
    return lines;
}

} // namespace assets
