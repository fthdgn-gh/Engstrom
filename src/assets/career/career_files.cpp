#include "assets/career/career_files.h"

#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

// A line's words up to a ';' outside quotes; "quoted text" is one word.
std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        if (i >= line.size() || line[i] == ';') break;
        if (line[i] == '"') {
            const size_t end = line.find('"', i + 1);
            out.push_back(line.substr(i + 1, end == std::string::npos ? std::string::npos : end - i - 1));
            i = end == std::string::npos ? line.size() : end + 1;
        } else {
            const size_t end = line.find_first_of(" \t\r;", i);
            out.push_back(line.substr(i, end == std::string::npos ? std::string::npos : end - i));
            i = end == std::string::npos ? line.size() : end;
        }
    }
    return out;
}

// Word `i`, as the game's atol / atof read it (0 when missing).
int intAt(const std::vector<std::string>& w, size_t i) {
    return i < w.size() ? int(std::strtol(w[i].c_str(), nullptr, 10)) : 0;
}
float floatAt(const std::vector<std::string>& w, size_t i) {
    return i < w.size() ? std::strtof(w[i].c_str(), nullptr) : 0.0f;
}
std::string textAt(const std::vector<std::string>& w, size_t i) {
    return i < w.size() ? w[i] : std::string();
}

// Calls onLine(key in lower case, words) for each line with a keyword.
template <class F>
void forEachLine(const std::string& text, F&& onLine) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const std::vector<std::string> w = words(line);
        if (!w.empty()) onLine(core::toLower(w[0]), w);
    }
}

CareerRoute route(const std::vector<std::string>& w, bool withDifficulty) {
    CareerRoute r;
    r.track = textAt(w, 1);
    r.world = textAt(w, 2);
    r.km = floatAt(w, 3);
    if (withDifficulty) r.difficulty = intAt(w, 4);
    return r;
}

CrewFile::Rgb rgb(const std::vector<std::string>& w, size_t first) {
    return {uint8_t(intAt(w, first)), uint8_t(intAt(w, first + 1)), uint8_t(intAt(w, first + 2))};
}

} // namespace

int crewNumber(const std::string& name) {
    static const char* const kNames[kCareerCrews] = {"players crew", "urban maulerz", "angel west brotherhood",
                                                     "vixens",       "the wild cats", "omega tau",
                                                     "public chaos", "the lordz",     "legion"};
    const std::string want = core::toLower(name);
    for (int i = 0; i < kCareerCrews; ++i) {
        if (want == kNames[i]) return i;
    }
    return -1;
}

std::array<CrewFile, kCareerCrews> parseCareerCrews(const std::string& text) {
    std::array<CrewFile, kCareerCrews> crews{};
    CrewFile* crew = nullptr;
    size_t shortNames = 0, factors = 0;
    forEachLine(text, [&](const std::string& key, const std::vector<std::string>& w) {
        if (key == "[begincrew]") {
            const int n = intAt(w, 1);
            crew = n >= 0 && n < kCareerCrews ? &crews[size_t(n)] : nullptr;
            shortNames = factors = 0;
            return;
        }
        if (key == "[endcrew]") {
            crew = nullptr;
            return;
        }
        if (!crew) return;
        CrewFile& c = *crew;
        if (key == "carcolours") {
            c.base = rgb(w, 1);
            c.metallic = rgb(w, 4);
            c.metallicShine = floatAt(w, 7);
            c.pearl = rgb(w, 8);
            c.pearlShine = floatAt(w, 11);
        } else if (key == "neoncolour") {
            c.neon = intAt(w, 1);
        } else if (key == "wheels") {
            c.wheels = intAt(w, 1);
        } else if (key == "wheelcolor") {
            c.wheelColour = intAt(w, 1);
        } else if (key == "entrancefee") {
            c.entranceFee = intAt(w, 1);
        } else if (key == "prizemoney") {
            c.prizes = {intAt(w, 1), intAt(w, 2), intAt(w, 3)};
        } else if (key == "drivername") {
            if (c.members.size() < size_t(kCrewMembers))
                c.members.push_back({textAt(w, 1), {}, floatAt(w, 2), floatAt(w, 3)});
        } else if (key == "shortdrivername") {
            if (shortNames < c.members.size()) c.members[shortNames].shortName = textAt(w, 1);
            ++shortNames;
        } else if (key == "willattendat") {
            const int n = crewNumber(textAt(w, 1));
            if (n >= 0) c.attends[size_t(n)] = true;
        } else if (key == "respectfactor") {
            if (factors < c.respectFactor.size()) c.respectFactor[factors] = floatAt(w, 1) * 0.01f;
            ++factors;
        } else if (key == "circuit") {
            c.circuits.push_back(route(w, true));
        } else if (key == "p2p") {
            c.p2p.push_back(route(w, false));
        } else if (key == "cruise") {
            c.cruises.push_back(route(w, false));
        } else if (key == "sprint") {
            c.sprints.push_back(route(w, false));
        } else if (key == "illegal") {
            c.illegal.push_back(route(w, false));
        } else if (key == "probmix") {
            c.probMix = floatAt(w, 1) * 0.01f;
        } else if (key == "probcircuit") {
            c.probCircuit = floatAt(w, 1) * 0.01f;
        } else if (key == "probp2p") {
            c.probP2P = floatAt(w, 1) * 0.01f;
        } else if (key == "probcruising") {
            c.probCruising = floatAt(w, 1) * 0.01f;
        } else if (key == "probsprint") {
            c.probSprint = floatAt(w, 1) * 0.01f;
        } else if (key == "probterritory") {
            c.probTerritory = floatAt(w, 1) * 0.01f;
        } else if (key == "probmake") {
            c.probMake = floatAt(w, 1) * 0.01f;
        } else if (key == "probmodel") {
            c.probModel = floatAt(w, 1) * 0.01f;
        } else if (key == "carpref") {
            c.carPref = textAt(w, 1);
        }
    });
    return crews;
}

std::array<CrewMateFile, kCrewMates> parseCrewMates(const std::string& text) {
    std::array<CrewMateFile, kCrewMates> mates{};
    CrewMateFile* mate = nullptr;
    forEachLine(text, [&](const std::string& key, const std::vector<std::string>& w) {
        if (key == "[begincrewmate]") {
            const int n = intAt(w, 1);
            mate = n >= 0 && n < kCrewMates ? &mates[size_t(n)] : nullptr;
            return;
        }
        if (key == "[endcrewmate]") {
            mate = nullptr;
            return;
        }
        if (key == "phonenumber") {
            for (CrewMateFile& m : mates) m.phoneNumber = intAt(w, 1);  // read without a block test
            return;
        }
        if (!mate) return;
        CrewMateFile& m = *mate;
        if (key == "name") {
            m.name = textAt(w, 1);
        } else if (key == "shortname") {
            m.shortName = textAt(w, 1);
        } else if (key == "jointhreshold") {
            m.joinThreshold = intAt(w, 1);
        } else if (key == "joincrewidx") {
            m.joinCrew = intAt(w, 1);
        } else if (key == "drivingability") {
            m.ability = floatAt(w, 1);
        } else if (key == "recover") {
            m.recover = floatAt(w, 1);
        } else if (key == "learnrate") {
            m.learnRate = floatAt(w, 1);
        } else if (key == "forgetrate") {
            m.forgetRate = floatAt(w, 1);
        }
    });
    return mates;
}

std::array<std::array<CrewChallengeFile, kCrewChallenges>, kCareerCrews> parseCrewChallenges(const std::string& text) {
    std::array<std::array<CrewChallengeFile, kCrewChallenges>, kCareerCrews> out{};
    int crew = -1;
    size_t count = 0;
    forEachLine(text, [&](const std::string& key, const std::vector<std::string>& w) {
        if (key == "[begincrew]") {
            const int n = intAt(w, 1);
            crew = n >= 0 && n < kCareerCrews ? n : -1;
            count = 0;
        } else if (key == "[endcrew]") {
            crew = -1;
        } else if (key == "challenge" && crew >= 0 && count < size_t(kCrewChallenges)) {
            CrewChallengeFile& c = out[size_t(crew)][count++];
            const std::string type = core::toLower(textAt(w, 1));
            using T = CrewChallengeFile::Type;
            c.type = type == "laptime"      ? T::LapTime
                     : type == "perfectlap" ? T::PerfectLap
                     : type == "speed"      ? T::Speed
                     : type == "cruise"     ? T::Cruise
                                            : T::Unknown;
            c.target = intAt(w, 2);
            c.car = textAt(w, 3);
            c.reward = intAt(w, 4);
            c.circuit = intAt(w, 5);
        }
    });
    return out;
}

} // namespace assets
