#include "game/race/race_track.h"

#include "assets/track/track_files.h"
#include "core/game_files.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>
#include <future>
#include <stdexcept>
#include <utility>
#include <vector>

namespace game {

namespace {

std::vector<std::string> trackArchives(const std::string& installDir) {
    return core::GameFiles(installDir).listArchives("tracks", ".tdf");
}

} // namespace

std::vector<std::string> trackRoutes(const std::string& installDir, const std::string& track) {
    std::vector<std::string> worlds;
    for (const std::string& archive : trackArchives(installDir)) {
        if (core::toLower(archive) != core::toLower(track)) continue;
        core::GameFiles files(installDir);
        files.mount("tracks/" + archive + ".dat");
        auto tdf = files.read(core::toLower(archive) + ".tdf");
        if (!tdf) break;
        for (const assets::TrackRoute& r : assets::parseTdf(*tdf, archive).routes) {
            worlds.push_back(r.world.substr(0, r.world.rfind('.')));
        }
        break;
    }
    return worlds;
}

std::optional<RouteLocation> findRoute(const std::string& installDir, const std::string& location) {
    const std::string world = core::toLower(location) + ".wld";
    for (const std::string& track : trackArchives(installDir)) {
        core::GameFiles files(installDir);
        files.mount("tracks/" + track + ".dat");
        auto tdf = files.read(core::toLower(track) + ".tdf");
        if (!tdf) continue;
        const assets::TrackDefinition def = assets::parseTdf(*tdf, track);
        for (size_t i = 0; i < def.routes.size(); ++i) {
            if (core::toLower(def.routes[i].world) == world) return RouteLocation{track, int(i), def.routes[i].world};
        }
    }
    return std::nullopt;
}

std::string routeFileName(const RouteLocation& location, const std::string& extension) {
    const std::string world = location.world.substr(0, location.world.rfind('.'));
    return core::toLower(location.track + "_" + world) + extension;
}

assets::District loadDistrict(const std::string& installDir, const std::string& track, size_t route,
                              assets::District::Reach* reach) {
    const std::vector<std::string> worlds = trackRoutes(installDir, track);
    if (route >= worlds.size()) throw std::runtime_error(track + ": no route " + std::to_string(route));
    core::GameFiles files(installDir);
    files.mount("tracks/" + track + ".dat");
    std::vector<assets::DistrictRoute> routes;
    const auto add = [&](const std::string& track, const std::vector<std::string>& worlds, size_t i) {
        const RouteLocation location{track, int(i), worlds[i]};
        auto spl = files.read(routeFileName(location, ".spl")), cld = files.read(routeFileName(location, ".cld"));
        if (!spl || !cld) throw std::runtime_error(track + ": files missing for " + worlds[i]);
        routes.push_back({assets::parseTrackCollision(*cld, worlds[i]),
                          assets::parseRouteSpline(std::string(spl->begin(), spl->end()))});
    };
    add(track, worlds, route);
    for (size_t i = 0; i < worlds.size(); ++i) {
        if (i != route && !assets::isReverseRoute(worlds[i])) add(track, worlds, i);
    }
    if (const std::string other = assets::joinedTrack(track); !other.empty()) {
        const std::vector<std::string> more = trackRoutes(installDir, other);
        if (!more.empty()) files.mount("tracks/" + other + ".dat");
        for (size_t i = 0; i < more.size(); ++i) {
            if (!assets::isReverseRoute(more[i])) add(other, more, i);
        }
    }
    assets::District district(routes);
    if (reach) *reach = district.reach(routes[0]);
    return district;
}

std::vector<CityDistrict> loadCityDistricts(const std::string& installDir, const assets::CityLayout& layout,
                                            const std::string& track, size_t route) {
    const assets::CityLayout::Place* start = layout.find(track);
    if (!start) return {};
    std::vector<std::pair<std::string, size_t>> tracks = {{track, route}};
    for (const assets::CityLayout::Place& place : layout.districts) {
        if (&place == start) continue;
        const std::vector<std::string> worlds = trackRoutes(installDir, place.track);
        size_t showOff = 0;
        while (showOff < worlds.size() && core::toLower(worlds[showOff]).find("cruise") == std::string::npos) ++showOff;
        tracks.emplace_back(place.track, showOff < worlds.size() ? showOff : 0);
    }
    // Each on its own thread: they share nothing but the files.
    std::vector<std::future<assets::District>> loading;
    for (const auto& [name, first] : tracks) {
        loading.push_back(std::async(std::launch::async, [&installDir, name = name, first = first] {
            return loadDistrict(installDir, name, first);
        }));
    }
    std::vector<CityDistrict> districts;
    for (size_t i = 0; i < tracks.size(); ++i)
        districts.push_back({tracks[i].first, tracks[i].second, loading[i].get()});
    return districts;
}

RaceTrack loadRaceTrack(const std::string& installDir, const std::string& location) {
    RaceTrack t;
    const auto found = findRoute(installDir, location);
    if (!found) throw std::runtime_error("no track has the route " + location);
    t.location = *found;
    core::GameFiles files(installDir);
    files.mount("tracks/" + t.location.track + ".dat");
    const std::string spl = routeFileName(t.location, ".spl"), cld = routeFileName(t.location, ".cld");
    auto splData = files.read(spl);
    if (!splData) throw std::runtime_error(t.location.track + ": no " + spl);
    t.route = assets::parseRouteSpline(std::string(splData->begin(), splData->end()));
    auto cldData = files.read(cld);
    if (!cldData) throw std::runtime_error(t.location.track + ": no " + cld);
    t.collision = assets::parseTrackCollision(*cldData, cld);
    return t;
}

} // namespace game
