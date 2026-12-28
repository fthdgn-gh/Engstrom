#include "game/custom/custom_race.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>

namespace game {

namespace {

constexpr int kSoloLaps = 99999;

bool contains(const std::string& text, const char* word) {
    return core::toLower(text).find(word) != std::string::npos;
}

} // namespace

RouteKind routeKind(const std::string& world) {
    if (contains(world, "cruise")) return RouteKind::Cruise;
    if (contains(world, "sprint")) return RouteKind::Sprint;
    if (contains(world, "_p2p")) return RouteKind::PointToPoint;
    return RouteKind::Circuit;
}

bool routeReversed(const std::string& world) {
    return contains(world, "_rev");
}

CustomPage nextCustomPage(CustomType type, CustomPage page, bool pointToPoint, int players) {
    using P = CustomPage;
    if (players > 1) {  // split screen: a race, no opponents page
        const CustomPage next = nextCustomPage(CustomType::Race, page, pointToPoint);
        return next == P::Cars ? P::Go : next;
    }
    switch (type) {
        case CustomType::Elimination:  // (no laps to choose)
            pointToPoint = true;
            [[fallthrough]];
        case CustomType::Race:
            switch (page) {
                case P::District:
                    return P::Route;
                case P::Route:
                    return pointToPoint ? P::TimeOfDay : P::Laps;
                case P::Laps:
                    return P::TimeOfDay;
                case P::TimeOfDay:
                    return P::Weather;
                case P::Weather:
                    return P::Cars;
                default:
                    return P::Go;
            }
        case CustomType::Championship:  // (its routes are drawn)
            if (page == P::District) return P::Races;
            if (page == P::Races) return P::Laps;
            return nextCustomPage(CustomType::Race, page, false);
        case CustomType::Sprint:
            switch (page) {
                case P::District:
                    return P::TimeOfDay;
                case P::TimeOfDay:
                    return P::Weather;
                case P::Weather:
                    return P::Cars;
                default:
                    return P::Go;
            }
        case CustomType::FreeRoam:
            switch (page) {
                case P::District:
                    return P::TimeOfDay;
                case P::TimeOfDay:
                    return P::Weather;
                default:
                    return P::Go;
            }
        case CustomType::Solo:
            switch (page) {
                case P::District:
                    return P::Route;
                case P::Route:
                    return P::TimeOfDay;
                case P::TimeOfDay:
                    return P::Weather;
                default:
                    return P::Go;
            }
        case CustomType::ShowOff:
            break;
    }
    return P::Go;
}

std::optional<CustomPage> previousCustomPage(CustomType type, CustomPage page) {
    using P = CustomPage;
    switch (type) {
        case CustomType::Championship:
            if (page == P::Laps) return P::Races;
            if (page == P::Races) return P::District;
            return previousCustomPage(CustomType::Race, page);
        case CustomType::Elimination:
            if (page == P::TimeOfDay) return P::Route;
            [[fallthrough]];
        case CustomType::Race:
            switch (page) {
                case P::Route:
                    return P::District;
                case P::Laps:
                    return P::Route;
                case P::TimeOfDay:
                    return P::Laps;  // after a point-to-point route too
                case P::Weather:
                    return P::TimeOfDay;
                case P::Cars:
                    return P::Weather;
                default:
                    return std::nullopt;
            }
        case CustomType::Sprint:
            switch (page) {
                case P::TimeOfDay:
                    return P::District;
                case P::Weather:
                    return P::TimeOfDay;
                case P::Cars:
                    return P::Weather;
                default:
                    return std::nullopt;
            }
        case CustomType::FreeRoam:
            switch (page) {
                case P::TimeOfDay:
                    return P::District;
                case P::Weather:
                    return P::TimeOfDay;
                default:
                    return std::nullopt;
            }
        case CustomType::Solo:
            switch (page) {
                case P::Route:
                    return P::District;
                case P::TimeOfDay:
                    return P::Route;
                case P::Weather:
                    return P::TimeOfDay;
                default:
                    return std::nullopt;
            }
        case CustomType::ShowOff:
            break;
    }
    return std::nullopt;
}

int maxCustomOpponents(CustomType type, int timeOfDay, bool wet) {
    const int cars = (type == CustomType::Sprint || timeOfDay == 4 || wet) ? 4 : 6;
    return cars - 1;  // less the player
}

void resetCustomSetup(CustomChoices& c) {
    if (c.type == CustomType::Race) c.laps = 3;
    if (c.type == CustomType::Championship) c.laps = 2;
    c.opponents = c.type == CustomType::Race || c.type == CustomType::Elimination || c.type == CustomType::Championship
                      ? 5
                  : c.type == CustomType::Sprint ? 3
                                                 : 0;
}

FreeRoamSettings readFreeRoamSettings() {
    FreeRoamSettings s;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("free-roam.toml")) {
        try {
            const toml::table config = core::parseConfig(layer.text, layer.source);
            s.offered = config["offered"].value_or(s.offered);
            s.nitrousWait = config["nitrous_wait"].value_or(s.nitrousWait);
            s.nitrousFill = config["nitrous_fill"].value_or(s.nitrousFill);
        } catch (const std::exception& e) {
            core::logWarning(std::string("free roam: ") + e.what());
        }
    }
    return s;
}

bool districtOffers(const std::vector<std::string>& worlds, CustomType type, const ArcadeUnlocks& unlocks) {
    // Free roam starts on the Show Off route; every district is open.
    if (type == CustomType::FreeRoam) return firstRouteOf(worlds, RouteKind::Cruise).has_value();
    for (const std::string& w : worlds) {
        if (!unlocks.routeUnlocked(w)) continue;
        const RouteKind k = routeKind(w);
        if (type == CustomType::Sprint    ? k == RouteKind::Sprint
            : type == CustomType::ShowOff ? k == RouteKind::Cruise
                                          : k == RouteKind::Circuit || k == RouteKind::PointToPoint)
            return true;
    }
    return false;
}

std::vector<std::string> customRoutes(const std::vector<std::string>& worlds, CustomType type,
                                      const ArcadeUnlocks& unlocks) {
    std::vector<std::string> out;
    for (const std::string& w : worlds) {
        const RouteKind k = routeKind(w);
        if (k == RouteKind::Cruise || k == RouteKind::Sprint || !unlocks.routeUnlocked(w)) continue;
        if (type == CustomType::Solo && k == RouteKind::PointToPoint) continue;
        out.push_back(w);
    }
    return out;
}

std::optional<std::string> firstRouteOf(const std::vector<std::string>& worlds, RouteKind kind) {
    for (const std::string& w : worlds) {
        if (routeKind(w) == kind) return w;
    }
    return std::nullopt;
}

RaceSpec buildCustomRace(const CustomChoices& c, const std::vector<std::string>& groupCars, int paints,
                         const CustomBhp& bhp, std::minstd_rand& random) {
    RaceSpec race;
    race.number = 0;
    race.custom = true;
    race.seed = uint32_t(random());
    race.type = c.players > 1                   ? "Circuit"  // split screen: always a race
                : c.type == CustomType::Sprint  ? "Sprint"
                : c.type == CustomType::ShowOff ? "ShowOff"
                : c.type == CustomType::Solo || c.type == CustomType::FreeRoam ? "Solo"
                                                                               : "Circuit";
    race.location = c.route;
    // SOLO: 99999 laps, a run that never ends.
    race.laps = c.type == CustomType::Race || c.type == CustomType::Championship ? c.laps
                : race.type == "Solo"                                            ? kSoloLaps
                                                                                 : 1;
    if (c.players == 1 && c.type == CustomType::Elimination) {
        race.elimination = true;
        race.laps = std::max(1, c.opponents);  // a car a lap until one is left
    }
    race.freeRoam = c.players == 1 && c.type == CustomType::FreeRoam;
    static const char* const kTimes[] = {"Morning", "Afternoon", "Evening", "Night"};
    const bool showOff = c.type == CustomType::ShowOff;  // always morning and dry
    race.time = kTimes[(!showOff && c.timeOfDay >= 1 && c.timeOfDay <= 4 ? c.timeOfDay : 1) - 1];
    race.weather = c.wet && !showOff ? "Wet" : "Dry";
    race.decal = race.wheel = -1;  // the cars' own (no arcade livery)

    RaceSpecCar player;
    player.driver = 0;
    player.car = c.car;
    player.modLevel = c.modLevel;
    player.paint = c.paint;
    player.hasColour = c.paint < 0 && c.hasColour;
    player.colour = c.colour;
    player.dialColour = c.dialColour;
    race.cars.push_back(player);
    if (c.players > 1) {
        // Split screen: player 2's car beside, no opponents.
        RaceSpecCar second;
        second.driver = 0;
        second.car = c.second.car;
        second.modLevel = c.second.modLevel;
        second.paint = c.second.paint;
        second.hasColour = c.second.paint < 0 && c.second.hasColour;
        second.colour = c.second.colour;
        second.dialColour = c.second.dialColour;
        race.cars.push_back(second);
        return race;
    }
    if (groupCars.empty()) return race;

    const int playerBhp = bhp(c.car, c.modLevel, -1);
    int redraws = 20;
    const int opponents = c.type == CustomType::Race || c.type == CustomType::Sprint ||
                                  c.type == CustomType::Elimination || c.type == CustomType::Championship
                              ? c.opponents
                              : 0;
    for (int i = 0; i < opponents; ++i) {
        RaceSpecCar o;
        o.driver = i + 1;
        for (;;) {
            o.car = groupCars[size_t(random() % groupCars.size())];
            o.modLevel = 0;
            o.partsLevel = -1;
            if (c.modLevel >= 4) {
                o.modLevel = 4;
            } else if (c.modLevel > 0) {
                o.partsLevel = int(random() % 3);
            }
            o.paint = paints > 0 ? int(random() % unsigned(paints)) : -1;
            if (redraws > 0 && bhp(o.car, o.modLevel, o.partsLevel) > playerBhp + 1) {
                --redraws;
                continue;
            }
            break;
        }
        race.cars.push_back(o);
    }
    return race;
}

} // namespace game
