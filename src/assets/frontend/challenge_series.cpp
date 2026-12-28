#include "assets/frontend/challenge_series.h"

#include "core/config_file.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace assets {

namespace {

constexpr std::initializer_list<const char*> kTypes = {"TimedLap", "PerfectLap", "Speed", "SpeedSprint", "ShowOff"};

std::string oneOf(const toml::node& node, const std::string& source, const std::string& key,
                  std::initializer_list<const char*> values) {
    const std::string value = core::configText(node);
    std::string all;
    for (const char* v : values) {
        if (core::toLower(value) == core::toLower(v)) return v;
        all += (all.empty() ? "" : ", ") + std::string(v);
    }
    core::configError(node, source, key + ": expected one of " + all);
}

float positive(const toml::node& node, const std::string& source, const std::string& key) {
    const float value = node.value_or(0.0f);
    if (!(value > 0.0f)) core::configError(node, source, key + ": expected a number above 0");
    return value;
}

ChallengePicture::Pose parsePose(const toml::node& node, const std::string& source) {
    const toml::table* table = node.as_table();
    if (!table) core::configError(node, source, "pose: expected { yaw = ..., height = ..., ... }");
    ChallengePicture::Pose pose;
    const std::pair<const char*, float*> numbers[] = {
        {"yaw", &pose.yaw},   {"height", &pose.height}, {"distance", &pose.distance}, {"up", &pose.up},
        {"side", &pose.side}, {"tilt", &pose.tilt},     {"steer", &pose.steer},       {"zoom", &pose.zoom}};
    for (const auto& [key, value] : *table) {
        const std::string k(key.str());
        if (k == "lights") {
            pose.lights = value.value_or(false);
            continue;
        }
        const auto* known = std::find_if(std::begin(numbers), std::end(numbers), [&](auto& n) { return k == n.first; });
        if (known == std::end(numbers) || !value.is_number()) core::configError(value, source, "pose: not known: " + k);
        *known->second = value.value_or(0.0f);
    }
    if (pose.distance <= 0.0f || pose.zoom <= 0.0f) core::configError(node, source, "pose: distance and zoom above 0");
    return pose;
}

// One of a picture's keys, read into `picture`; false: not one.
bool parsePicture(ChallengePicture& picture, const std::string& key, const toml::node& value,
                  const std::string& source) {
    if (key == "art") {
        picture.art = core::configText(value);
    } else if (key == "title") {
        picture.title = core::configText(value);
    } else if (key == "pose") {
        picture.pose = parsePose(value, source);
        picture.hasPose = true;
    } else {
        return false;
    }
    return true;
}

// [red, green, blue], 0-255 each, as 0-1.
void parseColour(const toml::node& node, const std::string& source, const std::string& key, float (&out)[3]) {
    const toml::array* rgb = node.as_array();
    if (!rgb || rgb->size() != 3) core::configError(node, source, key + ": expected [red, green, blue]");
    for (size_t i = 0; i < 3; ++i) out[i] = std::clamp((*rgb)[i].value_or(0.0f), 0.0f, 255.0f) / 255.0f;
}

int wholeNumber(const toml::node& node, const std::string& source, const std::string& key, int from, int to) {
    const int value = node.value_or(from - 1);
    if (value < from || value > to) {
        core::configError(node, source, key + ": expected " + std::to_string(from) + " to " + std::to_string(to));
    }
    return value;
}

// An arcade race's opponents: { crew = 1, member = 1, car = "fto", mods = 2 } each.
void parseRivals(ArcadeRace& race, const toml::node& node, const std::string& source) {
    constexpr size_t kMost = 5;  // six on the grid
    const toml::array* all = node.as_array();
    if (!all || all->size() > kMost) core::configError(node, source, "rivals: expected up to five of them");
    for (const toml::node& one : *all) {
        const toml::table* table = one.as_table();
        if (!table) core::configError(one, source, "rivals: expected { crew = 1, car = \"...\", mods = 1 }");
        ArcadeRaceCar rival;
        for (const auto& [key, value] : *table) {
            const std::string k(key.str());
            if (k == "crew") {
                rival.driver = wholeNumber(value, source, k, 1, 8);
            } else if (k == "car") {
                rival.car = core::configText(value);
            } else if (k == "mods") {
                rival.modLevel = wholeNumber(value, source, k, 0, 4);
            } else if (k == "member") {
                rival.member = wholeNumber(value, source, k, 1, 4) - 1;
            } else {
                core::configError(value, source, "rivals: unknown key " + k);
            }
        }
        if (rival.driver == 0 || rival.car.empty()) core::configError(one, source, "a rival needs a crew and a car");
        race.cars.push_back(rival);
    }
}

// One of the keys only an arcade race has, read into `race`; false: not one.
bool parseArcadeKey(ArcadeRace& race, const std::string& key, const toml::node& value, const std::string& source) {
    if (key == "laps") {
        race.laps = wholeNumber(value, source, key, 1, 20);
    } else if (key == "rivals") {
        parseRivals(race, value, source);
    } else if (key == "skill") {
        race.aiLevel = float(wholeNumber(value, source, key, -100, 100));
    } else if (key == "extreme_nitrous") {
        race.extremeNitro = value.value_or(false);
    } else if (key == "crew_colours") {
        race.crewLooks = value.value_or(false);
    } else if (key == "elimination") {
        // "lap", or the seconds between two cars going out.
        race.elimination = true;
        if (!value.is_string()) {
            race.eliminationSeconds = float(wholeNumber(value, source, key, 5, 300));
        } else {
            oneOf(value, source, key, {"lap"});
        }
    } else if (key == "neon") {
        parseColour(value, source, key, race.neonColour);
    } else {
        return false;
    }
    return true;
}

// `seriesType`: every challenge's of its series; kArcade: the race's own `type`.
ArcadeRace parseChallenge(const toml::table& table, const std::string& source, const std::string& seriesType) {
    const bool arcade = seriesType == ChallengeList::kArcade;
    std::string type = arcade ? std::string() : seriesType;
    ArcadeRace race;
    race.time = "Afternoon";
    race.weather = "Dry";
    // No livery of its own but the colour: the vinyl and rims its mods draw
    // (vinyl 0 is the prototypes' PROTO), no neon (a colour of 1 1 x: none).
    race.decal = race.wheel = -1;
    for (float* none : {race.wheelColour, race.neonColour}) std::fill(none, none + 3, 1.0f / 255.0f);
    race.cars.emplace_back();  // the player's
    float target = 0;
    for (const auto& [key, value] : table) {
        const std::string k(key.str());
        if (k == "name") {
            race.name = core::configText(value);
        } else if (k == "route") {
            race.location = core::configText(value);
        } else if (k == "car") {
            race.cars.front().car = core::configText(value);
        } else if (k == "mods") {
            race.cars.front().modLevel = wholeNumber(value, source, k, 0, 4);
        } else if (k == "time") {
            race.time = oneOf(value, source, k, {"Morning", "Afternoon", "Evening", "Night"});
        } else if (k == "weather") {
            race.weather = oneOf(value, source, k, {"Dry", "Wet"});
        } else if (k == "target") {
            target = positive(value, source, k);
        } else if (k == "colour") {
            parseColour(value, source, k, race.paint.base);
            race.hasPaint = true;
            for (size_t i = 0; i < 3; ++i) race.paint.metallic[i] = race.paint.pearlescent[i] = race.paint.base[i];
            race.paint.metallicShine = race.paint.pearlescentShine = 0.5f;
        } else if (arcade && k == "type") {
            type = oneOf(value, source, k,
                         {"Circuit", "P2P", "Sprint", "TimedLap", "PerfectLap", "Speed", "SpeedSprint", "ShowOff"});
        } else if (!arcade || !parseArcadeKey(race, k, value, source)) {
            core::configError(value, source, "unknown key " + k);
        }
    }
    if (race.location.empty() || race.cars.front().car.empty()) {
        core::configError(table, source, "a race needs a route and a car");
    }
    if (type.empty()) core::configError(table, source, "a race of an arcade series needs a type");
    // A race is won against opponents, a challenge alone against its target.
    const bool raced = type == "Circuit" || type == "P2P" || type == "Sprint";
    if (raced != (target <= 0.0f))
        core::configError(table, source, type + (raced ? ": no target" : ": needs a target"));
    if (raced != (race.cars.size() > 1)) {
        core::configError(table, source, type + (raced ? ": needs rivals" : ": is driven alone, no rivals"));
    }
    if (race.elimination) {
        if (type != "Circuit" && type != "P2P") core::configError(table, source, type + ": no elimination");
        if (type == "P2P" && race.eliminationSeconds <= 0.0f)
            core::configError(table, source, "a P2P has no laps: elimination needs seconds");
        // A car a lap until one is left.
        if (race.eliminationSeconds <= 0.0f) race.laps = int(race.cars.size()) - 1;
    }
    // A speed sprint is a Sprint with a speed to cross the line at.
    race.type = type == "SpeedSprint" ? "Sprint" : type;
    (type == "SpeedSprint" ? race.finishSpeed : race.challenge) = target;
    return race;
}

} // namespace

std::string ChallengeList::id(size_t race) const {
    const size_t s = race / kPerSeries;
    return s < series.size() ? series[s].id + "/" + std::to_string(race % kPerSeries + 1) : std::string();
}

std::vector<std::string> ChallengeList::types() const {
    std::vector<std::string> out;
    for (const ChallengeSeries& s : series) {
        if (std::find(out.begin(), out.end(), s.type) == out.end()) out.push_back(s.type);
    }
    return out;
}

std::vector<int> ChallengeList::chains() const {
    const std::vector<std::string> kinds = types();
    std::vector<int> out;
    if (allOpen) {
        for (size_t s = 0; s < series.size(); ++s) out.push_back(int(s));
        return out;
    }
    for (const ChallengeSeries& s : series) {
        out.push_back(int(std::find(kinds.begin(), kinds.end(), s.type) - kinds.begin()));
    }
    return out;
}

int challengeNumber(const std::string& id) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const char c : id) hash = (hash ^ uint8_t(c)) * 16777619u;
    return 1000 + int(hash % 1000000u);
}

namespace {

// The file's series into `list`: challenge-series.toml's, or (`arcade`)
// arcade-series.toml's, whose fives are [[series.race]] and of any type.
void addSeries(ChallengeList& list, const toml::table& config, const std::string& source, bool arcade) {
    const std::string item = arcade ? "race" : "challenge";
    const toml::array* all = config["series"].as_array();
    if (!all) return;
    for (const toml::node& node : *all) {
        const toml::table* table = node.as_table();
        if (!table) core::configError(node, source, "series: expected [[series]] tables");
        ChallengeSeries series;
        if (arcade) series.type = ChallengeList::kArcade;
        const toml::array* challenges = nullptr;
        for (const auto& [key, value] : *table) {
            const std::string k(key.str());
            if (k == "id") {
                series.id = core::configText(value);
            } else if (k == "name") {
                series.name = core::configText(value);
            } else if (parsePicture(series.picture, k, value, source)) {
            } else if (k == "type" && !arcade) {
                series.type = oneOf(value, source, k, kTypes);
            } else if (k == "opens" && arcade) {
                const std::string when = oneOf(value, source, k, {"in-turn", "bonus", "final"});
                series.opens = when == "bonus"   ? ChallengeSeries::Opens::Bonus
                               : when == "final" ? ChallengeSeries::Opens::Final
                                                 : ChallengeSeries::Opens::InTurn;
            } else if (k == item) {
                challenges = value.as_array();
            } else {
                core::configError(value, source, "unknown key " + k);
            }
        }
        if (series.id.empty() || series.name.empty() || series.type.empty()) {
            core::configError(*table, source,
                              "a series needs an id, a name" + std::string(arcade ? "" : " and a type"));
        }
        if (!challenges || challenges->size() != ChallengeList::kPerSeries) {
            core::configError(*table, source, "series " + series.id + ": expected five [[series." + item + "]]");
        }
        std::vector<ArcadeRace> races;
        for (const toml::node& c : *challenges) {
            const toml::table* challenge = c.as_table();
            if (!challenge) core::configError(c, source, "expected [[series." + item + "]] tables");
            races.push_back(parseChallenge(*challenge, source, series.type));
            races.back().number = challengeNumber(series.id + "/" + std::to_string(races.size()));
        }
        const auto known = std::find_if(list.series.begin(), list.series.end(),
                                        [&](const ChallengeSeries& s) { return s.id == series.id; });
        if (known == list.series.end()) {
            list.series.push_back(series);
            list.races.races.insert(list.races.races.end(), races.begin(), races.end());
        } else {
            *known = series;
            std::copy(races.begin(), races.end(),
                      list.races.races.begin() +
                          std::ptrdiff_t(size_t(known - list.series.begin()) * ChallengeList::kPerSeries));
        }
    }
}

ChallengeList load(const char* file, void (*add)(ChallengeList&, const std::string&, const std::string&)) {
    ChallengeList list;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers(file)) {
        ChallengeList with = list;
        try {
            add(with, layer.text, layer.source);
            list = std::move(with);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return list;
}

} // namespace

void addChallenges(ChallengeList& list, const std::string& text, const std::string& source) {
    const toml::table config = core::parseConfig(text, source);
    if (const toml::array* kinds = config["kind"].as_array()) {
        for (const toml::node& node : *kinds) {
            const toml::table* table = node.as_table();
            if (!table) core::configError(node, source, "kind: expected [[kind]] tables");
            ChallengeKind kind;
            for (const auto& [key, value] : *table) {
                const std::string k(key.str());
                if (k == "type") {
                    kind.type = oneOf(value, source, k, kTypes);
                } else if (k == "series") {
                    kind.series = core::configText(value);
                } else if (!parsePicture(kind.picture, k, value, source)) {
                    core::configError(value, source, "unknown key " + k);
                }
            }
            if (kind.type.empty()) core::configError(*table, source, "a kind needs a type");
            const auto known = std::find_if(list.kinds.begin(), list.kinds.end(),
                                            [&](const ChallengeKind& other) { return other.type == kind.type; });
            if (known == list.kinds.end()) {
                list.kinds.push_back(kind);
            } else {
                *known = kind;
            }
        }
    }
    addSeries(list, config, source, false);
}

void addArcadeSeries(ChallengeList& list, const std::string& text, const std::string& source) {
    const toml::table config = core::parseConfig(text, source);
    for (const auto& [key, value] : config) {
        const std::string k(key.str());
        if (k == "menu") {
            list.menu = core::configText(value);
        } else if (k == "all_open") {
            list.allOpen = value.value_or(false);
        } else if (k == "ladder") {
            list.ladder = value.value_or(false);
        } else if (k != "series") {
            core::configError(value, source, "unknown key " + k);
        }
    }
    addSeries(list, config, source, true);
    if (list.menu.empty() && !list.series.empty()) core::configError(config, source, "menu: the row's name is missing");
}

ChallengeList loadChallenges() {
    return load("challenge-series.toml", addChallenges);
}

std::vector<ChallengeList> loadArcadeSeries() {
    std::vector<ChallengeList> lists;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("arcade-series.toml")) {
        try {
            addArcadeList(lists, layer);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return lists;
}

void addArcadeList(std::vector<ChallengeList>& lists, const core::GameFiles::ConfigText& layer) {
    const std::string mod = layer.source.substr(0, layer.source.find(':'));
    const std::string menu = core::parseConfig(layer.text, layer.source)["menu"].value_or(std::string());
    const auto known = std::find_if(lists.begin(), lists.end(), [&](const ChallengeList& l) {
        return menu.empty() ? l.mod == mod : l.menu == menu;
    });
    ChallengeList list = known == lists.end() ? ChallengeList() : *known;
    addArcadeSeries(list, layer.text, layer.source);
    list.mod = mod;
    if (list.series.empty()) return;
    if (known == lists.end()) {
        lists.push_back(std::move(list));
    } else {
        *known = std::move(list);
    }
}

} // namespace assets
