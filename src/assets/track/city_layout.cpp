#include "assets/track/city_layout.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace assets {

namespace {

template <size_t N>
std::array<float, N> point(const toml::node_view<const toml::node>& v) {
    std::array<float, N> p{};
    for (size_t i = 0; i < N; ++i) {
        const auto n = v[i].value<float>();
        if (!n) throw std::runtime_error("a place needs " + std::to_string(N) + " numbers");
        p[i] = *n;
    }
    return p;
}

bool namesPart(const std::vector<std::string>& parts, const std::string& layer) {
    const std::string name = core::toLower(layer);
    return std::any_of(parts.begin(), parts.end(),
                       [&](const std::string& part) { return name.find(part) != std::string::npos; });
}

std::vector<std::string> lowerList(const toml::node* node) {
    std::vector<std::string> list = node ? core::configList(*node) : std::vector<std::string>{};
    for (std::string& s : list) s = core::toLower(s);
    return list;
}

CityLayout parse(const toml::table& config) {
    CityLayout city;
    if (const toml::array* list = config["district"].as_array()) {
        for (const toml::node& n : *list) {
            const toml::node_view<const toml::node> d(n);
            const std::array<float, 3> at = point<3>(d["at"]);
            const float turn = d["turn"].value_or(0.0f) * 3.14159265f / 180.0f;
            // (core::Mat4::rotationY turns the other way.)
            city.districts.push_back({d["track"].value_or(std::string()),
                                      core::Mat4::translation({at[0], at[1], at[2]}) * core::Mat4::rotationY(-turn)});
        }
    }
    if (const toml::array* list = config["street"].as_array()) {
        for (const toml::node& n : *list) {
            const toml::node_view<const toml::node> s(n);
            CityLayout::Street street;
            street.to = s["to"].value_or(std::string());
            if (const toml::array* points = s["points"].as_array()) {
                for (const toml::node& p : *points)
                    street.points.push_back(point<2>(toml::node_view<const toml::node>(p)));
            }
            city.streets.push_back(std::move(street));
        }
    }
    if (const toml::array* list = config["way"].as_array()) {
        for (const toml::node& n : *list) {
            const toml::node_view<const toml::node> w(n);
            city.ways.push_back({point<2>(w["from"]), point<2>(w["to"])});
        }
    }
    city.backdrops = lowerList(config["backdrops"]["layers"].node());
    city.ground = lowerList(config["ground"]["layers"].node());
    city.beyond = config["backdrops"]["beyond"].value_or(city.beyond);
    return city;
}

} // namespace

const CityLayout::Place* CityLayout::find(const std::string& track) const {
    for (const std::string& name : {track, joinedTrack(track)}) {
        for (const Place& d : districts) {
            if (!name.empty() && core::toLower(d.track) == core::toLower(name)) return &d;
        }
    }
    return nullptr;
}

bool CityLayout::isBackdrop(const std::string& layer) const {
    return namesPart(backdrops, layer);
}

bool CityLayout::isGround(const std::string& layer) const {
    return namesPart(ground, layer);
}

bool CityLayout::isBackdrop(const assets::District& district, float x, float z, float radius) const {
    const float reach = beyond + radius;
    const auto& roads = district.roads();
    return std::none_of(roads.begin(), roads.end(), [&](const assets::District::RoadPoint& r) {
        const float dx = r.position[0] - x, dz = r.position[2] - z;
        return dx * dx + dz * dz < reach * reach;
    });
}

CityLayout readCityLayout() {
    CityLayout city;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("city.toml")) {
        try {
            city = parse(core::parseConfig(layer.text, layer.source));
        } catch (const std::exception& e) {
            core::logWarning(std::string("city: ") + e.what());
        }
    }
    return city;
}

} // namespace assets
