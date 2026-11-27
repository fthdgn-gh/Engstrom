#include "assets/frontend/car_groups.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <sstream>

namespace assets {

CarGroups parseCarGroups(const std::string& text, const std::string& name) {
    CarGroups groups;
    std::istringstream lines(text);
    std::string line;
    int number = 0;
    while (std::getline(lines, line)) {
        ++number;
        line = core::trim(line.substr(0, line.find(';')));  // comments run from ';'
        if (line.empty()) continue;
        std::istringstream words(line);
        std::string keyword, value;
        words >> keyword >> value;
        const std::string key = core::toLower(keyword);
        if (key == "level") {
            groups.emplace_back();
        } else if (key == "car") {
            if (groups.empty() || value.empty())
                throw core::ParseError(name + " line " + std::to_string(number) + ": a Car outside a Level");
            groups.back().push_back(value);
        } else {
            throw core::ParseError(name + " line " + std::to_string(number) + ": unknown keyword " + keyword);
        }
    }
    return groups;
}

} // namespace assets
