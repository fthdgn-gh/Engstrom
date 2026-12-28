#pragma once

// The crews (scripts.dat: cmscrews.txt, "CMS Crew def file"): text,
// [BeginCrew] n ... [EndCrew], crew 0 the player's. Only the drivers are
// read for now: `DriverName "name" skill aggression`, the leader first. An
// arcade race's driver n is crew n's leader (docs/formats/opponents.md).

#include <string>
#include <vector>

namespace assets {

struct CrewDriver {
    std::string name;
    float skill = 0;       // 0..100: the AI's base skill x 100
    float aggression = 0;  // 0..100
};

struct Crew {
    int index = 0;
    std::vector<CrewDriver> drivers;  // the leader first
};

std::vector<Crew> parseCrews(const std::string& text);

// Crew `index`'s driver, 0 its leader (the leader too for a member it has
// not), or null.
const CrewDriver* crewDriver(const std::vector<Crew>& crews, int index, int member = 0);

} // namespace assets
