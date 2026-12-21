#include "assets/frontend/challenge_series.h"

#include "core/config_file.h"
#include "core/game_files.h"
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

ArcadeRace parseChallenge(const toml::table& table, const std::string& source, const std::string& type) {
    ArcadeRace race;
    race.time = "Afternoon";
    race.weather = "Dry";
    // No livery of its own but the colour: the vinyl and rims its mods draw
    // (vinyl 0 is the prototypes' PROTO), no neon (a colour of 1 1 x: none).
    race.decal = race.wheel = -1;
    for (float* none : {race.wheelColour, race.neonColour}) std::fill(none, none + 3, 1.0f / 255.0f);
    ArcadeRaceCar player;
    float target = 0;
    for (const auto& [key, value] : table) {
        const std::string k(key.str());
        if (k == "name") {
            race.name = core::configText(value);
        } else if (k == "route") {
            race.location = core::configText(value);
        } else if (k == "car") {
            player.car = core::configText(value);
        } else if (k == "mods") {
            player.modLevel = value.value_or(-1);
            if (player.modLevel < 0 || player.modLevel > 4) core::configError(value, source, "mods: expected 0 to 4");
        } else if (k == "time") {
            race.time = oneOf(value, source, k, {"Morning", "Afternoon", "Evening", "Night"});
        } else if (k == "weather") {
            race.weather = oneOf(value, source, k, {"Dry", "Wet"});
        } else if (k == "target") {
            target = positive(value, source, k);
        } else if (k == "colour") {
            const toml::array* rgb = value.as_array();
            if (!rgb || rgb->size() != 3) core::configError(value, source, "colour: expected [red, green, blue]");
            race.hasPaint = true;
            for (size_t i = 0; i < 3; ++i) {
                race.paint.base[i] = std::clamp((*rgb)[i].value_or(0.0f), 0.0f, 255.0f) / 255.0f;
                race.paint.metallic[i] = race.paint.pearlescent[i] = race.paint.base[i];
            }
            race.paint.metallicShine = race.paint.pearlescentShine = 0.5f;
        } else {
            core::configError(value, source, "unknown key " + k);
        }
    }
    if (race.location.empty() || player.car.empty() || target <= 0.0f) {
        core::configError(table, source, "a challenge needs a route, a car and a target");
    }
    race.cars.push_back(player);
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
    const toml::array* all = config["series"].as_array();
    if (!all) return;
    for (const toml::node& node : *all) {
        const toml::table* table = node.as_table();
        if (!table) core::configError(node, source, "series: expected [[series]] tables");
        ChallengeSeries series;
        const toml::array* challenges = nullptr;
        for (const auto& [key, value] : *table) {
            const std::string k(key.str());
            if (k == "id") {
                series.id = core::configText(value);
            } else if (k == "name") {
                series.name = core::configText(value);
            } else if (parsePicture(series.picture, k, value, source)) {
            } else if (k == "type") {
                series.type = oneOf(value, source, k, kTypes);
            } else if (k == "challenge") {
                challenges = value.as_array();
            } else {
                core::configError(value, source, "unknown key " + k);
            }
        }
        if (series.id.empty() || series.name.empty() || series.type.empty()) {
            core::configError(*table, source, "a series needs an id, a name and a type");
        }
        if (!challenges || challenges->size() != ChallengeList::kPerSeries) {
            core::configError(*table, source, "series " + series.id + ": expected five [[series.challenge]]");
        }
        std::vector<ArcadeRace> races;
        for (const toml::node& c : *challenges) {
            const toml::table* challenge = c.as_table();
            if (!challenge) core::configError(c, source, "expected [[series.challenge]] tables");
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

ChallengeList loadChallenges() {
    ChallengeList list;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("challenge-series.toml")) {
        ChallengeList with = list;
        try {
            addChallenges(with, layer.text, layer.source);
            list = std::move(with);
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return list;
}

} // namespace assets
