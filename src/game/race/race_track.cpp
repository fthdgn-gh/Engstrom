#include "game/race/race_track.h"

#include "assets/track/track_files.h"
#include "core/game_files.h"
#include "core/storage.h"
#include "core/text.h"

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace game {

namespace {

std::vector<std::string> trackArchives(const std::string& installDir) {
    std::vector<std::string> tracks;
    const auto folder = core::GameFiles(installDir).findLoose("tracks");
    if (!folder) return tracks;
    for (const std::string& name : core::storage::list(*folder)) {
        if (name.size() > 4 && core::toLower(name.substr(name.size() - 4)) == ".dat")
            tracks.push_back(name.substr(0, name.size() - 4));
    }
    std::sort(tracks.begin(), tracks.end());
    return tracks;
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
