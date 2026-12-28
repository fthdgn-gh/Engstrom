#include "assets/frontend/crews.h"

#include <cstdlib>
#include <sstream>

namespace assets {

std::vector<Crew> parseCrews(const std::string& text) {
    std::vector<Crew> crews;
    std::istringstream in(text);
    std::string line;
    Crew* crew = nullptr;
    while (std::getline(in, line)) {
        const size_t comment = line.find(';');
        if (comment != std::string::npos) line.resize(comment);
        std::istringstream words(line);
        std::string key;
        if (!(words >> key)) continue;
        if (key == "[BeginCrew]") {
            crews.push_back({});
            crew = &crews.back();
            words >> crew->index;
        } else if (key == "[EndCrew]") {
            crew = nullptr;
        } else if (key == "DriverName" && crew) {
            // "name in quotes" skill aggression
            const size_t open = line.find('"'), close = open == std::string::npos ? open : line.find('"', open + 1);
            if (close == std::string::npos) continue;
            CrewDriver d;
            d.name = line.substr(open + 1, close - open - 1);
            std::istringstream values(line.substr(close + 1));
            values >> d.skill >> d.aggression;
            crew->drivers.push_back(d);
        }
    }
    return crews;
}

const CrewDriver* crewDriver(const std::vector<Crew>& crews, int index, int member) {
    for (const Crew& c : crews) {
        if (c.index != index || c.drivers.empty()) continue;
        return &c.drivers[member > 0 && size_t(member) < c.drivers.size() ? size_t(member) : 0];
    }
    return nullptr;
}

} // namespace assets
