#include "assets/frontend/car_groups.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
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

void addModCarGroups(CarGroups& groups) {
    // The menu's names, in the file's order (car_groups.h).
    static const char* const kNames[] = {"G", "F", "E", "D", "C", "B", "A", "ALL"};
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("car-groups.toml")) {
        try {
            const toml::table config = core::parseConfig(layer.text, layer.source);
            const toml::array* cars = config["car"].as_array();
            if (!cars) continue;
            for (const toml::node& node : *cars) {
                const toml::table* car = node.as_table();
                const std::string id = car ? (*car)["id"].value_or(std::string()) : std::string();
                const toml::array* in = car ? (*car)["groups"].as_array() : nullptr;
                if (id.empty() || !in) {
                    core::logWarning(layer.source + ": a [[car]] without id or groups");
                    continue;
                }
                for (const toml::node& g : *in) {
                    const std::string name = core::toUpper(g.value_or(std::string()));
                    const auto at = std::find(std::begin(kNames), std::end(kNames), name);
                    if (at == std::end(kNames) || size_t(at - std::begin(kNames)) >= groups.size()) {
                        core::logWarning(layer.source + ": " + id + ": no group " + name);
                        continue;
                    }
                    std::vector<std::string>& group = groups[size_t(at - std::begin(kNames))];
                    const bool there = std::any_of(group.begin(), group.end(), [&](const std::string& c) {
                        return core::toLower(c) == core::toLower(id);
                    });
                    if (!there) group.push_back(id);
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
}

} // namespace assets
