#include "game/race/championship.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/custom/custom_race.h"

#include <algorithm>
#include <numeric>
#include <random>
#include <utility>

namespace game {

void addChampionshipSettings(ChampionshipSettings& to, const std::string& text, const std::string& source) {
    const auto flag = [&](const toml::node& value, const std::string& key) {
        const auto on = value.value_exact<bool>();
        if (!on) core::configError(value, source, key + ": expected true or false");
        return *on;
    };
    const auto number = [&](const toml::node& value, const std::string& key, int64_t least, int64_t most) {
        const auto n = value.value_exact<int64_t>();
        if (!n || *n < least || *n > most)
            core::configError(value, source,
                              key + ": expected " + std::to_string(least) + " to " + std::to_string(most));
        return int(*n);
    };
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key(name.str());
        if (key == "custom_race") {
            to.customRace = flag(value, key);
        } else if (key == "hosting") {
            to.hosting = flag(value, key);
        } else if (key == "career") {
            to.career = number(value, key, 0, 100);
        } else if (key == "races") {
            const toml::array* list = value.as_array();
            if (!list || list->empty()) core::configError(value, source, "races: expected a list of numbers");
            std::vector<int> races;
            for (const toml::node& n : *list) races.push_back(number(n, key, 2, 6));
            to.races = races;
        } else if (key == "prize") {
            const auto prize = value.value<double>();
            if (!prize || *prize < 0.0 || *prize > 10.0) core::configError(value, source, "prize: expected 0 to 10");
            to.prize = float(*prize);
        } else if (key == "points") {
            const toml::array* list = value.as_array();
            if (!list || list->empty()) core::configError(value, source, "points: expected a list of numbers");
            std::vector<int> points;
            for (const toml::node& p : *list) {
                points.push_back(number(p, key, 0, 1000));
                if (points.size() > 1 && points.back() > points[points.size() - 2])
                    core::configError(p, source, "points: a lower place cannot get more");
            }
            to.points = points;
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
}

ChampionshipSettings readChampionshipSettings() {
    ChampionshipSettings settings;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("championship.toml")) {
        ChampionshipSettings with = settings;
        try {
            addChampionshipSettings(with, layer.text, layer.source);
            settings = with;
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return settings;
}

std::vector<std::string> championshipRoutes(const std::string& first, std::vector<std::string> pool, int races,
                                            uint32_t seed) {
    // (Drawn by hand: std::shuffle's order differs from one library to another.)
    std::minstd_rand random(seed % 2147483646u + 1u);
    pool.erase(std::remove(pool.begin(), pool.end(), first), pool.end());
    for (size_t i = pool.size(); i > 1; --i) std::swap(pool[i - 1], pool[random() % i]);
    if (!first.empty()) pool.insert(pool.begin(), first);
    // A road the other way round only after every other road.
    const auto road = [](const std::string& world) {
        const std::string name = core::toLower(world);
        const size_t rev = name.find("_rev");
        return rev == std::string::npos ? name : name.substr(0, rev) + name.substr(rev + 4);
    };
    std::vector<std::string> roads;
    std::stable_partition(pool.begin(), pool.end(), [&](const std::string& world) {
        if (std::find(roads.begin(), roads.end(), road(world)) != roads.end()) return false;
        roads.push_back(road(world));
        return true;
    });
    std::vector<std::string> out;
    for (int i = 0; i < races && !pool.empty(); ++i) out.push_back(pool[size_t(i) % pool.size()]);
    return out;
}

Championship::Championship(std::vector<std::string> routes, std::vector<int> laps, std::vector<int> pointsByPlace)
    : routes_(std::move(routes)), laps_(std::move(laps)), pointsByPlace_(std::move(pointsByPlace)) {}

void Championship::set(RaceSpec& spec) const {
    if (over()) return;
    spec.location = routes_[size_t(race_)];
    const bool pointToPoint = routeKind(spec.location) == RouteKind::PointToPoint;
    spec.type = pointToPoint ? "P2P" : "Circuit";
    spec.laps = pointToPoint || laps_.empty() ? 1 : laps_[std::min(size_t(race_), laps_.size() - 1)];
}

void Championship::add(const std::vector<int>& places) {
    if (over()) return;
    points_.resize(std::max(points_.size(), places.size()), 0);
    for (size_t i = 0; i < places.size(); ++i) {
        const int place = places[i];
        if (place >= 1 && size_t(place) <= pointsByPlace_.size()) points_[i] += pointsByPlace_[size_t(place - 1)];
    }
    lastPlaces_ = places;
    lastPlaces_.resize(points_.size(), int(points_.size()));
    ++race_;
}

std::vector<int> Championship::standings() const {
    std::vector<int> order(points_.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        if (points_[size_t(a)] != points_[size_t(b)]) return points_[size_t(a)] > points_[size_t(b)];
        return lastPlaces_[size_t(a)] < lastPlaces_[size_t(b)];
    });
    return order;
}

} // namespace game
