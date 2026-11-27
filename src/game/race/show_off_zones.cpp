#include "game/race/show_off_zones.h"

#include "assets/track/track_files.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <cstdint>
#include <cstdlib>
#include <exception>

namespace game {

namespace {

struct Marker {
    const assets::DlhNode* node;
    core::Mat4 transform;
    int parent;  // the nearest marker above it, -1 none
};

// Every marker under `p`, in file order, each with the nearest marker above.
void collectMarkers(const assets::DlhFile& file, const assets::DlhPlacement& p, int parent, std::vector<Marker>& out) {
    const assets::DlhNode& node = file.nodes[p.node];
    if (node.type == assets::DlhNode::Marker) {
        out.push_back({&node, core::Mat4::fromArray(p.matrix.data()), parent});
        parent = int(out.size()) - 1;
    }
    for (const assets::DlhPlacement& child : p.children) collectMarkers(file, child, parent, out);
}

bool startsWith(const std::string& name, const std::string& prefix) {
    return core::toLower(name.substr(0, prefix.size())) == prefix;
}

// One file's zones.
void addZones(const std::vector<Marker>& markers, std::vector<RaceSession::ShowOffArea>& areas) {
    for (size_t k = 0; k < markers.size(); ++k) {
        const Marker& m = markers[k];
        if (!startsWith(m.node->name, "move")) continue;
        std::string move, message;
        int crowd = 0;
        core::forEachKeyValue(m.node->properties, [&](const std::string& key, const std::string& value) {
            const std::string lower = core::toLower(key);
            if (lower == "cruise_move") move = value;
            if (lower == "cruise_message") message = value;
            if (lower == "cruise_crowd") crowd = std::atoi(value.c_str());
        });
        RaceSession::ShowOffArea a;
        if (!MarkerShape::of(m.node->marker, m.transform, a.area)) continue;
        a.zone.move = ShowOff::zoneMove(move);
        a.zone.label = ShowOff::zoneLabel(ShowOff::zoneMove(message));
        a.zone.crowdCounts = crowd != 0;
        a.position = {m.transform.m[3], m.transform.m[7], m.transform.m[11]};
        for (const Marker& child : markers) {
            if (child.parent == int(k) && startsWith(child.node->name, "group_crowd")) ++a.crowds;
        }
        areas.push_back(a);
    }
}

} // namespace

std::vector<RaceSession::ShowOffArea> loadShowOffAreas(const std::string& installDir, const RouteLocation& location,
                                                       bool wet, bool night) {
    std::vector<RaceSession::ShowOffArea> areas;
    core::GameFiles files(installDir);
    files.mount("tracks/" + location.track + ".dat");
    const std::string lower = core::toLower(location.track);
    auto tdf = files.read(lower + ".tdf");
    if (!tdf) return areas;
    const assets::TrackDefinition def = assets::parseTdf(*tdf, lower + ".tdf");
    if (location.route < 0 || size_t(location.route) >= def.routes.size()) return areas;
    // The weather/time state as the track encodes it (docs/formats/track.md):
    // a file loads unless its conditions name the state.
    const uint32_t state = wet ? (night ? 8u : 2u) : (night ? 4u : 1u);
    for (const assets::TrackFileEntry& e : def.routes[size_t(location.route)].files) {
        const std::string name = core::toLower(e.name);
        if (name.size() < 4 || name.substr(name.size() - 4) != ".dlh" || (e.conditions & state) != 0) continue;
        const std::string fileName = location.track + "_" + e.name;
        auto data = files.readLoose("tracks/" + location.track + "/" + fileName);
        if (!data) continue;
        try {
            const assets::DlhFile file = assets::parseDlh(*data, fileName);
            std::vector<Marker> markers;
            for (const assets::DlhPlacement& root : file.roots) {
                // (Root splines other than the racing line carry moving
                // objects, never zones.)
                const assets::DlhNode& node = file.nodes[root.node];
                if (node.type == assets::DlhNode::Spline && !startsWith(node.name, "centre_spline")) continue;
                collectMarkers(file, root, -1, markers);
            }
            addZones(markers, areas);
        } catch (const std::exception& ex) {
            core::logInfo(std::string("skipped: ") + ex.what());
        }
    }
    return areas;
}

} // namespace game
